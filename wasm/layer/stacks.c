// The stack switch of Blood's stackful tasks (std/rt/fiber*.blood of the Myaku fork) over the WASIX
// context calls (wasix/context.h). The runtime finds the two functions here through dlsym and calls
// them where its Linux x86-64 build calls its machine code:
//   blood_stack_switch(save, load) stores what names this stack at save, runs the stack that load
//   names and returns when this one is switched to again.
//   blood_stack_leave(0, load) is the last switch of a task that has ended.
// A stack that never ran is the frame the runtime built: the function at word 3, its argument at word 4.
#include <stdint.h>
#include <wasi/api.h>

typedef unsigned long long u64;
#define WX(name) __attribute__((import_module("wasix_32v1"), import_name(#name)))
WX(context_create) int wx_context_create(u64 *id, void (*entrypoint)(void));
WX(context_switch) int wx_context_switch(u64 id);
WX(context_destroy) int wx_context_destroy(u64 id);

// The shadow stack pointer of this instance (stack-pointer.s). The engine keeps each context's
// call stack; the shadow stack in linear memory is the task's own and is switched here.
uintptr_t blood_sp_get(void);
void blood_sp_set(uintptr_t sp);

// A suspended stack is named by the address of this record, which lies on it.
#define SUSPENDED 0x6b63617473646c62ull
struct suspended { u64 mark; u64 context; };

// Each thread is a context environment of its own; its first context is 0.
static _Thread_local u64 running;
static _Thread_local u64 ended;
static _Thread_local u64 *first_frame;

// A context cannot destroy itself: the next one to run destroys the one that ended.
static void destroy_ended(void) {
  if (!ended) return;
  u64 id = ended;
  ended = 0;
  wx_context_destroy(id);
}

static void first_run(void) {
  u64 *frame = first_frame;
  u64 (*task)(u64) = (u64 (*)(u64))(uintptr_t)frame[3];
  u64 argument = frame[4];
  destroy_ended();
  blood_sp_set((uintptr_t)frame - 16);
  task(argument);
  __builtin_trap();
}

static void run(u64 load) {
  struct suspended *to = (struct suspended *)(uintptr_t)load;
  u64 id;
  if (to->mark == SUSPENDED) id = to->context;
  else {
    first_frame = (u64 *)(uintptr_t)load;
    if (wx_context_create(&id, first_run) != 0) __builtin_trap();
  }
  running = id;
  if (wx_context_switch(id) != 0) __builtin_trap();
}

void blood_stack_switch(u64 save, u64 load) {
  struct suspended here = { SUSPENDED, running };
  uintptr_t sp = blood_sp_get();
  *(u64 *)(uintptr_t)save = (u64)(uintptr_t)&here;
  run(load);
  running = here.context;
  blood_sp_set(sp);
  destroy_ended();
}

void blood_stack_leave(u64 save, u64 load) {
  (void)save;
  ended = running;
  run(load);
  __builtin_trap();
}

// A host without contexts answers every context call ENOTSUP or ENOSYS; one that has them refuses to
// destroy the running context as an invalid call.
static int host_has_contexts(void) {
  int e = wx_context_destroy(0);
  return e != __WASI_ERRNO_NOTSUP && e != __WASI_ERRNO_NOSYS;
}

// The address dlsym answers for a name of this file, 0 for any other and on a host without contexts.
long long blood_stack_symbol(const char *name) {
  static const struct { const char *name; void (*at)(u64, u64); } symbols[] = {
    { "blood_stack_switch", blood_stack_switch },
    { "blood_stack_leave", blood_stack_leave },
  };
  for (unsigned i = 0; i < sizeof symbols / sizeof symbols[0]; i++) {
    const char *a = symbols[i].name, *b = name;
    while (*a && *a == *b) { a++; b++; }
    if (*a == *b) return !host_has_contexts() ? 0 : (long long)(uintptr_t)symbols[i].at;
  }
  return 0;
}
