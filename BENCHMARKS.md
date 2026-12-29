# Benchmarks

Every number here was measured on shared 48-core machines that ran other jobs at the same time. Read them as ranges, not as exact figures.

## Blood against Myaku, same source

Each program was built twice from one source: with stock Blood 0.0.25, and with this compiler and `BLOOD_TASKS=fibers`. 8 cores for the program. Medians, no run left out, December 27, 2026.

| Test | Blood 0.0.25 | Myaku | | Go 1.27 |
|---|---|---|---|---|
| Web server, 10,000 clients, 50 ms per request (requests/s, 6 runs) | 4,991 (4,976 to 4,995) | 185,150 (180,062 to 187,887) | 37× | 155,136 (151,604 to 183,494) |
| The same with 10 ms per request (2 runs) | 24,615 | 296,246 | 12× | |
| The same with 200 ms per request (2 runs) | 1,211 | 47,635 | 39× | |
| 10,000 downloads, 200 ms each (3 runs) | 8.18 s | 0.59 s | 13× | |
| Streaming to 2,000 clients: the last client's first chunk (3 runs) | 35.1 s | 0.065 s | | 0.110 s |
| Memory for one more waiting task: its own | 18.1 KB | 4.2 KB | 4× | |
| The same with the kernel's part | 47.3 KB | 5.5 KB | 8× | |
| 500,000 waiting tasks (3 runs) | 254 at a time | held in 3 of 3 runs: 2.1 GB, 3.9 to 4.9 s to start | | |

- **The gain depends on how long a request waits and on how many clients there are:** 12× at 10 ms, 37× at 50 ms, 39× at 200 ms. With 100 clients there is no gain (1,976 and 1,979 requests/s).
- **Computation gains nothing.** The same binary measured 0.96 times as fast on the runtime as on threads.
- **A busy machine costs Myaku, not Blood.** With 27 to 33 of the 48 cores busy with other jobs, the web server reached 74,000 to 106,000 requests/s. Blood's number does not move, because its limit is its 254 threads and not the processor.
- **Why 254:** Blood's thread pool runs at most `max(256, 16 × cores)` tasks at a time; the rest stand in line.
- **Against Blood 0.0.19,** the release Myaku was built on when this was measured, the rows are the same within noise except memory: there a waiting thread cost 95 KB of its own.
- **Myaku was ahead of Go in the web server test, 1.2 times.** One small server does not show that Myaku is faster than Go, and the next table shows where it is not.

## Against Go and Tokio

Small programs written three times: in Blood, in Go, and in Rust with Tokio. 4 cores, medians of 3 runs.

| Test | Myaku | Go | Tokio |
|---|---|---|---|
| Echo server, 1,000 connections (messages/s, higher is better) | 72,947 | 71,876 | 75,892 |
| Echo server, 10,000 connections: the slowest 1% of replies | 176 ms | 206 ms | 155 ms |
| Start 100,000 tasks that all wait | 1.9 s | 0.59 s | 0.13 s |
| Wake and join 100,000 waiting tasks | 1.1 s | 0.07 s | 0.13 s |
| Start and join 1,000,000 tasks that never wait (tasks/s, higher is better) | 523,958 | 1,015,386 | 1,595,573 |
| Two tasks passing one message back and forth (per round trip) | 897 ns | 431 ns | 384 ns |
| 1,000,000 messages to 1,000 actors (messages/s, higher is better) | 780,087 | 4,869,845 | 2,509,950 |

Servers are level with Go and Tokio. Starting or waking very many tasks at once, and passing messages between tasks, are 2 to 17 times slower. Blood on OS threads does not finish most of these rows: it stalls once every thread of its pool waits.

## Run it yourself

The web server test is in [`demo/`](demo/); the [quick start](README.md#quick-start) builds and runs it. The other programs are not in this repository.
