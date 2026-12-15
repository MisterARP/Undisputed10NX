// Routes calls to imported stubs to their HLE implementation.
#include <stdlib.h>
#include <string.h>
#if !defined(__EMSCRIPTEN__) && !defined(__SWITCH__)
#include <execinfo.h>
#endif

#include "../func_table.h"
#include "hle.h"
#include "hle_diag.h"

extern const HleEntry g_hle_table[];
extern const unsigned g_hle_table_count;

int g_hle_log;
static HleFunc *g_resolved;
static uint8_t *g_warned;
static uint8_t *g_diag_cat;  // D1: 1 = sceAtrac*, 2 = sceMpeg*, 3 = __sceSas* (counted in g_hle_diag)

static HleFunc resolve(const char *name) {
    for (unsigned k = 0; k < g_hle_table_count; k++)
        if (!strcmp(g_hle_table[k].name, name)) return g_hle_table[k].fn;
    return NULL;
}

void hle_init(void) {
    g_resolved = calloc(g_import_count, sizeof *g_resolved);
    g_warned = calloc(g_import_count, 1);
    g_diag_cat = calloc(g_import_count, 1);
    unsigned done = 0;
    for (unsigned k = 0; k < g_import_count; k++) {
        if ((g_resolved[k] = resolve(g_imports[k].name))) done++;
        if (!strncmp(g_imports[k].name, "sceAtrac", 8)) g_diag_cat[k] = 1;
        else if (!strncmp(g_imports[k].name, "sceMpeg", 7)) g_diag_cat[k] = 2;
        else if (!strncmp(g_imports[k].name, "__sceSas", 8)) g_diag_cat[k] = 3;
    }
    fprintf(stderr, "HLE: %u/%u imports implemented\n", done, g_import_count);
}

#ifdef __SWITCH__
extern volatile const char *g_nx_last_hle_name;
extern volatile uint32_t g_nx_last_hle_ra;
extern volatile uint32_t g_nx_last_hle_args[4];
#endif

// Bring-up trace (UndisputedNX): the first HLE_TRACE_FIRST calls in full, then every 3 s the most
// called imports, so a log from the console shows where the game is waiting.
#define HLE_TRACE_FIRST 4000
static uint32_t *g_calls;
void sched_dump(void);
int sched_current_id(void);
static int noisy(const char *n) {
    static const char *const skip[] = {"sceKernelLockLwMutex", "sceKernelUnlockLwMutex", "sceKernelGetThreadId",
        "sceKernelCpuSuspendIntr", "sceKernelCpuResumeIntr", "sceKernelSignalSema", "sceKernelWaitSema",
        "sceKernelPollSema", "sceKernelIsCpuIntrEnable", "sceKernelTryLockLwMutex_600"};
    if (!strncmp(n, "__sceSas", 8)) return 1;
    for (unsigned k = 0; k < sizeof skip / sizeof *skip; k++) if (!strcmp(n, skip[k])) return 1;
    return 0;
}
static void trace(Ctx *c, uint32_t idx) {
    static unsigned first;
    static uint64_t last;
    if (!g_calls) g_calls = calloc(g_import_count, sizeof *g_calls);
    g_calls[idx]++;
    if (first < HLE_TRACE_FIRST && !noisy(g_imports[idx].name)) {
        first++;
        fprintf(stderr, "[HLE] %X %s(%08X, %08X, %08X, %08X) ra=%08X\n", sched_current_id(), g_imports[idx].name, c->r[4], c->r[5],
                c->r[6], c->r[7], c->r[31]);
    }
    uint64_t now = hle_time_us();
    if (now - last < 3000000) return;
    last = now;
    fprintf(stderr, "[HLE-TOP]");
    for (int n = 0; n < 8; n++) {
        unsigned best = 0;
        for (unsigned k = 1; k < g_import_count; k++) if (g_calls[k] > g_calls[best]) best = k;
        if (!g_calls[best]) break;
        fprintf(stderr, " %s=%u", g_imports[best].name, g_calls[best]);
        g_calls[best] = 0;
    }
    fprintf(stderr, " | ultima=%s ra=%08X\n", g_imports[idx].name, c->r[31]);
    static int dumps;
    if (dumps++ < 6 || dumps % 10 == 0) sched_dump();
    memset(g_calls, 0, g_import_count * sizeof *g_calls);
}

// hle_trace_unique(seconds): for that long, log every distinct (call, return address) pair once, with its
// arguments and thread: shows what a stuck screen loops on.
uint32_t hle_current_thread_id(void);
void net_pending_events(Ctx *c);
static uint64_t g_uniq_until;
static uint32_t g_uniq_seen[1024][2];
static int g_uniq_n;
void hle_trace_unique(int seconds) {
    g_uniq_until = hle_time_us() + (uint64_t)seconds * 1000000u;
    g_uniq_n = 0;
    fprintf(stderr, "[TRACE] distinct calls for %d s\n", seconds);
}
static void trace_unique(const ImportEntry *e, uint32_t idx, Ctx *c) {
    if (!g_uniq_until) return;
    if (hle_time_us() > g_uniq_until) { g_uniq_until = 0; fprintf(stderr, "[TRACE] end\n"); return; }
    for (int k = 0; k < g_uniq_n; k++)
        if (g_uniq_seen[k][0] == idx && g_uniq_seen[k][1] == c->r[31]) return;
    if (g_uniq_n >= 1024) return;
    g_uniq_seen[g_uniq_n][0] = idx;
    g_uniq_seen[g_uniq_n++][1] = c->r[31];
    fprintf(stderr, "[TRACE] %X %s(%08X, %08X, %08X, %08X) ra=%08X\n", hle_current_thread_id(), e->name, c->r[4], c->r[5],
            c->r[6], c->r[7], c->r[31]);
}

extern volatile int g_ui_pause;
void hle_pause_point(void);
void hle_call(Ctx *c, uint32_t idx) {
    const ImportEntry *e = &g_imports[idx];
    trace_unique(e, idx, c);
    if (__builtin_expect(g_ui_pause, 0)) hle_pause_point();
    net_pending_events(c);
    HleFunc fn = g_resolved[idx];
    trace(c, idx);
#ifdef __SWITCH__
    g_nx_last_hle_name = e->name;
    g_nx_last_hle_ra = c->r[31];
    g_nx_last_hle_args[0] = c->r[4];
    g_nx_last_hle_args[1] = c->r[5];
    g_nx_last_hle_args[2] = c->r[6];
    g_nx_last_hle_args[3] = c->r[7];
#endif
    HLOG("%s(%08X, %08X, %08X, %08X) ra=%08X\n", e->name, c->r[4], c->r[5], c->r[6], c->r[7],
         c->r[31]);
#if !defined(__EMSCRIPTEN__) && !defined(__SWITCH__)
    // HLE_BT=name: print the guest call chain (host frames are f_<address>)
    static const char *bt_name;
    static int bt_init;
    if (!bt_init) { bt_init = 1; bt_name = getenv("HLE_BT"); }
    if (bt_name && !strcmp(bt_name, e->name)) {
        void *bt[64];
        int n = backtrace(bt, 64);
        fprintf(stderr, "backtrace at %s:\n", e->name);
        backtrace_symbols_fd(bt, n, 2);
    }
#endif
    if (fn) {
        fn(c);
    } else {
        if (!g_warned[idx]) {
            g_warned[idx] = 1;
            fprintf(stderr, "HLE: unimplemented %s::%s (returning 0) ra=%08X\n", e->lib, e->name,
                    c->r[31]);
        }
        c->r[2] = 0;
    }
    if (g_hle_log && fn) HLOG("  -> %08X\n", c->r[2]);
    if (g_diag_cat[idx]) {  // D1: calls and error results of sceAtrac* / sceMpeg* / __sceSas*
        uint32_t v = c->r[2];
        int err = (v >> 28) == 0x8u;  // PSP error codes (0x8xxxxxxx); GetEndFlag returns masks like 0xFFFFFFxx
        if (g_diag_cat[idx] == 1) {
            g_hle_diag.at_calls++;
            if (err) { g_hle_diag.at_errs++; g_hle_diag.at_last_err = v; g_hle_diag.at_last_err_fn = e->name; }
        } else if (g_diag_cat[idx] == 2) {
            g_hle_diag.mp_calls++;
            if (err) { g_hle_diag.mp_errs++; g_hle_diag.mp_last_err = v; g_hle_diag.mp_last_err_fn = e->name; }
        } else {
            g_hle_diag.sas_calls++;
            if (err) { g_hle_diag.sas_errs++; g_hle_diag.sas_last_err = v; g_hle_diag.sas_last_err_fn = e->name; }
        }
    }
    sched_check_events();
}

// Call back into guest code from an HLE function, on the current thread
// (below its stack pointer). The caller's registers are preserved; v0 is
// left holding the guest function's return value.
void hle_call_guest(Ctx *c, uint32_t fn, uint32_t a0, uint32_t a1, uint32_t a2) {
    Ctx saved = *c;
    c->r[4] = a0;
    c->r[5] = a1;
    c->r[6] = a2;
    c->r[29] = (c->r[29] - 0x100) & ~15u;
    c->r[31] = 0;
    call_indirect(c, fn);
    uint32_t v0 = c->r[2];
    *c = saved;
    c->r[2] = v0;
}
