#!/usr/bin/env python3
"""Generate RF-DETR CPU oracle data; no downloads, builds or test decisions."""
import argparse
import sys
sys.dont_write_bytecode = True  # Imported converter lives in the source tree.
import hashlib
import importlib.metadata
import importlib.util
import json
from pathlib import Path

import numpy as np
import torch
from PIL import Image
from torchvision.transforms import functional as F
from rfdetr import RFDETRNano, RFDETRSegNano
from rfdetr.assets.coco_classes import COCO_CLASSES, COCO_CLASS_NAMES


def identity(path):
    with path.open("rb") as stream:
        digest = hashlib.file_digest(stream, "sha256").hexdigest()
    return {"bytes": path.stat().st_size, "sha256": digest}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("variant", choices=["nano", "seg-nano"])
    parser.add_argument("checkpoint", type=Path)
    parser.add_argument("image", type=Path)
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    inputs = json.loads((Path(__file__).parent / "fixtures/rfdetr.json").read_text())
    for path, expected in [(args.checkpoint, inputs["models"][args.variant]),
                           (args.image, inputs["image"])]:
        actual = identity(path)
        if any(actual[key] != expected[key] for key in actual):
            raise ValueError(f"fixture identity does not match pinned source: {path}")
    torch.set_num_threads(2)
    torch.set_num_interop_threads(1)
    torch.manual_seed(0)
    torch.use_deterministic_algorithms(True)
    constructor = RFDETRNano if args.variant == "nano" else RFDETRSegNano
    wrapper = constructor(pretrain_weights=str(args.checkpoint.resolve()), device="cpu")
    model = wrapper.model.model.eval()
    image = Image.open(args.image).convert("RGB")
    tensor = F.resize(F.to_tensor(image), [wrapper.model.resolution] * 2, antialias=False)
    tensor = F.normalize(tensor, wrapper.means, wrapper.stds).unsqueeze(0)
    encoder_logits = []
    hook = model.transformer.enc_out_class_embed[0].register_forward_hook(
        lambda module, inputs, output: encoder_logits.append(output.detach().clone()))
    with torch.inference_mode():
        raw = model(tensor)
        result = wrapper.model.postprocess(raw, torch.tensor([[image.height, image.width]]))[0]
    hook.remove()
    args.output.mkdir(parents=True, exist_ok=True)
    image.save(args.output / "source.png")
    (args.output / "source.rgb").write_bytes(image.tobytes())
    for key, value in {"input": tensor, "logits": raw["pred_logits"],
                       "boxes": raw["pred_boxes"], "masks": raw.get("pred_masks"),
                       "proposals": encoder_logits[0]}.items():
        if value is not None:
            (args.output / (key + ".f32")).write_bytes(value.cpu().numpy().astype("<f4").tobytes())
    indices = torch.topk(encoder_logits[0].max(-1)[0], raw["pred_logits"].shape[1], dim=1).indices
    (args.output / "proposal-indices.i32").write_bytes(indices.cpu().numpy().astype("<i4").tobytes())
    keep = result["scores"] > 0.5
    selected = {key: value[keep].cpu() for key, value in result.items()}
    class_names = dict(zip(COCO_CLASSES, COCO_CLASS_NAMES))
    masks = raw.get("pred_masks")
    mh, mw = masks.shape[-2:] if masks is not None else (0, 0)
    with (args.output / "reference.txt").open("w") as stream:
        stream.write(f"{image.width} {image.height} {raw['pred_logits'].shape[1]} "
                     f"{raw['pred_logits'].shape[2]} {mw} {mh} {len(selected['scores'])}\n")
        for score, label, box in zip(selected["scores"], selected["labels"], selected["boxes"]):
            stream.write(f"{int(label)} {float(score):.9g} " +
                         " ".join(f"{float(v):.9g}" for v in box) + " " +
                         json.dumps(class_names.get(int(label), "")) + "\n")
    if "masks" in selected:
        (args.output / "selected.masks").write_bytes(selected["masks"].numpy().astype(np.uint8).tobytes())
    # Separate storage rounding from native arithmetic: use precisely the
    # converter's F16 weight selection, then evaluate those values with the
    # independent PyTorch F32 kernels. Public detections still use the original
    # F32 reference above; this snapshot diagnoses pre-top-K native error.
    converter_path = Path(__file__).resolve().parents[1] / "vendor/rfdetr/scripts/convert_rfdetr_to_gguf.py"
    spec = importlib.util.spec_from_file_location("rfdetr_converter", converter_path)
    converter = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(converter)
    state = model.state_dict()
    with torch.no_grad():
        for name, (source, transform) in converter.build_tensor_name_map(converter.VARIANTS[args.variant]).items():
            weight = state[source]
            if converter.should_quantize(name, weight.cpu().numpy()):
                weight.copy_(weight.half().float())
    encoder_logits.clear()
    hook = model.transformer.enc_out_class_embed[0].register_forward_hook(
        lambda module, inputs, output: encoder_logits.append(output.detach().clone()))
    with torch.inference_mode():
        model(tensor)
    hook.remove()
    (args.output / "proposals-f16.f32").write_bytes(encoder_logits[0].cpu().numpy().astype("<f4").tobytes())
    manifest = {"variant": args.variant, "checkpoint": inputs["models"][args.variant],
                "image": inputs["image"], "score_threshold": 0.5,
                "mask_threshold": 0.5, "max_results": 300,
                "conversion": {"converter": identity(converter_path),
                               "format_version": converter.FORMAT_VERSION,
                               "outputs": {dtype: identity(args.checkpoint.parent /
                                   f"{args.variant}-{dtype}.gguf") for dtype in ["f32", "f16"]}},
                "preprocessing": {"layout": "NCHW", "shape": list(tensor.shape),
                                  "resize": "bilinear_no_antialias", "scale": "1/255",
                                  "mean": [float(v) for v in wrapper.means],
                                  "std": [float(v) for v in wrapper.stds]},
                "f16_encoder_reference": "converter-selected F16 weights, PyTorch F32 arithmetic",
                "packages": {name: importlib.metadata.version(name) for name in
                             ["torch", "torchvision", "rfdetr", "transformers", "numpy", "pillow", "gguf"]}}
    (args.output / "origin.json").write_text(json.dumps(manifest, indent=2) + "\n")
    print(f"{args.variant}: wrote {len(selected['scores'])} official CPU detections")


if __name__ == "__main__":
    main()
