// Runs a WASIX program that switches contexts in a page or a worker: a minimal WASI (arguments,
// environment, clock, output, random) over the context shim. It has no files and no sockets.
// The program's one wait, poll_oneoff on the clock, suspends on a promise (JSPI): the page's event
// loop turns while every task waits.
import { installWasixContexts } from "./contexts.ts";

const OK = 0, BADF = 8, NOSYS = 52;
class Exit { constructor(code) { this.code = code; } }

/** Runs `module` to its end. `write(fd, text)` gets its output. Answers its exit code. */
export async function runProgram(module, { args, env = {}, write }) {
  const enc = new TextEncoder(), dec = new TextDecoder();
  let instance;
  const memory = { get buffer() { return instance.exports.memory.buffer; } };
  const view = () => new DataView(memory.buffer);
  const list = (texts) => texts.map((t) => enc.encode(`${t}\0`));
  const argv = list(args), envs = list(Object.entries(env).map(([k, v]) => `${k}=${v}`));
  const sizes = (rows) => (countAt, bytesAt) => {
    view().setUint32(countAt, rows.length, true);
    view().setUint32(bytesAt, rows.reduce((n, r) => n + r.length, 0), true);
    return OK;
  };
  const fill = (rows) => (table, at) => {
    for (const r of rows) { view().setUint32(table, at, true); new Uint8Array(memory.buffer).set(r, at); table += 4; at += r.length; }
    return OK;
  };
  const now = (clock) => BigInt(Math.round((clock === 0 ? performance.timeOrigin + performance.now() : performance.now()) * 1e6));
  const calls = {
    args_sizes_get: sizes(argv), args_get: fill(argv),
    environ_sizes_get: sizes(envs), environ_get: fill(envs),
    clock_time_get(clock, _precision, at) { view().setBigUint64(at, now(clock), true); return OK; },
    clock_res_get(_clock, at) { view().setBigUint64(at, 1000n, true); return OK; },
    random_get(at, n) { crypto.getRandomValues(new Uint8Array(memory.buffer, at, n)); return OK; },
    fd_write(fd, iov, count, at) {
      if (fd !== 1 && fd !== 2) return BADF;
      let total = 0;
      for (let i = 0; i < count; i++) {
        const from = view().getUint32(iov + 8 * i, true), n = view().getUint32(iov + 8 * i + 4, true);
        write(fd, dec.decode(new Uint8Array(memory.buffer, from, n).slice()));
        total += n;
      }
      view().setUint32(at, total, true);
      return OK;
    },
    fd_prestat_get: () => BADF,
    proc_exit(code) { throw new Exit(code); },
    // Clock subscriptions only: 48 bytes each, the kind at 8, the clock at 16, the time at 24, the flags at 40.
    async poll_oneoff(subs, events, count, at) {
      const v = view();
      let first = null;
      for (let i = 0; i < count; i++) {
        const sub = subs + 48 * i;
        if (v.getUint8(sub + 8) !== 0) continue;
        const time = v.getBigUint64(sub + 24, true);
        const ns = v.getUint16(sub + 40, true) & 1 ? time - now(v.getUint32(sub + 16, true)) : time;
        if (!first || ns < first.ns) first = { ns, data: v.getBigUint64(sub, true) };
      }
      if (!first) return NOSYS;
      await new Promise((end) => setTimeout(end, Math.max(0, Math.ceil(Number(first.ns) / 1e6))));
      new Uint8Array(memory.buffer, events, 32).fill(0);
      view().setBigUint64(events, first.data, true);
      view().setUint32(at, 1, true);
      return OK;
    },
  };
  // An address past 2 GiB arrives as a negative number.
  for (const [name, call] of Object.entries(calls)) calls[name] = (...a) => call(...a.map((x) => (typeof x === "number" ? x >>> 0 : x)));
  calls.poll_oneoff = new WebAssembly.Suspending(calls.poll_oneoff);
  const imports = { wasi_snapshot_preview1: calls };
  const contexts = installWasixContexts(imports, memory);
  // A call this host does not have answers ENOSYS.
  for (const i of WebAssembly.Module.imports(module)) (imports[i.module] ??= {})[i.name] ??= () => NOSYS;
  instance = new WebAssembly.Instance(module, imports);
  contexts.bind(instance.exports);
  try { await contexts.run(instance.exports._start); return 0; } catch (e) { if (e instanceof Exit) return e.code; throw e; }
}
