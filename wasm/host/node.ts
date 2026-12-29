// Runs a program on Node 26 or newer: node:wasi for the files, the clock and the output, contexts.ts for the tasks.
// Usage: node wasm/host/node.ts PROGRAM.wasm [ARGS...]
// It has no sockets, no pipes and no child programs: a call for one answers ENOSYS.
import { readFileSync } from "node:fs";
import { basename } from "node:path";
import { WASI } from "node:wasi";
import { installWasixContexts } from "./contexts.ts";

const [file, ...args] = process.argv.slice(2);
if (!file) { console.error("Usage: node wasm/host/node.ts PROGRAM.wasm [ARGS...]"); process.exit(2); }
const module = new WebAssembly.Module(readFileSync(file));
const wasi = new WASI({ version: "preview1", args: [basename(file), ...args], env: { ...process.env, PWD: process.cwd() } as Record<string, string>, preopens: { "/": "/" }, returnOnExit: false });
const imports = wasi.getImportObject() as Record<string, Record<string, unknown>>;
class Exit { code: number; constructor(code: number) { this.code = code; } }
imports.wasi_snapshot_preview1!.proc_exit = (code: number) => { throw new Exit(code); };
for (const i of WebAssembly.Module.imports(module)) if (i.kind === "function") (imports[i.module] ??= {})[i.name] ??= () => 52;
let instance: WebAssembly.Instance;
const contexts = installWasixContexts(imports, { get buffer() { return (instance.exports.memory as WebAssembly.Memory).buffer; } });
instance = new WebAssembly.Instance(module, imports as WebAssembly.Imports);
wasi.finalizeBindings(instance);
contexts.bind(instance.exports);
try { await contexts.run(instance.exports._start as Function); } catch (e) { if (!(e instanceof Exit)) throw e; process.exitCode = e.code; }
