// SPDX-License-Identifier: MIT
// Dispatch into the recompiled MWo3 overlays. Each overlay was emitted with its own prefix and
// table (recomp/emit.py, PREFIX); the game copies the whole overlay file, header included, to
// OVERLAY_BASE, so the id at +4 tells which one is resident.
#include "overlays.h"
#include "func_table.h"

#include <stdio.h>

#define OVERLAY_TABLE(name)                      \
    extern const FuncEntry g_funcs_##name[];     \
    extern const unsigned g_func_count_##name;
OVERLAY_TABLE(adhoc)
OVERLAY_TABLE(topmenu)
OVERLAY_TABLE(ingame1p)
OVERLAY_TABLE(cafcareer)

static RecompFunc lookup(const FuncEntry *t, unsigned n, uint32_t addr) {
    unsigned lo = 0, hi = n;
    while (lo < hi) {
        unsigned mid = (lo + hi) / 2;
        if (t[mid].addr < addr) lo = mid + 1;
        else hi = mid;
    }
    return lo < n && t[lo].addr == addr ? t[lo].fn : NULL;
}

// Cache tag for runtime/main.c's indirect-call cache: which overlay owns addr now (0 outside the region).
uint32_t overlay_cache_tag(uint32_t addr) {
    if (addr < OVERLAY_BASE || addr >= OVERLAY_END) return 0;
    return mem_r32(OVERLAY_BASE) == 0x336F574Du ? 0x100u | mem_r32(OVERLAY_BASE + 4) : 1u;
}

RecompFunc overlay_find_func(uint32_t addr) {
    if (addr < OVERLAY_BASE || addr >= OVERLAY_END) return NULL;
    if (mem_r32(OVERLAY_BASE) != 0x336F574Du) return NULL;  // "MWo3": nothing loaded
    uint32_t id = mem_r32(OVERLAY_BASE + 4);
    static uint32_t last_id;
    if (id != last_id) {  // a new module: a mark for devkitnx (tools/devkitnx) and the log
        static const char *names[] = {"?", "?", "?", "adhoc", "menu", "ingame1p", "cafcareer"};
        last_id = id;
        fprintf(stderr, "[AT] mark modulo_%s frame=0\n", id < 7 ? names[id] : "?");
    }
    switch (id) {
    case 3: return lookup(g_funcs_adhoc, g_func_count_adhoc, addr);
    case 4: return lookup(g_funcs_topmenu, g_func_count_topmenu, addr);
    case 5: return lookup(g_funcs_ingame1p, g_func_count_ingame1p, addr);
    case 6: return lookup(g_funcs_cafcareer, g_func_count_cafcareer, addr);
    default: return NULL;
    }
}
