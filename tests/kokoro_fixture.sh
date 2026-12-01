#!/usr/bin/env bash
# Copyright 2026 C89 Systems AB. SPDX-License-Identifier: MIT.

ailo_test_kokoro_assets() {
  local cache=$1 upstream=$2 lexicons=$3 model_key wheel_key model_cache wheel_cache
  model_key=$(printf '%s\0%s' hexgrad/Kokoro-82M f3ff3571791e39611d31c381e3a41a3af07b4987 | sha256sum)
  wheel_key=$(printf '%s\0%s' hexgrad/misaki 0.9.4-pypi | sha256sum)
  model_cache="$cache/models/${model_key%% *}"
  wheel_cache="$cache/models/${wheel_key%% *}"
  mkdir -p "$model_cache/voices" "$wheel_cache"
  cp --reflink=auto "$upstream/kokoro-v1_0.pth" "$model_cache/"
  cp --reflink=auto "$upstream/voices/af_heart.pt" "$model_cache/voices/"
  cp --reflink=auto "$lexicons" "$wheel_cache/misaki-0.9.4-py3-none-any.whl"
}
