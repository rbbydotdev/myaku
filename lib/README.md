# Myaku

**Concurrency tools for [Blood](https://blood-lang.org) programs: what Tokio has and Blood's standard
library leaves out.** Myaku (脈) is Japanese for pulse.

> **Status: early.** Every module works and is tested, with a thread per task and with cheap tasks. Names and
> rules may still change, and there is no release yet. See [Status](#status).

Blood already has tasks, scopes, channels, timeouts and joins. Myaku adds the rest:

| Need | Use |
|---|---|
| Wait on several things, take the first | `myaku.Select` |
| Wake a task without sending data | `myaku.Notify` |
| The latest value of something | `myaku.watch` |
| One answer to one question | `myaku.oneshot` |
| Every listener hears everything | `myaku.broadcast` |
| At most N at once, or one at a time across a wait | `myaku.Semaphore`, `myaku.Lock`, `myaku.RwLock` |
| Stop a tree of work | `myaku.Cancel` |
| Pause and resume tasks | `myaku.Gate` |
| Set once, load once, answer once, count to zero | `myaku.Once`, `myaku.Loader`, `myaku.Deferred`, `myaku.Counter` |
| Tasks by key, running work as a select arm, a shutdown with a limit | `myaku.task` |
| Deadlines, intervals, retries | `myaku.time` |
| A cancellable receive, a queue with reserved places | `myaku.queue` |
| Byte chunks that say how they ended | `myaku.body` |
| Bounded maps over a queue; pipes, copy, frames | `myaku.stream`, `myaku.io` |
| Tests with a stopped clock and a task order picked by a seed | `myaku.testkit` |

## Example

A task sends five jobs. `main` counts them, and stops when none has come for 50 ms. Make a folder with these
three files, and copy this repository's `myaku/` folder into it.

`workspace.blood`

```blood
Workspace { members: ["myaku", "app"] }
```

`app/package.blood`

```blood
Package { name: "app", deps: [Dep { name: "myaku" }] }
```

`app/main.blood`

```blood
namespace app

/// Counts jobs until none arrives for `idle_ns`, or its scope is cancelled.
fn count_jobs(jobs: std.sync.Receiver<u64>, idle_ns: u64) -> u64 needs { std.sys.Poll } {
    let sel = myaku.Select.new()
    defer myaku.Select.close(move sel)
    let job = sel.recv<u64>(jobs)
    let idle = sel.timer()
    let done: u64 = 0
    loop {
        sel.set_timer(idle, std.sync.wait_clock_ns() + idle_ns)
        let hit = sel.wait() catch { std.tasks.Cancelled { .. } => idle }
        if hit == idle { break }
        if sel.take<u64>(job) is .Ok(_) { done += 1 } else { break }
    }
    let _ = sel.drop_recv<u64>(move job)
    done
}

pub fn main() -> u8 {
    provide { std.sys.Host, std.tasks.FiberTasks } {
        let jobs = std.sync.Channel.new<u64>(8)
        let done = scope {
            let sender = fork { for i in 0u64..5 { let _ = jobs.send(i) } }
            let n = jobs.with_receiver { rx => count_jobs(rx, 50_000_000) }
            sender.join_ok()
            n
        }
        std.sync.Channel.release(move jobs)
        let _ = try std.sys.Stdio.write_out("jobs: $done\n")
        0
    }
}
```

Build it with the patched Blood described in [What you need](#what-you-need), and run it:

```sh
blood build app.main -o count-jobs
./count-jobs
```

The program prints:

```text
jobs: 5
```

A select is made once and reused on every turn. Its arms are waits, not code, so a losing arm keeps its
item. A larger one, with 13 arms and guards, is in [`examples/worker_loop`](examples/worker_loop).

## Three rules

1. **Closing is a call.** Blood has no `Drop`. A handle you forget to close is a compile error.
2. **A cancelled wait fails; the task goes on.** A wait in a cancelled scope fails `std.tasks.Cancelled`, and
   the task runs its own `defer` blocks on the way out. Tokio drops the future instead. Some waits do not
   end on a cancel: joining a task, std's `Mutex` and `Latch.wait`, and in Myaku `Lock.with`, `RwLock.read`,
   `RwLock.write` and `Work.finish`.
3. **An arm that fires means "look again".** Check the state in the handler; another task can be faster.

## What you need

- Linux on x86-64, and LLD (`ld.lld`) on your `PATH`: Blood links with it.
- **Blood 0.0.23 with a patched standard library.** The patch lets Blood's own tasks run on small stacks
  ("cheap tasks", `std.tasks.FiberTasks`) instead of one OS thread each. It comes with a few changes to the
  compiler. Myaku uses no syntax that only the changed compiler accepts.

**The patches are not part of this repository and are not published yet.** From a checkout of Blood with the
patches applied, this builds a compiler and its standard library side by side in a folder of your choice, and
leaves an installed Blood alone:

```sh
SEED="$(command -v blood)" tools/fork/build.sh /path/to/toolchain
export PATH="/path/to/toolchain:$PATH"
```

The build takes a few minutes and up to 12 GB of memory.

**Myaku does not work with the standard library of Blood 0.0.23 as it is released.** The library, its tests
and the example name functions that only the patched one has, such as `std.tasks.checkpoint`. That is so with a
thread per task as well.

## Use it

Put this repository's `myaku/` folder in your workspace, list it in `workspace.blood`, and name it in your
`package.blood`, as in the example. Blood has no imports: write `myaku.Select.new()`.

To run on one OS thread per task instead, name `std.tasks.PoolTasks` where the example names
`std.tasks.FiberTasks`. Nothing else changes.

## Work on it

| Task | Command |
|---|---|
| Check everything | `blood check` |
| Test with a thread per task | `tests/scripts/test.sh threads --timeout 60` |
| Test with cheap tasks | `tests/scripts/test.sh cheap --timeout 60` |
| Test one module | `tests/scripts/test.sh cheap myaku/select_tests.blood` |
| Test every wait against the cancel rules | `tests/scripts/test.sh matrix` |
| Doc comments and skipped tests | `tests/scripts/audit.py` |
| The list of Tokio tests that are left out | `tests/scripts/dropped.py` |
| Compile the examples in doc comments | `tests/scripts/examples.sh` |
| Build and run the example above | `tests/scripts/readme.sh` |
| Build and run every example of the guide | `docs/scripts/check.sh` |

Use the patched Blood here too. `BLOOD` names the compiler to use and `RUN` a command to put in front of it. A test names the thread
layer, `provide { std.sys.Host, std.tasks.PoolTasks }`; `test.sh cheap` runs a copy in which that is the
cheap layer, so write each test once.

| Folder | Holds |
|---|---|
| `myaku/` | The library: one file per module, its tests beside it |
| `tests/` | Tokio's tests, translated: one file per Tokio file. [Which are left out, and why](tests/DROPPED.md) |
| `examples/` | Small programs |
| `docs/guide/` | [The guide](docs/guide/README.md): one page per topic, for someone who knows Tokio, with examples that run |

A skipped test says why: `@skip("needs <what>: <why>")`. `audit.py` counts them, and
`audit.py --items` lists them.

## Status

All of these work. Their tests run with a thread per task, and on cheap tasks with one scheduler and with four.

| For | Modules |
|---|---|
| Waiting and waking | `Select`, `Notify`, `Gate`, `Cancel` |
| Passing values | `queue`, `watch`, `oneshot`, `broadcast`, `body`, `stream` |
| Limits and locks | `Semaphore`, `Lock`, `RwLock` |
| Once, and counting | `Once`, `Loader`, `Deferred`, `Counter` |
| Tasks and time | `task`, `time` |
| Bytes | `io` |
| Tests | `testkit`, on cheap tasks only |

Not there yet: a release, and any system but Linux on x86-64.

## License

MIT, see [LICENSE](LICENSE). Algorithms and tests that come from Tokio keep its notice, see
[NOTICE](NOTICE).
