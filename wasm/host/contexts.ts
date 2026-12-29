// The WASIX context calls (wasix_32v1 context_create, context_switch, context_destroy; the contract
// is wasix/context.h of wasix-libc) for a JavaScript host, over JSPI. A context is one call of its
// entrypoint through WebAssembly.promising, and context_switch suspends the caller's stack until it
// is switched to again. The program's start runs through run(), so every stack has a promising call
// at its foot. This file imports nothing: any host that instantiates a WASIX program can use it.
//
//   const contexts = installWasixContexts(imports, memory);
//   const instance = new WebAssembly.Instance(module, imports);
//   contexts.bind(instance.exports);
//   await contexts.run(instance.exports._start);

type Imports = Record<string, Record<string, unknown>>;
/** The program's memory, read at each call: a grown memory has a new buffer. */
export interface ProgramMemory { readonly buffer: ArrayBufferLike }
/** JSPI's two entries, as the engine has them. An engine without them has no contexts. */
export interface JspiEngine {
  Suspending?: new (f: Function) => unknown;
  promising?(f: Function): (...a: number[]) => Promise<unknown>;
}

const ERRNO_SUCCESS = 0;
const ERRNO_INVAL = 28;
const ERRNO_NOTSUP = 58;
const MAIN = 0n;

/** What unwinds the stack of a suspended context that was destroyed. */
const DESTROYED = new Error("The context was destroyed.");

interface Context {
  /** Set until the first switch to it: starts the entrypoint on a stack of its own. */
  start: (() => Promise<unknown>) | null;
  /** Set while suspended: ends the context_switch that suspended it, with an errno or an error. */
  resume: ((errno: number) => void) | null;
  fail: ((error: unknown) => void) | null;
}

export interface WasixContexts {
  /** The instance's exports: an entrypoint is an index of its exported function table. */
  bind(exports: WebAssembly.Exports): void;
  /** Runs the program's start as the main context, once. Settles as the start does. */
  run(start: Function, ...args: number[]): Promise<unknown>;
}

export function installWasixContexts(imports: Imports, memory: ProgramMemory, engine: JspiEngine = WebAssembly as unknown as JspiEngine): WasixContexts {
  const wasix = imports.wasix_32v1 ??= {};
  const { Suspending, promising } = engine;
  // No context-switching environment: each call answers ENOTSUP, as the contract states.
  if (!Suspending || !promising) {
    wasix.context_create = wasix.context_switch = wasix.context_destroy = (): number => ERRNO_NOTSUP;
    return { bind() {}, async run(start, ...args) { return start(...args); } };
  }

  const contexts = new Map<bigint, Context>([[MAIN, { start: null, resume: null, fail: null }]]);
  const starters = new Map<number, () => Promise<unknown>>();
  let table: WebAssembly.Table | null = null;
  let active = MAIN;
  let next = 1n;

  // An entrypoint that returns or fails ends its context. The main context then gets the failure,
  // as in Wasmer, so the program ends with it (an exit call inside a context is one such failure).
  const ended = (id: bigint, error: unknown): void => {
    contexts.delete(id);
    if (error === DESTROYED) return;
    const main = contexts.get(MAIN)!;
    const fail = main.fail!;
    main.resume = main.fail = null;
    active = MAIN;
    fail(error);
  };

  wasix.context_create = (idPtr: number, entrypoint: number): number => {
    if (!table) return ERRNO_NOTSUP;
    const fn = entrypoint >>> 0 < table.length ? table.get(entrypoint >>> 0) : null;
    if (typeof fn !== "function") return ERRNO_INVAL;
    let start = starters.get(entrypoint);
    if (!start) starters.set(entrypoint, start = promising(fn) as () => Promise<unknown>);
    const id = next++;
    contexts.set(id, { start, resume: null, fail: null });
    new DataView(memory.buffer).setBigUint64(idPtr >>> 0, id, true);
    return ERRNO_SUCCESS;
  };
  wasix.context_switch = new Suspending((target: bigint): number | Promise<number> => {
    if (target === active) return ERRNO_SUCCESS;
    const to = contexts.get(target);
    if (!to) return ERRNO_INVAL;
    const from = contexts.get(active)!;
    const suspended = new Promise<number>((resume, fail) => { from.resume = resume; from.fail = fail; });
    active = target;
    if (to.resume) {
      const resume = to.resume;
      to.resume = to.fail = null;
      resume(ERRNO_SUCCESS);
    } else {
      const start = to.start!;
      to.start = null;
      start().then(() => ended(target, new Error(`Context ${target} returned from its entrypoint.`)), (e) => ended(target, e));
    }
    return suspended;
  });
  wasix.context_destroy = (target: bigint): number => {
    if (target === active || target === MAIN) return ERRNO_INVAL;
    const context = contexts.get(target);
    contexts.delete(target);
    context?.fail?.(DESTROYED);
    return ERRNO_SUCCESS;
  };

  return {
    bind(exports) {
      const t = exports.__indirect_function_table;
      if (t instanceof WebAssembly.Table) table = t;
    },
    async run(start, ...args) {
      try { return await promising(start)(...args); }
      finally {
        // The program is over: each stack still suspended unwinds, so the engine frees it.
        for (const context of contexts.values()) context.fail?.(DESTROYED);
        contexts.clear();
      }
    },
  };
}

/** True when the program imports the context calls: its start must then run through run(). */
export function importsWasixContexts(module: WebAssembly.Module): boolean {
  return WebAssembly.Module.imports(module).some((i) => i.module === "wasix_32v1" && i.name === "context_switch");
}
