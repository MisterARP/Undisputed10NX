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

void cheats_tick(void) {
    if (!g_mem || !cheats_any()) return;
    parse_all();
    static unsigned s_skips[N_CHEATS];
    for (int i = 0; i < N_CHEATS; i++) {
        if (!s_on[i]) continue;
        int ok = 1, nonzero = 0;
        for (int k = 0; k < s_nops[i] && ok; k++) {
            const Op *o = &s_ops[i][k];
            uint32_t cur = 0;
            if (!addr_ok(o->addr, o->width)) { ok = 0; break; }
            memcpy(&cur, host(o->addr), o->width);
            if (cur > k_cheats[i].max_cur && cur != o->val) ok = 0;
            if (cur) nonzero = 1;
        }
        if (!ok || !nonzero) {
            if (s_skips[i]++ % 600 == 0)
                fprintf(stderr, "[CHEAT] %s waits: its values are not in memory now\n", k_cheats[i].id);
            continue;
        }
        for (int k = 0; k < s_nops[i]; k++) {
            const Op *o = &s_ops[i][k];
            uint8_t *h = host(o->addr);
            if (o->width == 1) *h = (uint8_t)o->val;
            else if (o->width == 2) { uint16_t v = (uint16_t)o->val; memcpy(h, &v, 2); }
            else memcpy(h, &o->val, 4);
        }
    }
}

// Log what each cheat address holds now (checks the codes against this disc).
void cheats_probe_log(void) {
    if (!g_mem) return;
    parse_all();
    for (int i = 0; i < N_CHEATS; i++) {
        char line[256];
        int n = snprintf(line, sizeof line, "[CHEAT-PROBE] %s:", k_cheats[i].id);
        for (int k = 0; k < s_nops[i] && k < 3 && n > 0 && n < (int)sizeof line; k++) {
            const Op *o = &s_ops[i][k];
            uint32_t v = 0;
            if (addr_ok(o->addr, o->width)) memcpy(&v, host(o->addr), o->width);
            n += snprintf(line + n, sizeof line - (size_t)n, " %08X=%X", o->addr, v);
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
