#!/usr/bin/env python3
"""Convert a LocalAI VibeVoice tokenizer GGUF to llama.cpp's vocab-only layout."""

import argparse

from gguf import GGUFReader, GGUFWriter


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("input")
    parser.add_argument("output")
    args = parser.parse_args()
    reader = GGUFReader(args.input)

    def read(key):
        return reader.fields[key].contents()

    if read("general.architecture") != "vibevoice-tokenizer":
        parser.error("expected the LocalAI VibeVoice tokenizer GGUF")
    tokens = read("tokenizer.tokens")
    types = read("tokenizer.token_type")
    if not 150000 < len(tokens) <= 151936 or len(tokens) != len(types):
        parser.error("unexpected Qwen2 vocabulary shape")
    writer = GGUFWriter(args.output, arch="qwen2")
    writer.add_tokenizer_model("gpt2")
    writer.add_tokenizer_pre("qwen2")
    writer.add_token_list(tokens)
    writer.add_token_types(types)
    writer.add_token_merges(read("tokenizer.merges"))
    eos = read("tokenizer.eos_id")
    pad = read("tokenizer.pad_id")
    if 0 <= eos < len(tokens):
        writer.add_eos_token_id(eos)
    if 0 <= pad < len(tokens):
        writer.add_pad_token_id(pad)
    writer.add_add_bos_token(False)
    writer.add_add_eos_token(False)
    writer.write_header_to_file()
    writer.write_kv_data_to_file()
    writer.write_tensors_to_file()
    writer.close()


if __name__ == "__main__":
    main()
