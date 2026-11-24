#!/usr/bin/env bash
set -euo pipefail
# Build the pinned vendored llama.cpp with its CPU backend.
runtime=$(mktemp -d)
cd "$runtime"
ln -s "$RUNNER_TEMP/site-runtime/llama.tar.gz" llama.tar.gz
echo '0570c9736b5e2a239b651da18687238eeba7fc2369dcdfd8cbb009dc1321e23f  llama.tar.gz' | sha256sum -c -
tar xf llama.tar.gz
cmake -S llama_cpp_python-0.3.38/vendor/llama.cpp -B build -G Ninja \
  -DCMAKE_BUILD_TYPE=Release -DLLAMA_BUILD_SERVER=ON -DLLAMA_BUILD_TESTS=OFF \
  -DGGML_CUDA=OFF -DLLAMA_OPENSSL=OFF
cmake --build build --target llama-server -j4
exec build/bin/llama-server -m "$RUNNER_TEMP/site-weights/Qwen3-VL-2B-Instruct-Q4_K_M.gguf" \
  --mmproj "$RUNNER_TEMP/site-weights/mmproj-F16.gguf" -ngl 0 --host 127.0.0.1 --port 8080 -c 8192
