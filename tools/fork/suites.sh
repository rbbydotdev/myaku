#!/bin/sh
# Run std's task, sync and poller suites and Blood's own TLS, HTTP and WebSocket suites on both task layers, and
# compare what fails with the lists beside this script.
#
#   suites.sh <blood binary> <workspace holding std/> [threads|fibers|fibers4|fibers8|migrate|both|all]
#
# `fibers` is one scheduler, `fibers4` four; `both` is threads and fibers, `all` adds fibers4.
# `fibers8` is eight schedulers and `migrate` four that hand a task to another one at every wait. Schedulers take started
# tasks from each other; BLOOD_FIBER_STEAL=0 in front turns that off.
# On cheap tasks the tests that busy-wait for another task give way in those loops (yield-in-spins.awk, on the
# workspace's copies, put back afterwards): a task that has run stays on its scheduler, so one that spins for a
# neighbour never ends, and a list that excused those tests would also hide a lost wake. The empty loops in which
# tests of pkg/ wait for a gate are treated alike (protocols/yield-in-gates.awk).
# The packages come from this checkout and are copied into the workspace (protocols/packages.sh); std is the
# workspace's own.
# A layer passes when exactly the tests its list names fail: a new failure is a regression, and a listed
# test that passes must leave the list. RUN=<prefix command> wraps each run, for example to cap memory.
# Logs go to $LOGS (default: a new folder under $TMPDIR).
set -eu
# One test holds 2,000 descriptors, and one asks for a number above 32,768.
ulimit -n 65536 2>/dev/null || ulimit -n "$(ulimit -Hn)"
here=$(cd "$(dirname "$0")" && pwd)
blood=$1
ws=$2
layers=${3:-both}
[ "$layers" = both ] && layers="threads fibers"
[ "$layers" = all ] && layers="threads fibers fibers4"
LOGS=${LOGS:-$(mktemp -d)}
mkdir -p "$LOGS"
cd "$ws"

files=$(ls std/tasks*_tests.blood std/tasks/*_tests.blood std/rt/fiber*_tests.blood std/rt/trap_catch_tests.blood std/sync/*_tests.blood std/sys/poll/*_tests.blood std/sys/poll_tests.blood std/sys/net*_tests.blood std/sys/unix_tests.blood std/sys/dns_tests.blood std/rt/blocking_leave_tests.blood std/os/net_tests.blood std/os/unix_tests.blood std/os/poll_entry_tests.blood std/sys/fs_tests.blood std/sys/stdio_tests.blood std/sys/process_tests.blood std/sys/process/*_tests.blood std/sys/read_pipe_tests.blood std/sys/signals_tests.blood std/sys/signals/*_tests.blood std/sys/uring*_tests.blood std/extras/*_tests.blood)
protocols="pkg/tls pkg/http std/ws"
# These compile std without its sealed store inside the test, which is work for the processor and not a wait: about 60 s
# of processor time for slow1 and slow3 and 70 s for slow2, on every layer alike. A limit in wall time has to leave room
# for a busy machine: with half a core slow2 took 187 s, and slow3 ran out of 90 s beside the other tests.
slow1='std.tasks.external packages can map and cancel but cannot name task internals or test hooks=400'
slow2='std.tasks.parallel maps and mutable chunks borrow a frozen record only until join=400'
slow3='std.tasks.PoolTasks requires .Scheduler capability while Tasks.Deterministic compiles in caps: [] packages=400'
slow5='std.sync.P0-4 Part 1: Shared.with non-escaping trailing block passes at runtime and escaping view_of() is refused at check time=400'
# Maps 100,000 stacks: 2.3 s alone, and it has passed 10 s beside the other tests on a busy machine.
slow4='std.tasks.100,000 tasks sleep 100 ms of a paused clock=60'
# On a busy machine the kernel loses some of the 1,000 connection requests and sends them again after 1, 2, 4 and more
# seconds: rounds of 3 to 36 s were seen, each with that many TcpExtTCPSynRetrans, on builds before and after a change alike.
slow6='std.rt.fiber_io_tests.a thousand connections echo at once=90'
# Connects 308 times one after another while the test above runs. It ran out of its 10 s once, beside 200 such requests sent again.
slow7='std.rt.fiber_io_tests.of the tasks that accept on one listener, those that lose a connection do not stop their core=90'
# Flushes 256 times to the disk: 5 s of waiting where other programs write too, and it has passed 10 s.
slow8='std.sys.fs_tests.P1-2: Fs.write_atomic uses real SystemFs temp_seed on bare relative filenames and epoch-0 host dirs=60'
# Forks and joins a million tasks: 8 s on one scheduler of a busy machine.
slow9='std.tasks.a million forks and joins leave as many stacks mapped as the first ten thousand=90'
# Two tasks compute against each other until one has had its turn 1,000 times: 2 to 4 s alone on 4 cores, stealing or not. It
# ran out of its 10 s once, on 8 schedulers of 6 cores.
slow10='std.rt.a stack taken from another scheduler'"'"'s list is not trimmed any more=60'
# Starts 12,500 tasks and names each: 2 to 4 s alone, and 40 to 95 s beside 40 computing processes on 4 cores, on builds before
# and after a change alike. The tests of stealing compute beside it, and it ran out of its 10 s.
slow11='std.tasks.a list of 12,500 waiting tasks has each once, with its state, start and place=90'
# Wakes 1,000 tasks 1,000 times from 8 threads: 3 to 6 s alone on 8 schedulers of 4 cores at a load of 100, on builds before and
# after a change alike. The other tests compute beside it, and it ran out of its 10 s.
slow12='std.rt.of 1,000,000 wakes from 8 outside threads each has its task run once=90'
# Writes a file 40 times, one after another, each flushed to the disk: one round took up to 3.5 s where other programs write
# too, on builds before and after a change alike, and in the suites it has passed 10 s on several builds.
slow13='std.tasks.a file call while its task holds a lock keeps the lock and lets the other tasks wait for it=90'
# 200,000 tasks that give way once each. With a move at every wait it took 7 to 113 s at a load of 60 to 100, with std before and
# after the change that it was measured for.
slow14='std.tasks.no stack is handed out while a task still runs on it=180'
# 5,000 hand-offs, each with a pause of 100 looks at a word: 4 to 6 s alone, and past 10 s beside another suite on 8 cores.
slow15='std.tasks.a wake between a task'"'"'s link and its switch waits until its stack is free, the first half=60'
slow16='std.tasks.a wake between a task'"'"'s link and its switch waits until its stack is free, the second half=60'

# A pause of 150,000 or 200,000 looks at a word gives way at each look (yield-in-spins.awk), and in the layer `migrate`
# each of those is a move to another thread: 16 rounds took 33 to 93 s at a load of 60, and run
# out of 10 s on an idle machine too.
moving1='std.sync.Channel<HeapPayload>: close wakes ALL parked bounded senders and returns intact owned Bytes+Vec under poison'
moving2='std.sync.Channel<u64>: close and last Sink.release wake ALL parked native receivers with zero lost wakeups'
moving3='std.sync.Channel<u64>: coalesced burst wakes all parked concurrent consumers without closing'

spinning='atomic channel mutex semaphore shared wait_flag'
keep=$(mktemp -d)
put_back() { for f in $spinning; do [ ! -f "$keep/$f" ] || cp "$keep/$f" "std/sync/${f}_tests.blood"; done; }
trap 'put_back; rm -rf "$keep"' EXIT
trap 'exit 130' INT TERM
for f in $spinning; do cp "std/sync/${f}_tests.blood" "$keep/$f"; done

status=0
for layer in $layers; do
    steal=${BLOOD_FIBER_STEAL:-1} move=0 spins=10
    case $layer in
        threads) value=threads workers=1 ;;
        fibers) value=fibers workers=1 ;;
        fibers4) value=fibers workers=4 ;;
        fibers8) value=fibers workers=8 ;;
        migrate) value=fibers workers=4 move=1 spins=200 ;;
        *) echo "suites.sh: no layer $layer" >&2; exit 2 ;;
    esac
    put_back
    if [ $value = fibers ]; then
        for f in $spinning; do awk -f "$here/yield-in-spins.awk" "$keep/$f" >"std/sync/${f}_tests.blood"; done
    fi
    "$here/protocols/packages.sh" "$PWD" $value
    log=$LOGS/$layer.log
    log2=$LOGS/$layer.protocols.log
    # shellcheck disable=SC2086
    BLOOD_TASKS=$value BLOOD_FIBER_WORKERS=$workers BLOOD_FIBER_STEAL=$steal BLOOD_FIBER_MIGRATE=$move BLOOD_TASKS_CHECK=1 ${RUN:-} "$blood" test $files --timeout 10 --timeout "$slow1" --timeout "$slow2" --timeout "$slow3" --timeout "$slow4" --timeout "$slow5" --timeout "$slow6" --timeout "$slow7" --timeout "$slow8" --timeout "$slow9" --timeout "$slow10" --timeout "$slow11" --timeout "$slow12" --timeout "$slow13" --timeout "$slow14" --timeout "$slow15" --timeout "$slow16" --timeout "$moving1=$spins" --timeout "$moving2=$spins" --timeout "$moving3=$spins" >"$log" 2>&1 || :
    # 60 s: the tests of RSA keys only compute, and three of them ran out of 20 s on a busy machine, on both layers.
    # shellcheck disable=SC2086
    BLOOD_TASKS=$value BLOOD_FIBER_WORKERS=$workers BLOOD_FIBER_STEAL=$steal BLOOD_FIBER_MIGRATE=$move BLOOD_TASKS_CHECK=1 ${RUN:-} "$blood" test $protocols --timeout 60 >"$log2" 2>&1 || :
    ran=1
    for l in "$log" "$log2"; do
        name=$layer
        [ "$l" = "$log" ] || name="$layer, protocols"
        summary=$(grep '^\(ok \)\{0,1\}listed=' "$l" || :)
        echo "$name: ${summary:-no summary, see $l}"
        [ -n "$summary" ] || { status=1; ran=0; continue; }
        case $summary in *refused=0*) ;; *) echo "$name: refused tests, see $l"; status=1 ;; esac
    done
    [ $ran = 1 ] || continue
    awk '/ \(depth [0-9]+, / { name = $0; sub(/ \(depth [0-9]+, .*$/, "", name) }
         /^  (fail|timeout|crash|trap) / { print $1 "\t" name }' "$log" "$log2" | sort -u >"$LOGS/$layer.outcomes"
    # A name marked "? " may time out and one marked "! " may fail: left out here, whether it did or not.
    sed -n 's/^? \(.*[^ ]\) *\t.*/timeout\t\1/p' "$here/failing-on-$layer.txt" >"$LOGS/$layer.tolerated"
    sed -n 's/^! \(.*[^ ]\) *\t.*/fail\t\1/p' "$here/failing-on-$layer.txt" >>"$LOGS/$layer.tolerated"
    late=$(grep -cxFf "$LOGS/$layer.tolerated" "$LOGS/$layer.outcomes" || :)
    grep -vxFf "$LOGS/$layer.tolerated" "$LOGS/$layer.outcomes" | cut -f2 | sort -u >"$LOGS/$layer.failed" || :
    grep -v '^[#?!]' "$here/failing-on-$layer.txt" | sed 's/ *\t.*//' | grep . | sort -u >"$LOGS/$layer.listed" || :
    if diff -u "$LOGS/$layer.listed" "$LOGS/$layer.failed" >"$LOGS/$layer.diff"; then
        echo "$layer: failures match the list ($(wc -l <"$LOGS/$layer.listed"), and ${late:-0} that may fail did)"
    else
        echo "$layer: failures differ from the list (- listed but passed, + failed but not listed)"
        grep '^[-+][^-+]' "$LOGS/$layer.diff" || :
        status=1
    fi
done
exit $status
