#!/bin/sh
# Copy the packages whose suites suites.sh runs from this checkout into a workspace that holds std/, and add them to its
# workspace.blood.
#
#   packages.sh <workspace> [threads|fibers]
#
# For `fibers` the empty loops in which a test waits for a gate give way (yield-in-gates.awk), in the copies only.
# pkg/http/h3 stays out: it needs the C library of pkg/quic.
set -eu
here=$(cd "$(dirname "$0")" && pwd)
repo=$(cd "$here/../../.." && pwd)
ws=$1
mkdir -p "$ws/pkg"
for p in tls http html schedule verify; do rsync -a --delete --exclude /http/h3 "$repo/pkg/$p" "$ws/pkg/"; done
if [ "${2:-threads}" = fibers ]; then
    (cd "$repo" && grep -rlE 'gate[a-z_]*\(.*\) [=!]= [01]u8 \{ \(\) \}' pkg/http pkg/tls --include='*_tests.blood') | while read -r f; do
        [ ! -f "$ws/$f" ] || awk -f "$here/yield-in-gates.awk" "$repo/$f" >"$ws/$f"
    done
fi
[ -f "$ws/workspace.blood" ] || echo 'Workspace { members: ["std"] }' >"$ws/workspace.blood"
for m in pkg/tls pkg/tls/io pkg/html pkg/schedule pkg/verify pkg/http pkg/http/tls ${EXTRA_MEMBERS:-}; do
    grep -qF "\"$m\"" "$ws/workspace.blood" || sed -i "s|\"\\( *\\)\\]|\", \"$m\"\\1]|" "$ws/workspace.blood"
done
