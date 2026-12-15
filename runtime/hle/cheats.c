// CWCheat engine for the options menu (ZR). The codes are the European disc's (ULES01410); they are written
// into guest memory every frame while switched on, like PPSSPP's cheat engine does.
// Code types handled: 0 (8-bit write), 1 (16-bit write), 2 (32-bit write); addresses are relative to 0x08800000.
#include <stdlib.h>
#include <string.h>

#include "hle.h"
#include "cheats.h"

typedef struct {
    const char *id;    // stable key, stored in config.txt (cheats=a,b,c)
    const char *code;  // CWCheat pairs "0xAAAAAAAA 0xVVVVVVVV ..."
    int conflict;      // index of a cheat that writes the same address (-1: none)
    uint32_t max_cur;  // write only while every target holds at most this and one of them is not 0
} CheatDef;

// The codes write fixed addresses in the heap. Outside the screens they are meant for, those addresses hold
// other data (display lists, textures): writing there every frame hung the game after a fight. So a cheat only
// writes while its targets look like what it changes (a counter in range, not all zero).

// ufc-undisputed-2010-europe.cht
static const CheatDef k_cheats[] = {
    {"conditioning", "0x00AED8B8 0x00000000 0x00AED8B9 0x00000064", -1, 100},
    {"caf_points", "0x113B55A4 0x000003E7", -1, 999},
    {"career_points", "0x213B2254 0x000003E7", 4, 999},
    {"max_reputation", "0x00AEC998 0x0000270F", -1, 0xFF},
    {"max_skill_points", "0x213B2254 0x00000063 0x20B09CA8 0x00000063", 2, 999},
    {"max_attributes", "0x00AEC964 0x00000063 0x00AEC965 0x00000063 0x00AEC966 0x00000063", -1, 100},
    {"skills_99",
     "0x00AEC968 0x63 0x00AEC969 0x63 0x00AEC96A 0x63 0x00AEC96B 0x63 0x00AEC96C 0x63 0x00AEC96D 0x63 "
     "0x00AEC96E 0x63 0x00AEC96F 0x63 0x00AEC970 0x63 0x00AEC971 0x63 0x00AEC972 0x63 0x00AEC973 0x63 "
     "0x00AEC974 0x63 0x00AEC975 0x63 0x00AEC976 0x63 0x00AEC977 0x63",
     -1, 100},
    {"max_credits", "0x20AEC9C0 0x0001869F", -1, 99999},
    {"max_money", "0x20893270 0x0001869F", -1, 99999},
};
#define N_CHEATS ((int)(sizeof k_cheats / sizeof *k_cheats))

typedef struct {
    uint32_t addr, val;
    uint8_t width;
} Op;
static Op s_ops[N_CHEATS][24];
static int s_nops[N_CHEATS];
static int s_on[N_CHEATS];
static int s_parsed;

static void parse_all(void) {
    if (s_parsed) return;
    s_parsed = 1;
    for (int i = 0; i < N_CHEATS; i++) {
        const char *p = k_cheats[i].code;
        char *end;
        while (*p && s_nops[i] < 24) {
            uint32_t a = (uint32_t)strtoul(p, &end, 16);
            if (end == p) break;
            p = end;
            uint32_t v = (uint32_t)strtoul(p, &end, 16);
            if (end == p) break;
            p = end;
            unsigned type = a >> 28;
            if (type > 2) continue;  // only plain writes are used by these codes
            Op *o = &s_ops[i][s_nops[i]++];
            o->addr = 0x08800000u + (a & 0x0FFFFFFFu);
            o->val = v;
            o->width = type == 0 ? 1 : type == 1 ? 2 : 4;
        }
    }
}

int cheats_count(void) { return N_CHEATS; }
const char *cheats_id(int i) { return i >= 0 && i < N_CHEATS ? k_cheats[i].id : ""; }
int cheats_enabled(int i) { return i >= 0 && i < N_CHEATS && s_on[i]; }
int cheats_conflict(int i) { return i >= 0 && i < N_CHEATS ? k_cheats[i].conflict : -1; }

void cheats_set(int i, int on) {
    if (i < 0 || i >= N_CHEATS) return;
    parse_all();
    s_on[i] = on != 0;
    if (on && k_cheats[i].conflict >= 0) s_on[k_cheats[i].conflict] = 0;
    fprintf(stderr, "[CHEAT] %s %s\n", k_cheats[i].id, on ? "on" : "off");
}

int cheats_any(void) {
    for (int i = 0; i < N_CHEATS; i++)
        if (s_on[i]) return 1;
    return 0;
}

static int addr_ok(uint32_t a, unsigned w) { return a >= 0x08800000u && a + w <= 0x0A000000u; }

// The codes write fixed heap addresses that hold the career data only on some screens; elsewhere they are heap
// headers or display lists, and writing them every frame hung or crashed the game. So a cheat is applied once,
// when the player asks for it from the menu (the game is paused), and only if its targets look like the values
// it changes (in range, not all zero). Returns 1 when written.
static uint32_t eff_addr(const Op *o);

int cheats_apply(int i) {
    if (!g_mem || i < 0 || i >= N_CHEATS) return 0;
    parse_all();
    int nonzero = 0;
    for (int k = 0; k < s_nops[i]; k++) {
        const Op *o = &s_ops[i][k];
        uint32_t cur = 0;
        if (!addr_ok(eff_addr(o), o->width)) return 0;
        memcpy(&cur, host(eff_addr(o)), o->width);
        if (cur > k_cheats[i].max_cur && cur != o->val) {
            fprintf(stderr, "[CHEAT] %s not applied: %08X holds %X\n", k_cheats[i].id, eff_addr(o), cur);
            return 0;
        }
        if (cur) nonzero = 1;
    }
    if (!nonzero) {
        fprintf(stderr, "[CHEAT] %s not applied: its values are not in memory now\n", k_cheats[i].id);
        return 0;
    }
    for (int k = 0; k < s_nops[i]; k++) {
        const Op *o = &s_ops[i][k];
        uint8_t *h = host(eff_addr(o));
        if (o->width == 1) *h = (uint8_t)o->val;
        else if (o->width == 2) { uint16_t v = (uint16_t)o->val; memcpy(h, &v, 2); }
        else memcpy(h, &o->val, 4);
    }
    fprintf(stderr, "[CHEAT] %s applied\n", k_cheats[i].id);
    return 1;
}

// 1 when memory already holds every value the cheat writes (read only, safe on any screen).
int cheats_is_applied(int i) {
    if (!g_mem || i < 0 || i >= N_CHEATS) return 0;
    parse_all();
    if (!s_nops[i]) return 0;
    for (int k = 0; k < s_nops[i]; k++) {
        const Op *o = &s_ops[i][k];
        uint32_t cur = 0;
        if (!addr_ok(eff_addr(o), o->width)) return 0;
        memcpy(&cur, host(eff_addr(o)), o->width);
        if (cur != o->val) return 0;
    }
    return 1;
}

void cheats_tick(void) {}  // nothing runs every frame any more (see cheats_apply)

// Log what each cheat address holds now (checks the codes against this disc).
// The fighter codes (0x092EC9xx/0x092ED8xx) were found on a PSP, where the game's heap starts at another
// address than here, so the fighter record may sit at a shifted address. Find it by its shape: 3 attribute
// bytes then 16 skill bytes, all 1..100. With exactly one match, the fighter codes use that shift.
#define FIGHTER_REF 0x092EC964u
static int32_t s_shift;
static int s_shift_ok;
static int fighter_code(uint32_t a) { return a >= 0x092EC000u && a < 0x092EE000u; }
static int fighter_shape(uint32_t a) {
    const uint8_t *m = host(a);
    for (int k = 0; k < 20; k++) {
        if (k == 3) continue;
        if ((uint8_t)(m[k] - 1) >= 100) return 0;
    }
    uint32_t credits;
    memcpy(&credits, host(a + 0x5C), 4);  // max_credits writes 0x092EC9C0
    if (credits > 10000000u) return 0;
    const uint8_t *cond = host(a + 0xF54);  // conditioning writes 0x092ED8B8/9
    return cond[0] <= 100 && cond[1] <= 100;
}

static void find_fighter(void) {
    const uint32_t lo = 0x08E40000u, hi = 0x0A000000u - 0x1000;
    uint32_t hits[8];
    int n = 0;
    for (uint32_t a = lo; a < hi; a++) {
        if (!fighter_shape(a)) continue;
        if (n < 8) hits[n] = a;
        n++;
        a += 19;
    }
    for (int k = 0; k < n && k < 8; k++) {
        const uint8_t *m = host(hits[k]);
        uint32_t credits;
        memcpy(&credits, host(hits[k] + 0x5C), 4);
        char b[80];
        int p = 0;
        for (int x = 0; x < 20; x++) p += snprintf(b + p, sizeof b - (size_t)p, "%02X", m[x]);
        fprintf(stderr, "[CHEAT-FIND] candidate %08X (shift %+d) %s credits=%u cond=%u/%u\n", hits[k],
                (int)(hits[k] - FIGHTER_REF), b, credits, *host(hits[k] + 0xF54), *host(hits[k] + 0xF55));
    }
    s_shift_ok = n == 1;
    if (s_shift_ok) s_shift = (int32_t)(hits[0] - FIGHTER_REF);
    fprintf(stderr, "[CHEAT-FIND] %d candidates%s\n", n, s_shift_ok ? ", using the only one" : "");
}

// Fighter codes move with the record found above; with no record found they are not applied.
static uint32_t eff_addr(const Op *o) {
    if (!fighter_code(o->addr)) return o->addr;
    return s_shift_ok ? (uint32_t)((int32_t)o->addr + s_shift) : 0;
}

void cheats_probe_log(void) {
    if (!g_mem) return;
    parse_all();
    find_fighter();
    for (int i = 0; i < N_CHEATS; i++) {
        char line[256];
        int n = snprintf(line, sizeof line, "[CHEAT-PROBE] %s:", k_cheats[i].id);
        for (int k = 0; k < s_nops[i] && k < 3 && n > 0 && n < (int)sizeof line; k++) {
            const Op *o = &s_ops[i][k];
            uint32_t v = 0;
            if (addr_ok(eff_addr(o), o->width)) memcpy(&v, host(eff_addr(o)), o->width);
            n += snprintf(line + n, sizeof line - (size_t)n, " %08X=%X", eff_addr(o), v);
        }
        fprintf(stderr, "%s\n", line);
    }
}

// config.txt: cheats=id,id,...
void cheats_load(const char *list) {
    parse_all();
    for (int i = 0; i < N_CHEATS; i++) s_on[i] = 0;
    if (!list) return;
    for (int i = 0; i < N_CHEATS; i++) {
        size_t n = strlen(k_cheats[i].id);
        for (const char *p = list; (p = strstr(p, k_cheats[i].id)); p += n)
            if ((p == list || p[-1] == ',') && (p[n] == ',' || p[n] == 0)) { s_on[i] = 1; break; }
    }
}

void cheats_save_list(char *out, size_t cap) {
    size_t n = 0;
    out[0] = 0;
    for (int i = 0; i < N_CHEATS; i++)
        if (s_on[i] && n < cap) n += (size_t)snprintf(out + n, cap - n, "%s%s", n ? "," : "", k_cheats[i].id);
}
