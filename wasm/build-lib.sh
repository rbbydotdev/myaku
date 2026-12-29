#!/bin/sh
# Builds wasm/lib: what a program for WASI links beside its own code. Needs WASI_SDK_PATH (wasi-sdk 35) and Node 24 or newer.
set -eu
here=$(cd "$(dirname "$0")" && pwd)
: "${WASI_SDK_PATH:?is not set. Set it to the folder of wasi-sdk 35.}"
lib=$here/lib layer=$here/layer sys=$WASI_SDK_PATH/share/wasi-sysroot/lib/wasm32-wasip1
rm -rf "$lib" && mkdir -p "$lib"
node "$layer/gen-stubs.ts" "$layer/surface.txt" "$layer/linux.c" "$layer/net.c" "$layer/signals.c" "$layer/term.c" "$layer/stacks.c" >"$lib/stubs.c"
for f in "$layer/linux.c" "$lib/stubs.c" "$layer/stacks.c" "$layer/stack-pointer.s"; do
    name=$(basename "$f")
    "$WASI_SDK_PATH/bin/clang" --target=wasm32-wasip1 -O1 -Wno-unused-command-line-argument -c "$f" -o "$lib/${name%.*}.o"
done
cp "$sys/libc.a" "$sys/crt1-command.o" "$("$WASI_SDK_PATH/bin/clang" --target=wasm32-wasip1 -print-libgcc-file-name)" "$lib/"
