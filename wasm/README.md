# Myaku on WebAssembly

A Myaku program compiles to WASI and keeps its tasks: 10,000 tasks can wait at once on one thread, and the host's event loop stays free.

A task needs a stack of its own, and WebAssembly has no instruction to switch stacks. The host does it through the context calls of [WASIX](https://wasix.org) (`context_create`, `context_switch`, `context_destroy`):

- **Wasmer 7** has them.
- **A JavaScript host** gets them from [`host/contexts.ts`](host/contexts.ts), over JavaScript Promise Integration (JSPI). It imports nothing, so you can copy it into your project.

A host without either still runs the program. Each task then needs a thread, and a host that has no threads runs no task.

## Build a program

You need [wasi-sdk 35](https://github.com/WebAssembly/wasi-sdk/releases/tag/wasi-sdk-35), Node 26 and the `blood` of this repository. The program here is [`demo/tasks`](../demo/tasks/main.blood): N tasks that each wait.

```sh
export WASI_SDK_PATH=/path/to/wasi-sdk-35
sh wasm/build-lib.sh
export BLOOD_CC=$WASI_SDK_PATH/bin/clang BLOOD_WASM_LD=$PWD/wasm/ld.sh
cd demo
blood build --release tasks.main --target wasm32-wasip1 -o tasks.wasm
```

## Run it

```sh
node ../wasm/host/node.ts tasks.wasm 10000 1000
```

In a page, `runProgram` of [`host/page.ts`](host/page.ts) runs it on the main thread. It has arguments, the clock and output. For files, sockets and child programs, add the calls of your own WASI host to the imports beside `installWasixContexts`.

## What is in here

| | |
|---|---|
| `layer/linux.c`, `net.c`, `signals.c`, `term.c` | Blood's standard library calls Linux. This layer answers those calls with WASI and WASIX |
| `layer/stacks.c`, `stack-pointer.s` | The two functions of the stack switch: `blood_stack_switch` and `blood_stack_leave` |
| `layer/surface.txt` | Every C call the standard library can make |
| `host/` | The context calls for JavaScript hosts, a page host and a Node host |
| `ld.sh`, `build-lib.sh` | The linker for `BLOOD_WASM_LD` and the parts it links |

## Limits

- One thread. The tasks take turns, and a call that the host answers slowly, such as a file read, holds the others up.
- A program's own C functions get the prefix `__blood_linux_` in their names on this target.
- A program catches a signal when its host enters the export `__wasm_signal` with the number, as WASIX hosts do. The hosts in `host/` send none.
- `fork` and shared libraries do not exist.
