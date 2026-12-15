// Sampling profiler for tkdr-nx (F2.2; F2.5a: target chosen by role).
// TKDR_PROF_ROLE=gl (default since F2.5a: the GL thread, core 2, is the bottleneck) or ge.
// The sampler runs at prio 0x2A on a core OTHER than its target's, so it does not steal CPU from the
// thread it measures: gl (core 2) -> sampler on core 1 (GE, ~70% idle with F2.4); ge (core 1) -> core 0.
// TKDR_PROF_CORE=0..2 overrides the sampler's core.
// Writes 32-bit LE word pairs to sdmc:/switch/undisputednx/logs/profile.bin and flushes every 1 s.
#ifdef __SWITCH__

#include "switch_prof.h"
#include "switch_diag.h"

#include <switch.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <string.h>

#define PROF_PATH        "sdmc:/switch/undisputednx/logs/profile.bin"
#define PROF_PERIOD_NS   2000000ULL   // 500 samples/s
#define PROF_BUF_WORDS   4096u        // 16 KiB (~4 s max; flushed every 1 s)
#define PROF_STACK       0x4000u
#define PROF_PRIO        0x2A         // above GE/GL/Guest (0x2C)
#define PROF_MARK        0xFFFFFFFFu
#define PROF_OUTSIDE     0x7FFFFFFFu

static Thread s_thread;
static int s_role = NX_ROLE_GL;
static int s_core = 1;
static int s_running = 0;
static volatile int s_stop = 0;
static FILE *s_file = NULL;
static uintptr_t s_text_start = 0;
static uintptr_t s_text_end = 0;

static uint32_t s_words[PROF_BUF_WORDS];
static uint32_t s_count = 0;
static uint64_t s_samples = 0;
static uint64_t s_failed = 0;
static Result s_first_fail_rc = 0;
static const char *s_first_fail_op = NULL;

// UndisputedNX: log mode (TKDR_PROF=log, the default for now): no file; a histogram of sampled PCs
// (16-byte buckets of the .nro text) whose top entries go to the console log every 10 s. Symbolize them on
// the PC with aarch64-none-elf-addr2line -f -e work/build/undisputednx.elf 0x<off>.
static int s_log_mode;
#define HIST_N 8192u
// one histogram per sampled role: guest threads, the GE thread, the GL thread
static uint32_t s_hists_key[3][HIST_N], s_hists_cnt[3][HIST_N], s_hists_total[3], s_hists_out[3];
static uint32_t *s_hist_key = s_hists_key[0], *s_hist_cnt = s_hists_cnt[0];
static uint32_t s_hist_total, s_hist_out;
static int s_hist_role;
static void hist_select(int r) {
    s_hists_total[s_hist_role] = s_hist_total;
    s_hists_out[s_hist_role] = s_hist_out;
    s_hist_role = r;
    s_hist_key = s_hists_key[r];
    s_hist_cnt = s_hists_cnt[r];
    s_hist_total = s_hists_total[r];
    s_hist_out = s_hists_out[r];
}
static void hist_add(uint32_t off) {
    if (off == PROF_OUTSIDE) { s_hist_out++; s_hist_total++; return; }
    uint32_t k = off >> 4, h = (k * 2654435761u) & (HIST_N - 1);
    for (uint32_t n = 0; n < HIST_N; n++, h = (h + 1) & (HIST_N - 1)) {
        if (s_hist_cnt[h] && s_hist_key[h] != k) continue;
        s_hist_key[h] = k;
        s_hist_cnt[h]++;
        s_hist_total++;
        return;
    }
}
static void hist_print_one(const char *tag) {
    if (!s_hist_total) return;
    fprintf(stderr, "[PROF-TOP] %s %u samples (%u outside the .nro)", tag, s_hist_total, s_hist_out);
    for (int r = 0; r < 60; r++) {
        uint32_t best = 0, bi = 0;
        for (uint32_t i = 0; i < HIST_N; i++)
            if (s_hist_cnt[i] > best) { best = s_hist_cnt[i]; bi = i; }
        if (!best) break;
        fprintf(stderr, " %X:%u", s_hist_key[bi] << 4, best);
        s_hist_cnt[bi] = 0;
    }
    fputc('\n', stderr);
    fflush(stderr);
    for (uint32_t i = 0; i < HIST_N; i++) s_hist_cnt[i] = 0;
    s_hist_total = s_hist_out = 0;
}
static void hist_print(void) {
    static const char *tags[3] = {"guest", "ge", "gl"};
    for (int r = 0; r < 3; r++) {
        hist_select(r);
        hist_print_one(tags[r]);
    }
    hist_select(0);
}

static uint32_t to_text_off(uint64_t addr) {
    if (s_text_start && addr >= (uint64_t)s_text_start && addr < (uint64_t)s_text_end) {
        return (uint32_t)(addr - (uint64_t)s_text_start);
    }
    return PROF_OUTSIDE;
}

static void prof_flush(void) {
    if (!s_count || !s_file) return;
    fwrite(s_words, sizeof(s_words[0]), s_count, s_file);
    fflush(s_file);
    s_count = 0;
}

static void push_pair(uint32_t w0, uint32_t w1) {
    if (s_count + 2u > PROF_BUF_WORDS) prof_flush();
    if (s_count + 2u <= PROF_BUF_WORDS) {
        s_words[s_count++] = w0;
        s_words[s_count++] = w1;
    }
}

// While target is paused, do NOT touch locks, malloc, or stdio — only SVCs and the static buffer.
static void prof_sample(Handle h) {
    if (!h) return;
    Result rc = svcSetThreadActivity(h, ThreadActivity_Paused);
    if (R_FAILED(rc)) {
        if (!s_first_fail_op) {
            s_first_fail_op = "svcSetThreadActivity(Paused)";
            s_first_fail_rc = rc;
        }
        s_failed++;
        return;
    }
    ThreadContext ctx;
    rc = svcGetThreadContext3(&ctx, h);
    Result rc_resume = svcSetThreadActivity(h, ThreadActivity_Runnable);
    if (R_FAILED(rc)) {
        if (!s_first_fail_op) {
            s_first_fail_op = "svcGetThreadContext3";
            s_first_fail_rc = rc;
        }
        s_failed++;
        return;
    }
    (void)rc_resume;
    if (s_log_mode) {
        uint32_t prev, cur;
        memcpy(&prev, (const void *)(uintptr_t)(ctx.pc.x - 4), 4);
        memcpy(&cur, (const void *)(uintptr_t)ctx.pc.x, 4);
        if ((prev & 0xFFE0001Fu) == 0xD4000001u || (cur & 0xFFE0001Fu) == 0xD4000001u) return;  // in a kernel wait
        hist_add(to_text_off(ctx.pc.x));
    }
    else push_pair(to_text_off(ctx.pc.x), to_text_off(ctx.lr));
    s_samples++;
}

static void prof_main(void *arg) {
    (void)arg;
    const uint64_t freq = armGetSystemTickFreq();
    const uint64_t t0 = armGetSystemTick();
    uint64_t next_mark = t0;
    uint32_t secs = 0;
    int fail_warned = 0;

    while (!__atomic_load_n(&s_stop, __ATOMIC_ACQUIRE)) {
        svcSleepThread(PROF_PERIOD_NS);
        uint64_t now = armGetSystemTick();
        if (now >= next_mark) {
            if (s_log_mode) {
                if (++secs % 10 == 0) hist_print();
            } else {
                prof_flush();
                push_pair(PROF_MARK, secs++);
            }
            next_mark += freq;
        }
        if (s_log_mode) {  // every guest thread, the GE and GL threads; ones blocked in a kernel wait are skipped
            hist_select(0);
            for (int i = 0; i < 32; i++) {
                Handle hh = (Handle)tkdr_switch_diag_role_handle(NX_ROLE_GUEST, i);
                if (hh) prof_sample(hh);
            }
            hist_select(1);
            Handle hg = (Handle)tkdr_switch_diag_role_handle(NX_ROLE_GE, 0);
            if (hg) prof_sample(hg);
            hist_select(2);
            Handle hl = (Handle)tkdr_switch_diag_role_handle(NX_ROLE_GL, 0);
            if (hl) prof_sample(hl);
            hist_select(0);
        } else {
            Handle h = (Handle)tkdr_switch_diag_role_handle(s_role, 0);
            prof_sample(h);
        }

        if (!fail_warned && s_samples == 0 && s_failed >= 50) {
            fail_warned = 1;
            fprintf(stderr, "[PROF] warning: %s failed (%llu times, first rc=0x%X); sampling has no data\n",
                    s_first_fail_op ? s_first_fail_op : "SVC",
                    (unsigned long long)s_failed, (unsigned)s_first_fail_rc);
            fflush(stderr);
            break;
        }
    }
    prof_flush();
}

void tkdr_switch_prof_start(void) {
    if (s_running) return;
    // Release 1.0 (G30): off unless TKDR_PROF=1 in config.txt (it writes profile.bin to the SD
    // and costs CPU on the GL core). The old noprofile.txt switch is gone: off is the default.
    const char *env = getenv("TKDR_PROF");
    if (!env) env = "log";  // UndisputedNX: performance work in progress
    s_log_mode = env[0] == 'l';
    if (!env || (env[0] != '1' && !s_log_mode)) {
        fprintf(stderr, "[PROF] off (TKDR_PROF=1 in config.txt turns it on)\n");
        return;
    }

    const char *role = getenv("TKDR_PROF_ROLE");
    if (!role && s_log_mode) role = "guest";
    // G34: TKDR_PROF_ROLE=guest samples the game's thread (core 0) from core 1: where a guest hang spins
    s_role = (role && role[0] == 'g' && role[1] == 'e') ? NX_ROLE_GE
             : (role && role[0] == 'g' && role[1] == 'u') ? NX_ROLE_GUEST
                                                          : NX_ROLE_GL;
    s_core = s_role == NX_ROLE_GE ? 0 : 1;
    const char *core = getenv("TKDR_PROF_CORE");
    if (core && core[0] >= '0' && core[0] <= '2' && !core[1]) s_core = core[0] - '0';

    MemoryInfo mi;
    u32 pi = 0;
    if (R_SUCCEEDED(svcQueryMemory(&mi, &pi, (u64)(uintptr_t)&tkdr_switch_prof_start))) {
        s_text_start = (uintptr_t)mi.addr;
        s_text_end = (uintptr_t)(mi.addr + mi.size);
    }

    s_file = s_log_mode ? NULL : fopen(PROF_PATH, "wb");
    if (!s_file && !s_log_mode) {
        fprintf(stderr, "[PROF] error abriendo %s\n", PROF_PATH);
        return;
    }

    __atomic_store_n(&s_stop, 0, __ATOMIC_RELEASE);
    s_count = 0;
    s_samples = 0;
    s_failed = 0;
    s_first_fail_rc = 0;
    s_first_fail_op = NULL;

    Result rc = threadCreate(&s_thread, prof_main, NULL, NULL, PROF_STACK, PROF_PRIO, s_core);
    if (R_SUCCEEDED(rc)) rc = threadStart(&s_thread);
    if (R_FAILED(rc)) {
        fprintf(stderr, "[PROF] threadCreate/Start failed rc=0x%X\n", (unsigned)rc);
        if (s_file) fclose(s_file);
        s_file = NULL;
        return;
    }

    s_running = 1;
    fprintf(stderr,
            "[PROF] sampling %llu Hz on %s (h=0x%X core=%d prio=0x%X base=0x%llX t_hb=%.1fs) -> logs/profile.bin\n",
            (unsigned long long)(1000000000ULL / PROF_PERIOD_NS),
            s_role == NX_ROLE_GE ? "ge" : s_role == NX_ROLE_GUEST ? "guest" : "gl",
            (unsigned)tkdr_switch_diag_role_handle(s_role, 0),
            s_core, PROF_PRIO, (unsigned long long)s_text_start,
            tkdr_switch_diag_elapsed_s());
    fflush(stderr);
}

void tkdr_switch_prof_stop(void) {
    if (!s_running) return;
    __atomic_store_n(&s_stop, 1, __ATOMIC_RELEASE);
    threadWaitForExit(&s_thread);
    threadClose(&s_thread);
    if (s_file) {
        prof_flush();
        fclose(s_file);
        s_file = NULL;
    }
    s_running = 0;
    fprintf(stderr, "[PROF] end: %llu samples, %llu failed\n",
            (unsigned long long)s_samples, (unsigned long long)s_failed);
    fflush(stderr);
}

#endif
