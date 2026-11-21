#!/usr/bin/env python3
"""Prepare local YOLO26 MNN and ONNX reference data. Never used at runtime."""
# Copyright 2026 C89 Systems AB. SPDX-License-Identifier: MIT.
import argparse
import hashlib
import json
from pathlib import Path
import shutil

import cv2
import numpy as np
import onnxruntime
import torch
import ultralytics
from ultralytics import YOLO
from ultralytics.data.augment import LetterBox


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


parser = argparse.ArgumentParser()
parser.add_argument("checkpoint", type=Path)
parser.add_argument("image", type=Path)
parser.add_argument("output", type=Path)
parser.add_argument("--checkpoint-sha256", required=True)
parser.add_argument("--image-sha256", required=True)
args = parser.parse_args()

if digest(args.checkpoint) != args.checkpoint_sha256:
    raise ValueError("unexpected checkpoint SHA-256")
if digest(args.image) != args.image_sha256:
    raise ValueError("unexpected image SHA-256")
args.output.mkdir(parents=True, exist_ok=True)
source = args.output / args.checkpoint.name
shutil.copyfile(args.checkpoint, source)
shutil.copyfile(args.image, args.output / "dog.jpeg")
torch.set_num_threads(2)
model = Path(YOLO(str(source)).export(
    format="mnn", device="cpu", imgsz=640, batch=1, dynamic=False,
    simplify=False, opset=18, nms=False
))
onnx = source.with_suffix(".onnx")
image = cv2.imread(str(args.image), cv2.IMREAD_COLOR)
canonical = args.output / "dog.png"
if not cv2.imwrite(str(canonical), image):
    raise OSError("cannot write canonical decoded image")
resized = LetterBox(new_shape=(640, 640))(image=image)
pixels = np.ascontiguousarray(resized[:, :, ::-1].transpose(2, 0, 1)[None],
                              dtype=np.float32) / 255
options = onnxruntime.SessionOptions()
options.intra_op_num_threads = 2
options.inter_op_num_threads = 1
session = onnxruntime.InferenceSession(str(onnx), sess_options=options,
                                       providers=["CPUExecutionProvider"])
rows, = session.run(None, {"images": pixels})
reference = args.output / "reference.f32"
rows.astype("<f4").tofile(reference)
import MNN
origin = {
    "checkpoint_sha256": args.checkpoint_sha256,
    "image_sha256": args.image_sha256,
    "canonical_png_sha256": digest(canonical),
    "model_sha256": digest(model),
    "onnx_sha256": digest(onnx),
    "reference_sha256": digest(reference),
    "ultralytics": ultralytics.__version__,
    "torch": torch.__version__,
    "converter": MNN.version(),
    "onnxruntime": onnxruntime.__version__,
}
(args.output / "origin.json").write_text(json.dumps(origin, indent=2) + "\n")
