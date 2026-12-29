# Details

## How it works

The runtime lives inside Blood's standard library (`std/rt/fiber*.blood` and `std/tasks/`).

- A task has a stack of its own: 256 KiB reserved, about 4 KB in use while it waits.
- One scheduler thread per core. A scheduler with nothing to do takes ready tasks from a busy one, so a task may go on under another core after any wait.
- Files, DNS and `blocking` bodies run on helper threads, so they do not hold a scheduler.
- A small compiler patch makes compiled code safe to move between threads.
- A test mode with one scheduler and a seed replays the same order every run.
- `BLOOD_TASKS=fibers` turns the runtime on. `BLOOD_FIBER_WORKERS=N` sets the number of scheduler threads; the default is the number of CPUs the process may use.

What code may no longer assume once tasks move between cores: [`tools/fork/README.md`](tools/fork/README.md).

## Compared with Tokio and Go

| | Tokio | Go | Myaku |
|---|---|---|---|
| A paused task is | a state machine the compiler builds | a small stack of its own | a small stack of its own |
| Your code | needs `async` and `await` | ordinary code | ordinary code |
| A loop that never waits | holds its core | is interrupted | holds its core |
| A call that blocks the thread | you move it to helper threads | the runtime adds a thread | files and DNS move by themselves, the rest you move |
| Stack | none while paused | starts small and grows | fixed size |

## Using it in your own programs

- Code that uses Blood's `fork`, `scope`, `race` and timeouts needs no change. The server in [`demo/webserver/main.blood`](demo/webserver/main.blood) is 70 lines of plain Blood.
- For select, broadcast, watch and the rest, add the library: [`lib/README.md`](lib/README.md) shows the three files a program needs, and the [guide](lib/docs/guide/README.md) goes through it page by page.

## Known issues

- **Linux x86-64 only.**
- **No preemption.** A loop that never waits holds its core. Call `std.tasks.checkpoint()` in long loops.
- **Fixed stacks.** A task's stack is 256 KiB and does not grow. A deeper call ends the process. `std.tasks.on_stack(kib, ..)` runs one call on a larger stack.
- **Tasks move between cores.** Two tasks that started on one core can now run at the same moment, so shared data needs a lock. What a C library keeps per thread does not survive a wait unless the code runs inside `std.tasks.pinned`.
- **A pool sized from `Tasks.carrier_limit()` runs out of memory.** On the runtime that call answers a billion, so `http.WorkerPool.max_workers()` answers 750 million. Give pools a number.
- **More memory per task than Go or Tokio:** 4.2 KB for a task that sleeps and 8.6 to 9.8 KB for one that waits on a queue or in a select. Go measured 2.8 to 5.5 KB on the same programs, and Tokio about 0.5 KB.
- **Slow at very large bursts:** starting or waking 100,000 tasks at once, and message passing between tasks. See [BENCHMARKS.md](BENCHMARKS.md).
- **A `scope` inside a `with_deadline` or `with_cancel` block that itself sits in a `scope` of the same function does not hear the deadline.** Put the block in a function of its own.
- **About 20 of the standard library's own tests fail on the runtime.** Each is listed with its reason in `tools/fork/failing-on-*.txt`.
- **Based on Blood 0.0.23** (commit `f3fc22c`, December 25, 2026). Blood's own warnings apply here too: its ownership checker has known gaps, and its cryptography and TLS are unaudited.
- **Nothing here has been audited or run in production.**
