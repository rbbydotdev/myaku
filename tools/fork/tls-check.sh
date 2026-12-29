#!/bin/sh
# Check tls-words.txt against the source: every thread-local word std declares and every thread-local
# cell the compiler emits is listed, and the words listed as a task's are exactly those the switch swaps.
# The words std declares are the constants TLS_<name>: u64 = <offset> below 512 of the files in $files.
# The cells are searched for in every file of the compiler: where one is defined, in the runtime's table or in emitted
# text, and where one's address is taken. A definition put together in a way this cannot read still shows at its use.
# Usage: tls-check.sh [checkout]
set -eu
here=$(cd "$(dirname "$0")" && pwd)
cd "${1:-$here/../..}"
python3 -I - "$here/tls-words.txt" <<'PY'
import glob, os, re, subprocess, sys

rows, bad = {}, []
for line in open(sys.argv[1]):
    if line.startswith('#') or not line.strip():
        continue
    name, place, owner, _why = line.rstrip('\n').split('\t')
    rows[name] = (place, owner)
    if 'owed' in line.lower():
        bad.append(f'{name}: something is still owed')
    if owner not in ('task', 'thread', 'held'):
        bad.append(f'{name}: owner is {owner}')

# Files whose TLS_ constants are offsets into RtTls; other files use the prefix for blocks of their own.
files = ['std/rt/mem.blood', 'std/rt/sync.blood', 'std/sync/mutex.blood', 'std/hot.blood', 'std/rt/fiber.blood', 'std/rt/fiber_det.blood']
not_words = re.compile(r'^TLS_BYTES$|^TLS_LEGACY_BYTES$|_FLAG_|_MASK_DEPTH_|_SHIELD_MASK$|_MASK_PENDING|FREE_')
declared = {}
for f in files:
    for name, at in re.findall(r'^(?:pub|priv) const (TLS_\w+): u64 = ([\d_]+)(?:u64)?;?', open(f).read(), re.M):
        if not not_words.search(name):
            declared[name] = int(at.replace('_', '')) // 8
temp = subprocess.run(['grep', '-rhoE', r'const TLS_TEMP_SIGBLOCK: u64 = \w+', 'std'], capture_output=True, text=True).stdout
if temp:
    declared['TLS_TEMP_SIGBLOCK'] = int(re.search(r'= (\d+)', temp).group(1)) // 8
for name, word in declared.items():
    if name not in rows:
        bad.append(f'{name} (word {word}) is not listed: does a task own it?')
    elif rows[name][0] != f'word {word}':
        bad.append(f'{name} is word {word}, listed as {rows[name][0]}')
sources = {}
for f in glob.glob('compiler/**/*.blood', recursive=True):
    if not f.endswith('_tests.blood'):
        sources[f] = ''.join(l for l in open(f) if not l.lstrip().startswith('//'))
consts = dict(re.findall(r'const (\w+): (?:view )?str = "([^"$]*)"', '\n'.join(sources.values())))
cells = {}
unread = []
for f, text in sorted(sources.items()):
    for name in re.findall(r'sym: "(@\w+)".*RtStorage\.Tls', text):
        cells.setdefault(name, f)
    # `@name = <linkage> thread_local global`, the model written out, in `${tls}` or as a call of rt_tls_model.
    for line in text.split('\n'):
        for lhs in re.findall(r'(@[^\s"=]+) = (?:(?!\\n)[^"])*?(?:thread_local|\$\{?tls\b|rt_tls_model\()(?:(?!\\n).)*?global', line):
            unread.append((f, lhs))
    # Its address, by the intrinsic or by rt_tls_addr_call.
    for arg in re.findall(r'threadlocal\.address\.p0\(ptr (@[^\s)]+)\)', text) + re.findall(r'rt_tls_addr_call\([^()]*"(@[^"]+)"\)', text):
        unread.append((f, arg))
for f, raw in unread:
    name = re.sub(r'\$\{?(\w+)\}?', lambda m: consts.get(m.group(1), '*'), raw)
    # One name per callback: a family.
    name = re.sub(r'\*.*', '*', name)
    if name != '@*':
        cells.setdefault(name, f)
for name in cells:
    if name not in rows:
        bad.append(f'{name} ({cells[name]}) is not listed: does a task own it?')
for name in rows:
    if name not in declared and name not in cells and name != 'TLS_TEMP_SIGBLOCK':
        bad.append(f'{name} is listed, and no longer declared')

fiber = open('std/rt/fiber.blood').read()
swap = ''.join(re.search(rf'priv fn {f}.*?\n}}', fiber, re.S).group(0) for f in ('fiber_tls_swap', 'fiber_own_swap'))
swapped = {f'word {i}' for a, b in re.findall(r'i = (\d+)u64\n.*?while i < (\d+)u64', swap, re.S) for i in range(int(a), int(b))}
swapped |= {f'word {int(at) // 8}' for at in re.findall(r'fb_set\(t, (\d+)u64,', swap)}
swapped |= set(re.findall(r'rt_state_set\((STATE_\w+)', swap))
# What only the compiler can name is moved by blood_rt_task_words: loaded and stored there, under its own name.
words = 'compiler/llvm/runtime/task_words.blood'
moved = re.sub(r'\$\{?(\w+)\}?', lambda m: consts.get(m.group(1), m.group(0)), sources.get(words, ''))
own_words = {name for name in cells if re.search(rf'{name}\b', moved)}
for name, (place, owner) in rows.items():
    if place == 'task_words' and name not in own_words:
        bad.append(f'{name}: a task owns it, {words} leaves it out' + ('' if os.path.exists(words) else ' (no such file)'))
    if name in own_words and owner != 'held' and place != 'task_words':
        bad.append(f'{name}: {words} names it, and no row says a task owns it')
owned = {place for place, owner in rows.values() if owner == 'task' and place != 'task_words'}
bad += [f'{p}: a task owns it, the switch leaves it out' for p in sorted(owned - swapped)]
bad += [f'{p}: the switch swaps it, and no row says a task owns it' for p in sorted(swapped - owned)]

for b in bad:
    print(b)
print(f'thread-local words: {len(declared)} words, {len(cells)} cells, {len(owned)} moved by std, {len(own_words)} known to the compiler\'s switch' + (', all accounted for' if not bad else ''))
sys.exit(bool(bad))
PY
