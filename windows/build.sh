#!/bin/bash
set -eu
cd "$(dirname "$0")"
: "${SDK:?path to llvm-mingw}" "${ENGINE:?path to whisper.cpp}" "${MODEL:?path to ggml-base.bin}"
export PATH="$SDK/bin:$PATH"
prefix=x86_64-w64-mingw32
cmake -S "$ENGINE" -B build -DCMAKE_SYSTEM_NAME=Windows -DCMAKE_SYSTEM_PROCESSOR=x86_64 \
 -DCMAKE_C_COMPILER=$prefix-clang -DCMAKE_CXX_COMPILER=$prefix-clang++ -DCMAKE_RC_COMPILER=$prefix-windres \
 -DCMAKE_BUILD_TYPE=Release -DCMAKE_EXE_LINKER_FLAGS=-static -DBUILD_SHARED_LIBS=OFF \
 -DWHISPER_BUILD_TESTS=OFF -DWHISPER_BUILD_SERVER=OFF -DGGML_OPENMP=OFF -DGGML_NATIVE=OFF \
 -DGGML_AVX=OFF -DGGML_AVX2=OFF -DGGML_FMA=OFF -DGGML_F16C=OFF -DGGML_BMI2=OFF
cmake --build build --target whisper-cli -j4
: "\${SAMPLE:?path to short MP3}"
mkdir -p AutoTranscribe/engine AutoTranscribe/licenses AutoTranscribe/inbox AutoTranscribe/output
$prefix-clang++ -std=c++17 -O2 -static -municode -mwindows app.cpp -o AutoTranscribe/AutoTranscribe.exe -lcomdlg32 -lshell32 -lgdi32
$prefix-clang++ -std=c++17 -static -municode -O2 decode.cpp -o AutoTranscribe/engine/decode.exe -lmfplat -lmfreadwrite -lmfuuid -lole32
cp build/bin/whisper-cli.exe AutoTranscribe/engine/
cp "$MODEL" AutoTranscribe/engine/ggml-base.bin
cp "$SAMPLE" AutoTranscribe/sample.mp3
cp "$ENGINE/LICENSE" AutoTranscribe/licenses/whisper.cpp.txt
cp "$SDK/LICENSE.TXT" AutoTranscribe/licenses/LLVM.txt
cp Whisper-LICENSE.txt AutoTranscribe/licenses/
cp START.txt AutoTranscribe/
