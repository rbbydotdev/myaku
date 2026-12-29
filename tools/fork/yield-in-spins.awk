# Gives way at the top of each loop of a test that busy-waits, on cheap tasks only: a loop whose condition or
# first lines read a word that another task changes. Line numbers stay as they are.
# These tests also start as many jobs as the thread pool is wide and have them wait for each other. `par_map` runs only
# `Tasks.width()` jobs at once, on cheap tasks the scheduler count, so its call becomes `run_workers`, a task for each job.
#   awk -f yield-in-spins.awk tests.blood >edited.blood
{ line[NR] = $0 }
END {
    for (i = 1; i <= NR; i++) {
        if (line[i] ~ /^ *(while .*|loop.*) \{( continue \}| *\})?$/) {
            near = line[i]
            for (k = 1; k <= 6 && i + k <= NR; k++) near = near "\n" line[i + k]
            if (near ~ /[.]load\(|atomic_load_at|while spin|is_closed\(\)|wake_pending/) sub(/ \{/, " { if std.rt.fiber_on() { std.tasks.fiber_yield() };", line[i])
        }
        if (match(line[i], /std\.tasks\.par_map\([a-z]+\.view_of\(\), [a-z0-9_]+\)/)) {
            call = substr(line[i], RSTART, RLENGTH)
            jobs = call; sub(/^[^(]*\(/, "", jobs); sub(/\..*/, "", jobs)
            job = call; sub(/^.*, /, "", job); sub(/\)$/, "", job)
            line[i] = substr(line[i], 1, RSTART - 1) "std.tasks.run_workers(" jobs ".len(), { i => " job "(" jobs "[i]) })" substr(line[i], RSTART + RLENGTH)
        }
        if (match(line[i], /std\.tasks\.par_map\([a-z]+\.view_of\(\)\) \{ [a-z]+ => /)) {
            call = substr(line[i], RSTART, RLENGTH)
            jobs = call; sub(/^[^(]*\(/, "", jobs); sub(/\..*/, "", jobs)
            job = call; sub(/^.*\{ /, "", job); sub(/ => $/, "", job)
            line[i] = substr(line[i], 1, RSTART - 1) "std.tasks.run_workers(" jobs ".len()) { " job "_i => let " job " = " jobs "[" job "_i]; " substr(line[i], RSTART + RLENGTH)
        }
        print line[i]
    }
}
