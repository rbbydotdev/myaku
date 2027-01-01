<div align="center">

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="docs/assets/myaku-dark.gif">
  <img src="docs/assets/myaku.gif" alt="Myaku" width="320">
</picture>

**A fork of Blood with an async runtime.**

[Why](#why-myaku) · [Benchmarks](#benchmarks) · [Quick start](#quick-start) · [Guide](lib/docs/guide/README.md) · [Known issues](#known-issues)

</div>

> [!WARNING]
> **Research preview. Experimental, not maintained, and not accepting contributions.** Do not use it in production.

Myaku is a fork of the [Blood](README.blood.md) programming language with an async runtime. Blood runs every task on an OS thread. Myaku runs the same tasks on small stacks of their own, spread over all cores. Your code does not change.

**Why is it called Myaku?** Myaku (脈) is Japanese for pulse. A pulse is what moves blood around the body, and this runtime is what moves Blood's tasks around the processor's cores.

## Why Myaku

| Same source code, 8 cores | Blood | Myaku | |
|---|---|---|---|
| Web server, 10,000 clients | 5,000 requests/s | **185,000 requests/s** | 37× |
| 10,000 downloads | 8.2 s | **0.6 s** | 13× |
| Memory per waiting task | 47 KB | **5.5 KB** | 8× less |
| Tasks waiting at once | 254 | **500,000** | |

Servers mostly wait: on a database, on another service, on a model. In Blood every wait holds a whole OS thread, and only a few hundred run at a time. In Myaku a task that waits steps aside and its core runs the next one.

Myaku is for programs that wait. It does not make computation faster.

## What is Myaku

- **The runtime**, inside Blood's standard library. Blood's own `fork`, `scope`, `race`, timeouts, channels and sockets run on it unchanged.
- **The library**, in [`lib/`](lib/): what Tokio has and Blood's standard library leaves out, such as `Select`, `Notify`, `watch`, `broadcast`, `Semaphore` and `Cancel`. It comes with a [guide](lib/docs/guide/README.md).
- **A demo**, in [`demo/`](demo/): the web server from the table above, the same server in Go, and a load generator.
- **WebAssembly**, in [`wasm/`](wasm/README.md): the same tasks in a browser, Node or Wasmer. The host switches the stacks, over JSPI or WASIX.

It works like Go: ordinary code, a small stack per task, tasks spread over the cores. Unlike Go, stacks do not grow and a long loop is not interrupted. More in [DETAILS.md](DETAILS.md).

## Benchmarks

The same small programs in Blood, Go, and Rust with Tokio, on 4 cores:

| | Myaku | Go | Tokio |
|---|---|---|---|
| Echo server, 1,000 connections | 73,000 messages/s | 72,000 messages/s | 76,000 messages/s |
| Start 100,000 waiting tasks | 1.9 s | 0.59 s | 0.13 s |
| One message between two tasks | 897 ns | 431 ns | 384 ns |

Servers are level with Go and Tokio. Starting very many tasks at once and passing messages between tasks are slower.

Every number and how it was measured: [BENCHMARKS.md](BENCHMARKS.md).

## Quick start

Needs Linux on x86-64, Clang 16 or newer with `lld`, about 10 GB of memory for the build, and [stock Blood](README.blood.md#get-started).

```sh
# Switch stock Blood to 0.0.23, the version this fork builds with
blood toolchain install 0.0.23
blood toolchain default 0.0.23

# Build the compiler (5 to 30 minutes)
tools/fork/build.sh ~/myaku

# Build the demo web server
cd demo
~/myaku/blood build --release webserver.main -o server

# Run it on OS threads, stop it, then run it on the async runtime
./server 8080
BLOOD_TASKS=fibers ./server 8080
```

It is the same binary both times: `BLOOD_TASKS=fibers` turns the runtime on.

For your own code, keep using Blood as you did before.

## Known issues

- **Linux x86-64 only,** and WebAssembly on one thread: see [`wasm/`](wasm/README.md).
- **No preemption.** A loop that never waits holds its core.
- **Fixed stacks.** 256 KiB per task, and they do not grow.
- **Tasks move between cores,** so shared data needs a lock.
- **Based on Blood 0.0.23.** Nothing here is audited.

The full list is in [DETAILS.md](DETAILS.md#known-issues).

## License

MIT, like Blood. See [LICENSE](LICENSE), [THIRD-PARTY-NOTICES.md](THIRD-PARTY-NOTICES.md) and [lib/NOTICE](lib/NOTICE).
