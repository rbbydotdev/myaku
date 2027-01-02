#!/bin/sh
# The linker for `blood build --target wasm32-wasip1` (BLOOD_WASM_LD): it adds the WASI libc, the Linux layer and the stack
# switch from wasm/lib (build-lib.sh). SHARED_MEMORY=1: the host makes the memory and shares it between its threads.
P=${0%/*}
: "${WASI_SDK_PATH:?is not set. Set it to the folder of wasi-sdk 35.}"
case " $* " in
  *" --no-entry "*) exec "$WASI_SDK_PATH/bin/wasm-ld" "$@" ;;
esac
L=$P/lib
[ "${SHARED_MEMORY:-0}" = 1 ] && memory="--import-memory --shared-memory --max-memory=2147483648 --no-check-features" || memory=
# shellcheck disable=SC2086
exec "$WASI_SDK_PATH/bin/wasm-ld" -L"$L" -lc "$L/crt1-command.o" "$@" "$L/linux.o" "$L/stubs.o" "$L/stacks.o" "$L/stack-pointer.o" -lc "$L/libclang_rt.builtins.a" \
  -z stack-size=8388608 --wrap=__main_argc_argv --export-table $memory
