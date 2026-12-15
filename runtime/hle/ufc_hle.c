// SPDX-License-Identifier: MIT
// PSP system calls that UFC Undisputed 2010 imports and the tkdr-nx runtime did not need.
// Behaviour follows the PSP's documented semantics (as observed in PPSSPP and the pspsdk headers);
// the code is written for this runtime.
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include "hle.h"
#include "../gpu/gpu.h"

void sceKernelCreateSema(Ctx *c);
void sceKernelDeleteSema(Ctx *c);
void sceKernelSignalSema(Ctx *c);
void sceKernelWaitSema(Ctx *c);
void sceKernelGetThreadId(Ctx *c);
void sceKernelWaitEventFlag(Ctx *c);

// Run another HLE function with the given arguments on this thread's context, keeping its other
// argument registers; returns its v0.
static uint32_t call_with(Ctx *c, HleFunc fn, uint32_t a0, uint32_t a1, uint32_t a2, uint32_t a3, uint32_t t0) {
    uint32_t save[5] = {c->r[4], c->r[5], c->r[6], c->r[7], c->r[8]};
    c->r[4] = a0; c->r[5] = a1; c->r[6] = a2; c->r[7] = a3; c->r[8] = t0;
    fn(c);
    memcpy(&c->r[4], save, sizeof save);
    return c->r[2];
}

static uint32_t self_id(Ctx *c) {
    uint32_t v0 = c->r[2];
    uint32_t id = call_with(c, sceKernelGetThreadId, 0, 0, 0, 0, 0);
    c->r[2] = v0;
    return id;
}

// ---------------------------------------------------------------- LwMutex
// Work area in guest memory (pspsdk SceLwMutexWorkarea): +0 count, +4 owner thread, +8 attr,
// +12 waiters, +16 uid, then padding. Each LwMutex is backed by a semaphore (1 token) in thread.c.
#define LW_COUNT 0
#define LW_OWNER 4
#define LW_ATTR 8
#define LW_WAIT 12
#define LW_UID 16
#define LW_RECURSIVE 0x200u
#define ERR_LWMUTEX_UNLOCKED 0x8002033Bu
#define ERR_LWMUTEX_LOCKED 0x8002033Cu   // try-lock failed
#define ERR_LWMUTEX_RECURSIVE 0x8002033Du
#define ERR_LWMUTEX_UNLOCK_UNDERFLOW 0x8002033Eu

void sceKernelCreateLwMutex(Ctx *c) {
    uint32_t wa = ARG(0), name = ARG(1), attr = ARG(2), init = ARG(3);
    uint32_t sema = call_with(c, sceKernelCreateSema, name, 0, init ? 0 : 1, 1, 0);
    mem_w32(wa + LW_COUNT, init);
    mem_w32(wa + LW_OWNER, init ? self_id(c) : 0);
    mem_w32(wa + LW_ATTR, attr);
    mem_w32(wa + LW_WAIT, 0);
    mem_w32(wa + LW_UID, sema);
    RET(0);
}

void sceKernelDeleteLwMutex(Ctx *c) {
    uint32_t wa = ARG(0);
    call_with(c, sceKernelDeleteSema, mem_r32(wa + LW_UID), 0, 0, 0, 0);
    mem_w32(wa + LW_UID, 0);
    RET(0);
}

static void lock_lw(Ctx *c, int try_only) {
    uint32_t wa = ARG(0), n = ARG(1) ? ARG(1) : 1, timeout = ARG(2);
    uint32_t me = self_id(c);
    if (mem_r32(wa + LW_COUNT) && mem_r32(wa + LW_OWNER) == me) {
        if (!(mem_r32(wa + LW_ATTR) & LW_RECURSIVE)) { RET(ERR_LWMUTEX_RECURSIVE); return; }
        mem_w32(wa + LW_COUNT, mem_r32(wa + LW_COUNT) + n);
        RET(0);
        return;
    }
    if (mem_r32(wa + LW_COUNT) && try_only) { RET(ERR_LWMUTEX_LOCKED); return; }
    mem_w32(wa + LW_WAIT, mem_r32(wa + LW_WAIT) + 1);
    uint32_t r = call_with(c, sceKernelWaitSema, mem_r32(wa + LW_UID), 1, timeout, 0, 0);
    mem_w32(wa + LW_WAIT, mem_r32(wa + LW_WAIT) - 1);
    if (r) { RET(r); return; }
    mem_w32(wa + LW_COUNT, n);
    mem_w32(wa + LW_OWNER, me);
    RET(0);
}
void sceKernelLockLwMutex(Ctx *c) { lock_lw(c, 0); }
void sceKernelLockLwMutexCB(Ctx *c) { lock_lw(c, 0); }
void sceKernelTryLockLwMutex_600(Ctx *c) { lock_lw(c, 1); }

void sceKernelUnlockLwMutex(Ctx *c) {
    uint32_t wa = ARG(0), n = ARG(1) ? ARG(1) : 1;
    uint32_t count = mem_r32(wa + LW_COUNT);
    if (!count) { RET(ERR_LWMUTEX_UNLOCKED); return; }
    if (count < n) { RET(ERR_LWMUTEX_UNLOCK_UNDERFLOW); return; }
    mem_w32(wa + LW_COUNT, count - n);
    if (count - n == 0) {
        mem_w32(wa + LW_OWNER, 0);
        call_with(c, sceKernelSignalSema, mem_r32(wa + LW_UID), 1, 0, 0, 0);
    }
    RET(0);
}

// ---------------------------------------------------------------- kernel odds and ends
static int g_dispatch_suspended;
void sceKernelSuspendDispatchThread(Ctx *c) { RET(g_dispatch_suspended ? 0 : 1); g_dispatch_suspended = 1; }
void sceKernelResumeDispatchThread(Ctx *c) { g_dispatch_suspended = 0; RET(0); }
void sceKernelIsCpuIntrEnable(Ctx *c) { RET(1); }
void sceKernelMemset(Ctx *c) {
    uint32_t dst = ARG(0), v = ARG(1) & 0xFF, n = ARG(2);
    for (uint32_t k = 0; k < n; k++) mem_w8(dst + k, (uint8_t)v);
    RET(dst);
}
int hle_run_callbacks(Ctx *c);
void sceKernelCheckCallback(Ctx *c) { RET((uint32_t)hle_run_callbacks(c)); }
void sceKernelGetThreadExitStatus(Ctx *c) { RET(0); }
void sceKernelGetThreadStackFreeSize(Ctx *c) { RET(0x4000); }
void sceKernelRotateThreadReadyQueue(Ctx *c) { RET(0); }
// Sub-interrupt handlers. Only the vblank interrupt (30) fires here: the game signals its frame
// semaphore from it. The scheduler runs pending handlers on the current guest thread, below its stack.
#define INTR_VBLANK 30
#define MAX_SUB 16
static struct { uint32_t fn, arg; int enabled; } g_sub[MAX_SUB];
static volatile int g_vblank_pending;
void hle_intr_enter(void);
void hle_intr_leave(void);
void call_indirect(Ctx *c, uint32_t addr);

void sceKernelRegisterSubIntrHandler(Ctx *c) {
    if (ARG(0) != INTR_VBLANK || ARG(1) >= MAX_SUB) { RET(0); return; }
    g_sub[ARG(1)].fn = ARG(2);
    g_sub[ARG(1)].arg = ARG(3);
    RET(0);
}
void sceKernelReleaseSubIntrHandler(Ctx *c) {
    if (ARG(0) == INTR_VBLANK && ARG(1) < MAX_SUB) g_sub[ARG(1)].fn = 0, g_sub[ARG(1)].enabled = 0;
    RET(0);
}
void sceKernelEnableSubIntr(Ctx *c) {
    if (ARG(0) == INTR_VBLANK && ARG(1) < MAX_SUB) g_sub[ARG(1)].enabled = 1;
    RET(0);
}
void sceKernelDisableSubIntr(Ctx *c) {
    if (ARG(0) == INTR_VBLANK && ARG(1) < MAX_SUB) g_sub[ARG(1)].enabled = 0;
    RET(0);
}

void hle_subintr_vblank(void) { g_vblank_pending = 1; }  // scheduler, big lock held

void hle_run_subintr(Ctx *c) {  // scheduler, big lock held, on a guest thread
    if (!g_vblank_pending) return;
    g_vblank_pending = 0;
    for (int k = 0; k < MAX_SUB; k++) {
        if (!g_sub[k].fn || !g_sub[k].enabled) continue;
        Ctx tmp = *c;
        tmp.r[4] = k;
        tmp.r[5] = g_sub[k].arg;
        tmp.r[29] = (c->r[29] - 0x800) & ~15u;
        tmp.r[31] = 0;
        hle_intr_enter();
        call_indirect(&tmp, g_sub[k].fn);
        hle_intr_leave();
    }
}
void sceKernelStopUnloadSelfModuleWithStatus(Ctx *c) { RET(0); }
void sceKernelSetCompiledSdkVersion600_602(Ctx *c) { RET(0); }
void sceKernelIcacheInvalidateAll(Ctx *c) { RET(0); }
void sceKernelDcacheWritebackInvalidateAll(Ctx *c) { RET(0); }
void sceKernelVolatileMemLock(Ctx *c) {
    // the 4 MB "volatile" area of PSP-2000+: 0x08400000
    if (ARG(1)) mem_w32(ARG(1), 0x08400000u);
    if (ARG(2)) mem_w32(ARG(2), 0x00400000u);
    RET(0);
}

// ---------------------------------------------------------------- I/O, UMD, power, display
void sceIoIoctl(Ctx *c) { RET(0); }
void sceIoChangeAsyncPriority(Ctx *c) { RET(0); }
void sceUmdGetDriveStat(Ctx *c) { RET(0x32); }  // present | ready | inserted
void scePowerGetPllClockFrequencyInt(Ctx *c) { RET(333); }
void scePowerUnregisterCallback(Ctx *c) { RET(0); }
void scePowerSetClockFrequency350(Ctx *c) { RET(0); }
void sceDisplayGetFrameBuf(Ctx *c) {
    if (ARG(0)) mem_w32(ARG(0), g_display.fb_addr);
    if (ARG(1)) mem_w32(ARG(1), g_display.stride);
    if (ARG(2)) mem_w32(ARG(2), g_display.format);
    RET(0);
}
static uint32_t system_language(void);
void sceImposeSetLanguageMode(Ctx *c) { RET(0); }
void sceImposeGetLanguageMode(Ctx *c) {
    if (ARG(0)) mem_w32(ARG(0), system_language());
    if (ARG(1)) mem_w32(ARG(1), 1);
    RET(0);
}

// ---------------------------------------------------------------- GE: list control
void sceGeUnsetCallback(Ctx *c) { RET(0); }
void sceGeContinue(Ctx *c) { RET(0); }
void sceGeBreak(Ctx *c) { RET(0); }

// ---------------------------------------------------------------- utility
// Game data install (the disc's INSDIR/INSTALL0.PPK cache on the memory stick): the install folder is
// made at once and reported as done (result 0, progress 100). Its INSTALL0.PPK is not copied: io.c serves
// a missing file of an install folder from the disc's INSDIR, which on the Switch is as fast.
static int g_install_status;  // 0 none, 1 init, 2 visible, 3 quit, 4 finished
void sceUtilityGamedataInstallInitStart(Ctx *c) {
    uint32_t p = ARG(0);
    char game[14] = {0}, data[21] = {0}, dir[96];
    memcpy(game, host(p + 0x34), 13);
    memcpy(data, host(p + 0x44), 20);
    mkdir("ms0/PSP", 0755);
    mkdir("ms0/PSP/SAVEDATA", 0755);
    snprintf(dir, sizeof dir, "ms0/PSP/SAVEDATA/%s%s", game, data);
    mkdir(dir, 0755);
    mem_w32(p + 0x1C, 0);    // result
    mem_w32(p + 0x560, 100);  // progress
    mem_w32(p + 0x564, 0);    // remaining size
    mem_w32(p + 0x568, 0);
    fprintf(stderr, "gamedata install: %s -> %s\n", game, dir);
    g_install_status = 1;
    RET(0);
}
void sceUtilityGamedataInstallUpdate(Ctx *c) { if (g_install_status == 2) g_install_status = 3; RET(0); }
void sceUtilityGamedataInstallShutdownStart(Ctx *c) { g_install_status = 4; RET(0); }
void sceUtilityGamedataInstallGetStatus(Ctx *c) {
    int s = g_install_status;
    if (s == 1) g_install_status = 2;
    else if (s == 4) g_install_status = 0;
    RET(s);
}
void sceUtilityLoadModule(Ctx *c) { RET(0); }
void sceUtilityUnloadModule(Ctx *c) { RET(0); }
// System language for the game's menus, from config.txt: language=es|en|fr|de|it (default es).
// PSP codes: 0 ja, 1 en, 2 fr, 3 es, 4 de, 5 it. The European disc ships these five.
static uint32_t system_language(void) {
    static const struct { const char *k; uint32_t v; } map[] = {
        {"es", 3}, {"en", 1}, {"fr", 2}, {"de", 4}, {"it", 5}, {"ja", 0}};
    const char *l = getenv("language");
    if (!l) l = getenv("LANGUAGE");
    if (l)
        for (unsigned k = 0; k < sizeof map / sizeof *map; k++)
            if (!strncasecmp(l, map[k].k, 2)) return map[k].v;
    return 3;
}

void sceUtilityGetSystemParamInt(Ctx *c) {
    uint32_t v = 0;
    switch (ARG(0)) {
    case 8: v = system_language(); break;
    case 9: v = 1; break;   // confirm button: X (Europe/America)
    }
    if (ARG(1)) mem_w32(ARG(1), v);
    RET(0);
}

// ---------------------------------------------------------------- audio
void __sceSasGetOutputmode(Ctx *c) { RET(0); }
void sceAtracGetInternalErrorInfo(Ctx *c) { if (ARG(1)) mem_w32(ARG(1), 0); RET(0); }

// ---------------------------------------------------------------- network (ad hoc): unavailable
void sceNetInit(Ctx *c) { RET(0); }
void sceNetTerm(Ctx *c) { RET(0); }
void sceNetGetLocalEtherAddr(Ctx *c) {
    static const uint8_t mac[6] = {0x02, 0x55, 0x4E, 0x44, 0x4E, 0x58};
    for (int k = 0; k < 6; k++) mem_w8(ARG(0) + k, mac[k]);
    RET(0);
}
// [NET] log of the networking calls (the first 400), to see what an ad-hoc screen waits for.
static void net_log(const char *name, Ctx *c, uint32_t r) {
    static int n;
    if (n++ < 400)
        fprintf(stderr, "[NET] %s(%08X, %08X, %08X) -> %08X ra=%08X\n", name, c->r[4], c->r[5], c->r[6], r, c->r[31]);
}
#define NET_UNAVAILABLE(name) void name(Ctx *c) { net_log(#name, c, 0x80410D07u); RET(0x80410D07u); }
#define NET_OK(name) void name(Ctx *c) { net_log(#name, c, 0); RET(0); }
NET_OK(sceNetAdhocInit) NET_OK(sceNetAdhocTerm) NET_OK(sceNetAdhocctlInit)
void hle_trace_unique(int seconds);
void sceNetAdhocMatchingInit(Ctx *c) { net_log("sceNetAdhocMatchingInit", c, 0); hle_trace_unique(90); RET(0); }
NET_OK(sceNetAdhocMatchingTerm)
NET_OK(sceNetAdhocMatchingStop) NET_OK(sceNetAdhocMatchingDelete)
NET_OK(sceNetAdhocMatchingSetHelloOpt)
// The adhocctl handler: (event, error, arg). Disconnect and Term report EVENT_DISCONNECT (2) at once, as the
// PSP does from its adhocctl thread; a game may wait for it before leaving its ad-hoc screens.
void hle_call_guest(Ctx *c, uint32_t fn, uint32_t a0, uint32_t a1, uint32_t a2);
// Several handlers can be registered at once (the game adds one when ad hoc starts and another for its
// search screen), each with its own id; every event goes to all of them. With a single slot the second
// handler replaced the first, which then never heard the disconnect and left the return to the menu stuck.
#define ACTL_MAX 4
static uint32_t g_actl_fn[ACTL_MAX], g_actl_arg[ACTL_MAX];
static void actl_event(Ctx *c, uint32_t ev, uint32_t err) {
    for (int k = 0; k < ACTL_MAX; k++) {
        uint32_t fn = g_actl_fn[k];
        if (!fn) continue;
        fprintf(stderr, "[NET] handler %d %08X event %u error %08X\n", k + 1, fn, ev, err);
        uint32_t save[32];
        memcpy(save, c->r, sizeof save);
        hle_call_guest(c, fn, ev, err, g_actl_arg[k]);
        memcpy(c->r, save, sizeof save);
    }
}
void sceNetAdhocctlAddHandler(Ctx *c) {
    int id = 0;
    for (int k = 0; k < ACTL_MAX && !id; k++)
        if (!g_actl_fn[k]) {
            g_actl_fn[k] = ARG(0);
            g_actl_arg[k] = ARG(1);
            id = k + 1;
        }
    uint32_t r = id ? (uint32_t)id : 0x80410B07u;  // too many handlers
    net_log("sceNetAdhocctlAddHandler", c, r);
    RET(r);
}
void sceNetAdhocctlDelHandler(Ctx *c) {
    uint32_t id = ARG(0);
    if (id >= 1 && id <= ACTL_MAX) g_actl_fn[id - 1] = 0;
    net_log("sceNetAdhocctlDelHandler", c, 0);
    RET(0);
}
// Adhocctl behaves like a PSP with WLAN on and nobody in range: Connect/Create/Join succeed, the
// "connected" event reaches the game's handler on the next HLE call after Connect returns (as from the
// PSP's adhocctl thread), and Disconnect ends it. Failing
// Connect sent the game down an error path that left the return to the main menu stuck in its transition.
static int g_actl_state, g_actl_pending;
static uint8_t g_actl_group[8];
static void actl_connect(Ctx *c, const char *name) {
    memset(g_actl_group, 0, sizeof g_actl_group);
    if (ARG(0)) for (int k = 0; k < 8; k++) g_actl_group[k] = mem_r8(ARG(0) + k);
    g_actl_state = 1;
    net_log(name, c, 0);
    RET(0);
    g_actl_pending = 1;
}
void sceNetAdhocctlConnect(Ctx *c) { actl_connect(c, "sceNetAdhocctlConnect"); }
void sceNetAdhocctlCreate(Ctx *c) { actl_connect(c, "sceNetAdhocctlCreate"); }
void sceNetAdhocctlJoin(Ctx *c) { actl_connect(c, "sceNetAdhocctlJoin"); }
void sceNetAdhocctlDisconnect(Ctx *c) {
    net_log("sceNetAdhocctlDisconnect", c, 0);
    g_actl_pending = 0;
    if (g_actl_state) {
        g_actl_state = 0;
        actl_event(c, 2, 0);
    }
    RET(0);
}
void sceNetAdhocctlTerm(Ctx *c) {
    net_log("sceNetAdhocctlTerm", c, 0);
    g_actl_state = g_actl_pending = 0;
    RET(0);
}
// Called by hle_call before every import (runtime/hle/dispatch.c).
void net_pending_events(Ctx *c) {
    static int busy;
    if (!g_actl_pending || busy || !g_actl_state) return;
    g_actl_pending = 0;
    busy = 1;
    actl_event(c, 1, 0);  // connected
    busy = 0;
}
void sceNetAdhocctlGetState(Ctx *c) {
    net_pending_events(c);
    if (ARG(0)) mem_w32(ARG(0), (uint32_t)g_actl_state);
    net_log("sceNetAdhocctlGetState", c, 0);
    RET(0);
}
void sceNetAdhocctlGetParameter(Ctx *c) {  // channel, group name, BSSID, nickname
    uint32_t p = ARG(0);
    if (p) {
        mem_w32(p, 1);
        for (int k = 0; k < 8; k++) mem_w8(p + 4 + k, g_actl_group[k]);
        static const uint8_t mac[6] = {0x02, 0x00, 0x00, 0x00, 0x00, 0x01};
        for (int k = 0; k < 6; k++) mem_w8(p + 12 + k, mac[k]);
        const char *nick = "Switch";
        for (int k = 0; k < 128; k++) mem_w8(p + 18 + k, k < 6 ? (uint8_t)nick[k] : 0);
    }
    net_log("sceNetAdhocctlGetParameter", c, 0);
    RET(0);
}
NET_UNAVAILABLE(sceNetAdhocPdpCreate) NET_UNAVAILABLE(sceNetAdhocPdpDelete)
NET_UNAVAILABLE(sceNetAdhocPdpSend) NET_UNAVAILABLE(sceNetAdhocPdpRecv) NET_UNAVAILABLE(sceNetAdhocPtpOpen)
NET_UNAVAILABLE(sceNetAdhocPtpConnect) NET_UNAVAILABLE(sceNetAdhocPtpListen) NET_UNAVAILABLE(sceNetAdhocPtpAccept)
NET_UNAVAILABLE(sceNetAdhocPtpSend) NET_UNAVAILABLE(sceNetAdhocPtpRecv) NET_UNAVAILABLE(sceNetAdhocPtpFlush)
NET_UNAVAILABLE(sceNetAdhocPtpClose) NET_UNAVAILABLE(sceNetAdhocPollSocket) NET_UNAVAILABLE(sceNetAdhocGetPdpStat)
// Matching works locally, as on a PSP with nobody around: the context is made and started, no peer ever
// shows up, and the player cancels the search (failing Create left the Ad-hoc screen stuck in its transition).
void sceNetAdhocMatchingCreate(Ctx *c) { net_log("sceNetAdhocMatchingCreate", c, 1); RET(1); }
NET_OK(sceNetAdhocMatchingStart)
NET_UNAVAILABLE(sceNetAdhocMatchingSelectTarget)
void sceNetAdhocMatchingGetPoolMaxAlloc(Ctx *c) { if (ARG(0)) mem_w32(ARG(0), 0); RET(0); }
// (mac*, char*): "xx:xx:xx:xx:xx:xx"
void sceNetEtherNtostr(Ctx *c) {
    char b[18];
    const uint8_t *m = host(ARG(0));
    snprintf(b, sizeof b, "%02x:%02x:%02x:%02x:%02x:%02x", m[0], m[1], m[2], m[3], m[4], m[5]);
    memcpy(host(ARG(1)), b, 18);
    RET(0);
}
// (char*, mac*)
void sceNetEtherStrton(Ctx *c) {
    const char *s = (const char *)host(ARG(0));
    for (int k = 0; k < 6; k++) {
        mem_w8(ARG(1) + (uint32_t)k, (uint8_t)strtoul(s, (char **)&s, 16));
        if (*s == ':') s++;
    }
    RET(0);
}
