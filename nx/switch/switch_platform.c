// Nintendo Switch platform setup for tkdr-nx (F1.1):
// - Resets FPCR to round-to-nearest / IEEE NaN mode to match PSP rounding.
// - Mounts SD, ensures sdmc:/switch/undisputednx/{logs,ms0,textures/ULUS10139}, chdir there.
// - Redirects stdout/stderr to logs/undisputednx.log (line-buffered) with a NUEVA SESION header.
// - Reads optional config.txt (key=value -> setenv) and verifies image.bin / game.iso.
// - Registers atexit cleanup to flush SD logs and terminate cleanly via svcExitProcess().

#ifdef __SWITCH__

#include "switch_platform.h"
#include "switch_crash.h"
#include "switch_diag.h"
#include "switch_prof.h"

#include <switch.h>
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <netinet/in.h>
#include <unistd.h>

#ifndef TKDR_GIT_HASH
#define TKDR_GIT_HASH "no-hash"  // nx/tools/build_switch.ps1 passes the short commit hash
#endif
#define TKDR_BUILD_ID TKDR_GIT_HASH " (" __DATE__ " " __TIME__ ")"

#define TKDR_SD_ROOT "sdmc:/switch/undisputednx"
#define TKDR_LOG_PATH "sdmc:/switch/undisputednx/logs/undisputednx.log"

static void ensure_dir(const char *path) {
    struct stat st;
    if (stat(path, &st) != 0) mkdir(path, 0777);
}

// UndisputedNX: optional CPU clock (config.txt cpu_mhz, off by default: the game must run at stock clocks).
// The previous rate is restored on exit.
static ClkrstSession s_cpu_clk;
static u32 s_cpu_prev_hz;
static int s_cpu_clk_set;

static void cpu_clock_apply(void) {
    const char *e = getenv("cpu_mhz");
    long mhz = e ? strtol(e, NULL, 10) : 0;
    if (mhz <= 0) return;
    if (R_FAILED(clkrstInitialize())) return;
    if (R_FAILED(clkrstOpenSession(&s_cpu_clk, PcvModuleId_CpuBus, 3))) return;
    clkrstGetClockRate(&s_cpu_clk, &s_cpu_prev_hz);
    Result rc = clkrstSetClockRate(&s_cpu_clk, (u32)mhz * 1000000u);
    u32 now = 0;
    clkrstGetClockRate(&s_cpu_clk, &now);
    s_cpu_clk_set = R_SUCCEEDED(rc);
    fprintf(stderr, "[nx] CPU %u MHz -> %ld MHz requested, now %u MHz (rc=0x%X)\n", s_cpu_prev_hz / 1000000u, mhz,
            now / 1000000u, (unsigned)rc);
}

static void cpu_clock_restore(void) {
    if (s_cpu_clk_set && s_cpu_prev_hz) clkrstSetClockRate(&s_cpu_clk, s_cpu_prev_hz);
    s_cpu_clk_set = 0;
}

static void tkdr_switch_atexit(void) {
    cpu_clock_restore();
    tkdr_switch_prof_stop();
    fflush(stdout);
    fflush(stderr);
    fsdevCommitDevice("sdmc");
    svcExitProcess();
}

void tkdr_switch_exit(int code) {
    (void)code;
    tkdr_switch_atexit();
    for (;;) svcSleepThread(1000000000ULL);
}

static void load_config_txt(const char *path) {
    FILE *f = fopen(path, "r");
    if (!f) {
        fprintf(stderr, "[nx] config.txt not found (using defaults)\n");
        return;
    }
    fprintf(stderr, "[nx] leyendo %s\n", path);
    char line[512];
    while (fgets(line, sizeof line, f)) {
        char *s = line;
        while (*s && isspace((unsigned char)*s)) s++;
        if (!*s || *s == '#' || *s == ';') continue;
        char *eq = strchr(s, '=');
        if (!eq) continue;
        *eq = '\0';
        char *k = s;
        char *kend = eq;
        while (kend > k && isspace((unsigned char)kend[-1])) *--kend = '\0';
        char *v = eq + 1;
        while (*v && isspace((unsigned char)*v)) v++;
        char *vend = v + strlen(v);
        while (vend > v && isspace((unsigned char)vend[-1])) *--vend = '\0';
        if (*k) {
            setenv(k, v, 0);
            fprintf(stderr, "[nx] config: %s=%s\n", k, v);  // so each session's log says how it ran
        }
    }
    fclose(f);
}

static int s_scale_docked = -1, s_scale_handheld = -1;
// options menu: new per-mode scales, applied by the frontend within half a second
void tkdr_switch_set_mode_scales(int handheld, int docked) {
    s_scale_handheld = handheld;
    s_scale_docked = docked;
}
void tkdr_switch_get_mode_scales(int *handheld, int *docked) {
    tkdr_switch_mode_scale();
    *handheld = s_scale_handheld;
    *docked = s_scale_docked;
}

int tkdr_switch_mode_scale(void) {
    int docked = s_scale_docked, handheld = s_scale_handheld;
    if (docked < 0) {
        // config.txt: render_scale_docked / render_scale_handheld (the upper-case names also work)
        const char *d = getenv("RENDER_SCALE_DOCKED"), *h = getenv("RENDER_SCALE_HANDHELD");
        if (!d) d = getenv("render_scale_docked");
        if (!h) h = getenv("render_scale_handheld");
        // F3.4: defaults measured on console (25f6cbc..ce84c67): 3x docked and 2x handheld keep 60/60 with early Z;
        // an explicit RENDER_SCALE (config.txt) turns the per-mode scale off
        int fixed = getenv("RENDER_SCALE") != NULL;
        docked = d ? atoi(d) : (fixed ? 0 : 3);
        handheld = h ? atoi(h) : (fixed ? 0 : 2);
        s_scale_docked = docked;
        s_scale_handheld = handheld;
    }
    if (!docked && !handheld) return 0;
    int is_docked = appletGetOperationMode() == AppletOperationMode_Console;
    return is_docked ? docked : handheld;
}

// claude-s2 E22c: per-T5-stage cap on the render scale. Console E22b (dock 4x): Waterfall (02) is GPU-bound looking at
// the falls (GPU 93-99 %, swaps 29-38/s); the other T5 stages hold 60 at 4x. The cap only lowers the mode scale.
// "NN:S,NN:S" (stage id : max scale); empty or "0" = no caps. G29: no default caps (the docked default is now 3x;
// whoever overclocks and sets RENDER_SCALE_DOCKED=4 gets 4x everywhere, or sets RENDER_SCALE_DOCKED_T5 by hand).
static void parse_caps(const char *s, signed char caps[32]) {
    for (int i = 0; i < 32; i++) caps[i] = 0;
    while (s && *s) {
        char *end;
        long id = strtol(s, &end, 10);
        if (end == s || *end != ':') break;
        long sc = strtol(end + 1, &end, 10);
        if (id >= 0 && id < 32 && sc >= 1 && sc <= 4) caps[id] = (signed char)sc;
        s = (*end == ',') ? end + 1 : NULL;
    }
}

int tkdr_switch_stage_scale(int t5_stage) {
    static int init;
    static signed char caps_d[32], caps_h[32];
    if (!init) {
        init = 1;
        const char *d = getenv("RENDER_SCALE_DOCKED_T5"), *h = getenv("RENDER_SCALE_HANDHELD_T5");
        parse_caps(d ? d : "", caps_d);
        parse_caps(h ? h : "", caps_h);
        fprintf(stderr, "[nx] T5 per-stage scale cap: dock=\"%s\" handheld=\"%s\"\n",
                d ? d : "", h ? h : "");
    }
    int s = tkdr_switch_mode_scale();
    if (!s || t5_stage < 0 || t5_stage >= 32) return s;
    int is_docked = appletGetOperationMode() == AppletOperationMode_Console;
    int cap = is_docked ? caps_d[t5_stage] : caps_h[t5_stage];
    return (cap && cap < s) ? cap : s;
}

static void fatal_console_msg(const char *msg) {
    fprintf(stderr, "[nx] FATAL: %s\n", msg);
    fflush(stderr);
    fsdevCommitDevice("sdmc");

    consoleInit(NULL);
    printf("\nUndisputed10NX - Startup error\n\n%s\n\n", msg);
    printf("Place the files in: %s/\n", TKDR_SD_ROOT);
    printf("Log: %s\n\n", TKDR_LOG_PATH);
    printf("Press + (or wait 8s) to exit...\n");
    consoleUpdate(NULL);

    PadState pad;
    padConfigureInput(1, HidNpadStyleSet_NpadStandard);
    padInitializeDefault(&pad);
    u64 start = armGetSystemTick();
    u64 freq = armGetSystemTickFreq();
    while (appletMainLoop()) {
        padUpdate(&pad);
        if (padGetButtonsDown(&pad) & HidNpadButton_Plus) break;
        if ((armGetSystemTick() - start) >= freq * 8ull) break;
        consoleUpdate(NULL);
        svcSleepThread(16000000ULL);
    }
    consoleExit(NULL);
    tkdr_switch_exit(1);
}

void tkdr_switch_init(const char **out_image, const char **out_iso) {
    // Match desktop x86_64 rounding/NaN behavior for PSP FPU/VFPU emulation.
    __asm__ __volatile__("msr fpcr, xzr");

    // D1: is sdmc already mounted (by libnx at startup) before our own call?
    int sdmc_pre = fsdevGetDeviceFileSystem("sdmc") != NULL;
    Result rc = fsdevMountSdmc();
    ensure_dir("sdmc:/switch");
    ensure_dir(TKDR_SD_ROOT);
    ensure_dir(TKDR_SD_ROOT "/logs");
    ensure_dir(TKDR_SD_ROOT "/ms0");
    ensure_dir(TKDR_SD_ROOT "/textures");
    ensure_dir(TKDR_SD_ROOT "/textures/ULUS10139");

    int chdir_rc = chdir(TKDR_SD_ROOT);

    // Launched from the PC with nxlink (hbmenu netloader, tools/devkitnx): the log goes to the PC instead
    // of the SD card, so each test needs no copying.
    int nxlink = __nxlink_host.s_addr != 0 && R_SUCCEEDED(socketInitializeDefault()) && nxlinkStdio() >= 0;
    FILE *logf = nxlink ? NULL : freopen(TKDR_LOG_PATH, "a", stderr);
    if (nxlink) {
        setvbuf(stderr, NULL, _IOLBF, 0);
        setvbuf(stdout, NULL, _IOLBF, 0);
    }
    if (logf) {
        setvbuf(stderr, NULL, _IOLBF, 0);
        if (dup2(fileno(stderr), fileno(stdout)) >= 0) {
            setvbuf(stdout, NULL, _IOLBF, 0);
        }
    }

    fprintf(stderr, "\n=======================================================\n");
    fprintf(stderr, "NEW SESSION Undisputed10NX (build %s)\n", TKDR_BUILD_ID);
    fprintf(stderr, "=======================================================\n");
    if (nxlink) fprintf(stderr, "[AT] mark boot frame=0\n");
    {
        const char *what;
        if (R_SUCCEEDED(rc)) what = "mounted now";
        else if (sdmc_pre && rc == MAKERESULT(Module_Libnx, LibnxError_OutOfMemory))
            what = "already mounted (libnx returns OutOfMemory when mounting again): harmless";
        else if (sdmc_pre) what = "failed, but it was already mounted before";
        else what = "FAILED and no sdmc is mounted";
        fprintf(stderr, "[nx] fsdevMountSdmc rc=0x%X (module=%u desc=%u) premounted=%d: %s | chdir=%d cwd=%s\n",
                (unsigned)rc, (unsigned)R_MODULE(rc), (unsigned)R_DESCRIPTION(rc), sdmc_pre, what, chdir_rc,
                TKDR_SD_ROOT);
    }

    u64 mem_total = 0, mem_used = 0;
    svcGetInfo(&mem_total, InfoType_TotalMemorySize, CUR_PROCESS_HANDLE, 0);
    svcGetInfo(&mem_used, InfoType_UsedMemorySize, CUR_PROCESS_HANDLE, 0);
    fprintf(stderr, "[nx] appletType=%d heap total=%.1f MiB used=%.1f MiB\n",
            (int)appletGetAppletType(),
            (double)mem_total / (1024.0 * 1024.0),
            (double)mem_used / (1024.0 * 1024.0));

    atexit(tkdr_switch_atexit);
    tkdr_switch_crash_init(TKDR_BUILD_ID);
    tkdr_switch_crash_stage("init");
    tkdr_switch_diag_init();

    load_config_txt(TKDR_SD_ROOT "/config.txt");
    cpu_clock_apply();

    static const char *const k_image = TKDR_SD_ROOT "/image.bin";
    static const char *const k_iso = TKDR_SD_ROOT "/game.iso";
    if (access(k_image, R_OK) != 0) {
        fatal_console_msg("Missing image.bin at sdmc:/switch/undisputednx/image.bin");
    }
    if (access(k_iso, R_OK) != 0) {
        fatal_console_msg("Missing game.iso at sdmc:/switch/undisputednx/game.iso");
    }

    fflush(stderr);
    fsdevCommitDevice("sdmc");

    *out_image = k_image;
    *out_iso = k_iso;
}

int tkdr_switch_pump(void) {
    return appletMainLoop() ? 1 : 0;
}

#endif
