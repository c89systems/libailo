#!/usr/bin/env python3
# Copyright 2026 C89 Systems AB. SPDX-License-Identifier: MIT.
"""Prepare Horizon Labs' punctuation model and vocabulary for libailo."""

import argparse
import hashlib
import json
from pathlib import Path

import gguf
import numpy as np
import onnx
from onnx import numpy_helper


def verified(path, expected):
    with path.open("rb") as source:
        if hashlib.file_digest(source, "sha256").hexdigest() != expected:
            raise ValueError(f"unexpected SHA-256 for {path}")
    return path


def convert_model(source, output):
    model = onnx.load(source)
    tensors = {value.name: value for value in model.graph.initializer}
    dequantize, = (node for node in model.graph.node if node.op_type == "DequantizeLinear")
    gather, = (node for node in model.graph.node if dequantize.input[0] in node.output)
    if gather.op_type != "Gather":
        raise ValueError("expected quantized embedding lookup")
    scale, zero = (numpy_helper.to_array(tensors[name]).item()
                   for name in dequantize.input[1:])
    weight = tensors[gather.input[0]]
    # MNN's integer Gather followed by DequantizeLinear gives different
    # logits. Dequantize the table once, keeping exactly the same values.
    embedding = numpy_helper.to_array(weight).astype(np.float32)
    embedding -= zero
    embedding *= scale
    weight.CopyFrom(numpy_helper.from_array(embedding, weight.name))
    gather.output[0] = dequantize.output[0]
    model.graph.node.remove(dequantize)
    for name in dequantize.input[1:]:
        model.graph.initializer.remove(tensors[name])
    onnx.save(model, output)


def convert_vocab(source, output):
    data = json.loads(source.read_text(encoding="utf-8"))
    vocab = data["model"]["vocab"]
    tokens = [""] * len(vocab)
    types = [gguf.TokenType.NORMAL] * len(vocab)
    for token, index in vocab.items():
        tokens[index] = token
        if len(token) == 6 and token.startswith("<0x") and token.endswith(">"):
            types[index] = gguf.TokenType.BYTE
    for added in data["added_tokens"]:
        index = added["id"]
        token = added["content"]
        if added["special"]:
            types[index] = gguf.TokenType.CONTROL
        elif token and not token.strip(" "):
            tokens[index] = "▁" * len(token)
        else:
            types[index] = gguf.TokenType.USER_DEFINED
    types[vocab["<unk>"]] = gguf.TokenType.UNKNOWN

    writer = gguf.GGUFWriter(output, "modern-bert")
    writer.add_name("Horizon Labs multilingual-punctuation-truecase-small vocabulary")
    writer.add_tokenizer_model("gpt2")
    writer.add_tokenizer_pre("mmbert")
    writer.add_token_list(tokens)
    writer.add_token_types(types)
    # GGUF represents a merge with a space between the two pieces.
    writer.add_token_merges([" ".join(part.replace(" ", "Ġ") for part in pair)
                             for pair in data["model"]["merges"]])
    writer.add_bos_token_id(vocab["<bos>"])
    writer.add_eos_token_id(vocab["<eos>"])
    writer.add_pad_token_id(vocab["<pad>"])
    writer.add_unk_token_id(vocab["<unk>"])
    writer.add_add_bos_token(True)
    writer.add_add_eos_token(True)
    writer.write_header_to_file()
    writer.write_kv_data_to_file()
    writer.close()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("onnx", type=Path, help="upstream model_quantized.onnx")
    parser.add_argument("tokenizer", type=Path, help="upstream tokenizer.json")
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    model = verified(args.onnx,
                     "a732af171c17413f709d2a37550353cb92d0f07412fc5b7ed0cf7e34efa1ec57")
    tokenizer = verified(args.tokenizer,
                         "f34b44a6dc8a0eef651bfa10e8325057530152606a69d9c3b6ae02efb1558f0a")
    args.output.mkdir(parents=True, exist_ok=True)
    convert_model(model, args.output / "punctuation.onnx")
    convert_vocab(tokenizer, args.output / "vocab.gguf")


if __name__ == "__main__":
    main()
