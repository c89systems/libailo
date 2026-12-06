#!/usr/bin/env python3
# Copyright 2026 C89 Systems AB. SPDX-License-Identifier: Apache-2.0.
# Derived from the Kokoro converter in Vox v0.19.5 (Dariumi and contributors).
"""Generate the native layout from the exact published Kokoro and Misaki assets."""

import argparse
import collections
import hashlib
import io
import json
import math
import pickle
import struct
import zipfile
from pathlib import Path

# These are the only inputs supported by the generated native converter.
WEIGHTS = "496dba118d1a58f5f3db2efc88dbdc216e0483fc89fe6e47ee1f2c53f18ad1e4"
CONFIG = "5abb01e2403b072bf03d04fde160443e209d7a0dad49a423be15196b9b43c17f"
VOICE = "0ab5709b8ffab19bfd849cd11d98f75b60af7733253ad0d67b12382a102cb4ff"
LEXICONS = "90e2eeb169786c014c429e5058d2ea6bcd02d651f2a24450ba6c9ffc0f8da15a"


def verify(path, expected):
    with path.open("rb") as source:
        digest = hashlib.file_digest(source, "sha256").hexdigest()
    if digest != expected:
        raise ValueError(f"{path}: unexpected SHA-256")


def rebuild(storage, offset, shape, stride, _grad, _hooks):
    return storage, offset, shape, stride


class TensorDescriptions(pickle.Unpickler):
    def find_class(self, module, name):
        return {
            ("collections", "OrderedDict"): collections.OrderedDict,
            ("torch", "FloatStorage"): "F32",
            ("torch._utils", "_rebuild_tensor_v2"): rebuild,
        }[module, name]

    def persistent_load(self, description):
        return description


def data_start(archive, entry):
    archive.fp.seek(entry.header_offset)
    header = archive.fp.read(30)
    if header[:4] != b"PK\x03\x04":
        raise ValueError(f"{entry.filename}: missing ZIP local header")
    return entry.header_offset + 30 + sum(struct.unpack_from("<HH", header, 26))


def tensors(archive, voice=False):
    index = next(name for name in archive.namelist() if name.endswith("/data.pkl"))
    prefix = index.removesuffix("data.pkl")
    root = TensorDescriptions(io.BytesIO(archive.read(index))).load()
    if voice:
        records = {"voice.af_heart": root}
    else:
        records = {}
        for part in ("bert", "bert_encoder", "predictor", "text_encoder", "decoder"):
            for name, value in root[part].items():
                records[f"{part}.{name.removeprefix('module.')}"] = value
    result = {}
    for name, (storage, offset, shape, stride) in records.items():
        kind, dtype, key, device, elements = storage
        if (kind, dtype, device) != ("storage", "F32", "cpu"):
            raise ValueError(f"{name}: unexpected storage")
        for i, size in enumerate(shape):
            if size > 1 and stride[i] != math.prod(shape[i + 1:]):
                raise ValueError(f"{name}: non-contiguous tensor")
        entry = archive.getinfo(prefix + "data/" + key)
        if (entry.compress_type != zipfile.ZIP_STORED or
                entry.file_size != elements * 4 or
                not 0 <= offset <= elements - math.prod(shape)):
            raise ValueError(f"{name}: unexpected tensor range")
        address = data_start(archive, entry) + 4 * offset
        result[name] = (address, (shape[0], math.prod(shape[1:])) if voice else shape)
    return result


def manifest(config, embedding):
    # Match the Vox v0.19.5 Kokoro model manifest and BF16 storage choices.
    weight_id = hashlib.sha256(f"kokoro-v1_0.pth:{WEIGHTS}\n".encode()).hexdigest()
    return {
        "format": "1.0",
        "model": {"family": "kokoro", "variant": "kokoro-v1_0", "type": "tts",
                  "weights_sha256": weight_id},
        "target": {"backend": "cpu", "arch": "any", "features": []},
        "audio": {"sample_rate": 24000, "samples_per_frame": 600,
                  "frame_rate": 40.0, "num_codebooks": 1, "codebook_size": 1},
        "stages": [{"name": "prosody", "kind": "duration_predictor"},
                   {"name": "decoder", "kind": "vocoder"}],
        "precision": {"weights": "bf16", "quant": "none"},
        "generation": {"speed": 1.0},
        "kokoro": {
            **{key: config[key] for key in ("vocab", "n_token", "hidden_dim",
                "style_dim", "n_layer", "max_dur", "text_encoder_kernel_size")},
            "plbert": {**config["plbert"], "embedding_size": embedding,
                       "layer_norm_eps": 1e-12},
            "istftnet": config["istftnet"],
            "voices": ["af_heart"],
            "g2p": dict.fromkeys(("us_gold", "us_silver", "gb_gold", "gb_silver"), True),
            "context_length": config["plbert"].get("max_position_embeddings", 512),
        },
        "blobs": {},
    }


def generate(weights, config, voice, lexicons):
    for path, digest in zip((weights, config, voice, lexicons),
                            (WEIGHTS, CONFIG, VOICE, LEXICONS)):
        verify(path, digest)
    with zipfile.ZipFile(weights) as archive:
        model = tensors(archive)
    with zipfile.ZipFile(voice) as archive:
        model.update(tensors(archive, voice=True))
    with zipfile.ZipFile(lexicons) as archive:
        dictionaries = {}
        for name in ("us_gold", "us_silver", "gb_gold", "gb_silver"):
            entry = archive.getinfo(f"misaki/data/{name}.json")
            if entry.compress_type != zipfile.ZIP_DEFLATED:
                raise ValueError("Expected deflated Misaki lexicons")
            dictionaries[f"g2p.{name}"] = (data_start(archive, entry),
                                            entry.compress_size, entry.file_size)

    table = {}
    for name, (address, shape) in model.items():
        gain = 0
        normalizers = ((".weight_g", ".weight_v"),
                       (".parametrizations.weight.original0",
                        ".parametrizations.weight.original1"))
        if name.endswith(tuple(g for g, _ in normalizers)):
            continue
        for g, v in normalizers:
            if name.endswith(v):
                base = name.removesuffix(v)
                gain, gain_shape = model[base + g]
                if math.prod(gain_shape) != shape[0] or gain_shape[0] != shape[0]:
                    raise ValueError(f"{name}: invalid weight normalization dimensions")
                name = base + ".weight"
                break
        count = math.prod(shape)
        bf16 = (len(shape) == 2 and
                (name.endswith(".weight") or ".weight_ih_l0" in name or
                 ".weight_hh_l0" in name) and
                "LayerNorm" not in name and "layer_norm" not in name) or (
                    len(shape) == 3 and name.endswith(".weight") and count >= 4096)
        is_voice = name.startswith("voice.")
        table[name] = ("BF16" if bf16 else "F32", shape, address, 0,
                       gain, math.prod(shape[1:]) if gain else 0,
                       "voice" if is_voice else "weights")
    for name, (address, packed, size) in dictionaries.items():
        table[name] = ("U8", (size,), address, packed, 0, 0, "lexicons")

    definition = manifest(json.loads(config.read_bytes()),
                          model["bert.embeddings.word_embeddings.weight"][1][1])
    lines = ["/* Copyright 2026 C89 Systems AB. SPDX-License-Identifier: Apache-2.0. */",
             "/* Generated by scripts/generate_kokoro_layout.py from Hexgrad's",
             " * Kokoro-82M v1.0 and Misaki 0.9.4. Manifest follows Vox v0.19.5. */",
             f'constexpr char weights_sha[] = "{WEIGHTS}";',
             f'constexpr char voice_sha[] = "{VOICE}";',
             f'constexpr char lexicons_sha[] = "{LEXICONS}";',
             "constexpr entry layout[] = {"]
    offset = 0
    for name, (dtype, shape, source, packed, gain, row, asset) in sorted(table.items()):
        offset = (offset + 4095) & ~4095
        count = math.prod(shape)
        size = count * {"F32": 4, "BF16": 2, "U8": 1}[dtype]
        definition["blobs"][name] = {
            "dtype": dtype, "shape": shape, "offset": offset, "nbytes": size
        }
        lines.append(f"  {{asset::{asset}, {source}, {offset}, {count}, "
                     f"{packed}, {gain}, {row}, encoding::{dtype.lower()}}},")
        offset += size
    lines += ["};", f"constexpr uint64_t data_size = {offset};",
              "constexpr std::string_view manifest[] = {"]
    text = json.dumps(definition, ensure_ascii=False, indent=2)
    # Even at four UTF-8 bytes per character, each literal is below 64 KiB.
    chunk_chars = 16_000
    for start in range(0, len(text), chunk_chars):
        lines.append('  R"kokoro(' + text[start:start + chunk_chars] + ')kokoro",')
    lines += ["};", ""]
    return "\n".join(lines)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ("weights", "config", "voice", "lexicons", "output"):
        parser.add_argument(name, type=Path)
    args = parser.parse_args()
    data = generate(args.weights, args.config, args.voice, args.lexicons)
    args.output.write_text(data, encoding="utf-8")


if __name__ == "__main__":
    main()
