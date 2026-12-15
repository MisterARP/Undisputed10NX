// SPDX-License-Identifier: MIT
// Fallback MIPS (Allegrex) interpreter for code the static recompiler did not find.
//
// A call to an address with no recompiled function used to stop the game ("indirect call to unknown
// address"). Now that code is interpreted instead: interp_call() runs from the address until it
// returns with `jr $ra`. Calls it makes (jal/jalr/bal) go back through call_indirect(), so they run
// recompiled code when it exists. Semantics follow recomp/emit.py, which the generated code uses.
#include <math.h>
#include <stdio.h>
#include <stdlib.h>

#include "recomp.h"

void hle_call(Ctx *c, uint32_t idx);

#define RS ((w >> 21) & 31)
#define RT ((w >> 16) & 31)
#define RD ((w >> 11) & 31)
#define SA ((w >> 6) & 31)
#define FN (w & 63)
#define IMM ((uint32_t)(int32_t)(int16_t)(w & 0xFFFF))
#define UIMM (w & 0xFFFFu)
#define R(n) c->r[n]
#define S(n) ((int32_t)c->r[n])
#define F(n) c->f[n].f
#define FU(n) c->f[n].u
#define ADDR (R(RS) + IMM)

static int interp_depth;

// Executes one non-branch instruction. Returns 0 if it is not one this interpreter knows.
static int exec_one(Ctx *c, uint32_t pc, uint32_t w) {
    uint32_t op = w >> 26, v;
    switch (op) {
    case 0x00:
        switch (FN) {
        case 0x00: v = R(RT) << SA; break;
        case 0x02: v = RS == 1 ? (SA ? (R(RT) >> SA) | (R(RT) << (32 - SA)) : R(RT)) : R(RT) >> SA; break;
        case 0x03: v = (uint32_t)(S(RT) >> SA); break;
        case 0x04: v = R(RT) << (R(RS) & 31); break;
        case 0x06: {
            uint32_t s = R(RS) & 31;
            v = SA == 1 ? (s ? (R(RT) >> s) | (R(RT) << (32 - s)) : R(RT)) : R(RT) >> s;
            break;
        }
        case 0x07: v = (uint32_t)(S(RT) >> (R(RS) & 31)); break;
        case 0x0A: if (!R(RT) && RD) R(RD) = R(RS); return 1;
        case 0x0B: if (R(RT) && RD) R(RD) = R(RS); return 1;
        case 0x0F: return 1;  // sync
        case 0x10: v = c->hi; break;
        case 0x11: c->hi = R(RS); return 1;
        case 0x12: v = c->lo; break;
        case 0x13: c->lo = R(RS); return 1;
        case 0x16: v = clz32(R(RS)); break;
        case 0x17: v = clz32(~R(RS)); break;
        case 0x18: { int64_t p = (int64_t)S(RS) * S(RT); c->lo = (uint32_t)p; c->hi = (uint32_t)((uint64_t)p >> 32); return 1; }
        case 0x19: { uint64_t p = (uint64_t)R(RS) * R(RT); c->lo = (uint32_t)p; c->hi = (uint32_t)(p >> 32); return 1; }
        case 0x1A: do_div(c, S(RS), S(RT)); return 1;
        case 0x1B: do_divu(c, R(RS), R(RT)); return 1;
        case 0x1C: acc_add(c, (int64_t)S(RS) * S(RT)); return 1;
        case 0x1D: acc_add(c, (int64_t)((uint64_t)R(RS) * R(RT))); return 1;
        case 0x2E: acc_add(c, -((int64_t)S(RS) * S(RT))); return 1;
        case 0x2F: acc_add(c, -(int64_t)((uint64_t)R(RS) * R(RT))); return 1;
        case 0x20: case 0x21: v = R(RS) + R(RT); break;
        case 0x22: case 0x23: v = R(RS) - R(RT); break;
        case 0x24: v = R(RS) & R(RT); break;
        case 0x25: v = R(RS) | R(RT); break;
        case 0x26: v = R(RS) ^ R(RT); break;
        case 0x27: v = ~(R(RS) | R(RT)); break;
        case 0x2A: v = S(RS) < S(RT); break;
        case 0x2B: v = R(RS) < R(RT); break;
        case 0x2C: v = S(RS) > S(RT) ? R(RS) : R(RT); break;
        case 0x2D: v = S(RS) < S(RT) ? R(RS) : R(RT); break;
        default: return 0;
        }
        if (RD) R(RD) = v;
        return 1;
    case 0x08: case 0x09: if (RT) R(RT) = R(RS) + IMM; return 1;
    case 0x0A: if (RT) R(RT) = S(RS) < (int32_t)IMM; return 1;
    case 0x0B: if (RT) R(RT) = R(RS) < IMM; return 1;
    case 0x0C: if (RT) R(RT) = R(RS) & UIMM; return 1;
    case 0x0D: if (RT) R(RT) = R(RS) | UIMM; return 1;
    case 0x0E: if (RT) R(RT) = R(RS) ^ UIMM; return 1;
    case 0x0F: if (RT) R(RT) = UIMM << 16; return 1;
    case 0x20: v = (uint32_t)(int8_t)mem_r8(ADDR); goto load;
    case 0x21: v = (uint32_t)(int16_t)mem_r16(ADDR); goto load;
    case 0x22: v = do_lwl(R(RT), ADDR); goto load;
    case 0x23: case 0x30: v = mem_r32(ADDR); goto load;
    case 0x24: v = mem_r8(ADDR); goto load;
    case 0x25: v = mem_r16(ADDR); goto load;
    case 0x26: v = do_lwr(R(RT), ADDR); goto load;
    case 0x28: mem_w8(ADDR, (uint8_t)R(RT)); return 1;
    case 0x29: mem_w16(ADDR, (uint16_t)R(RT)); return 1;
    case 0x2A: do_swl(R(RT), ADDR); return 1;
    case 0x2B: mem_w32(ADDR, R(RT)); return 1;
    case 0x2E: do_swr(R(RT), ADDR); return 1;
    case 0x38: mem_w32(ADDR, R(RT)); if (RT) R(RT) = 1; return 1;  // sc
    case 0x2F: return 1;  // cache
    case 0x31: FU(RT) = mem_r32(ADDR); return 1;
    case 0x39: mem_w32(ADDR, FU(RT)); return 1;
    case 0x11: {  // FPU
        uint32_t fs = RD, ft = RT, fd = SA;
        switch (RS) {
        case 0x00: if (RT) R(RT) = FU(fs); return 1;
        case 0x02: if (RT) R(RT) = fs == 31 ? c->fcr31 | (c->fcc << 23) : 0x3351; return 1;
        case 0x04: FU(fs) = R(RT); return 1;
        case 0x06: if (fs == 31) { c->fcr31 = R(RT) & ~(1u << 23); c->fcc = (R(RT) >> 23) & 1; } return 1;
        case 0x10:
            if (FN >= 0x30) { c->fcc = (uint32_t)fcmp(F(fs), F(ft), (int)(w & 7)); return 1; }
            switch (FN) {
            case 0x00: F(fd) = F(fs) + F(ft); return 1;
            case 0x01: F(fd) = F(fs) - F(ft); return 1;
            case 0x02: F(fd) = F(fs) * F(ft); return 1;
            case 0x03: F(fd) = F(fs) / F(ft); return 1;
            case 0x04: F(fd) = sqrtf(F(fs)); return 1;
            case 0x05: F(fd) = fabsf(F(fs)); return 1;
            case 0x06: FU(fd) = FU(fs); return 1;
            case 0x07: FU(fd) = FU(fs) ^ 0x80000000u; return 1;
            case 0x0C: FU(fd) = (uint32_t)f2i(F(fs), 0); return 1;
            case 0x0D: FU(fd) = (uint32_t)f2i(F(fs), 1); return 1;
            case 0x0E: FU(fd) = (uint32_t)f2i(F(fs), 2); return 1;
            case 0x0F: FU(fd) = (uint32_t)f2i(F(fs), 3); return 1;
            case 0x24: FU(fd) = (uint32_t)f2i(F(fs), (int)(c->fcr31 & 3)); return 1;
            }
            return 0;
        case 0x14:
            if (FN == 0x20) { F(fd) = (float)(int32_t)FU(fs); return 1; }
            return 0;
        }
        return 0;
    }
    case 0x1C:  // SPECIAL2
        if (FN == 0x24) { if (RT) R(RT) = c->ic; return 1; }
        if (FN == 0x26) { c->ic = R(RT); return 1; }
        return 0;
    case 0x1F:  // SPECIAL3
        if (FN == 0x00) {  // ext
            uint32_t size = RD + 1;
            if (RT) R(RT) = (R(RS) >> SA) & (size >= 32 ? 0xFFFFFFFFu : (1u << size) - 1);
            return 1;
        }
        if (FN == 0x04) {  // ins
            uint32_t pos = SA, size = RD - SA + 1;
            uint32_t mask = (size >= 32 ? 0xFFFFFFFFu : ((1u << size) - 1)) << pos;
            if (RT) R(RT) = (R(RT) & ~mask) | ((R(RS) << pos) & mask);
            return 1;
        }
        if (FN == 0x20) {
            uint32_t t = R(RT);
            switch (SA) {
            case 0x10: v = (uint32_t)(int8_t)t; break;
            case 0x18: v = (uint32_t)(int16_t)t; break;
            case 0x02: v = ((t & 0x00FF00FFu) << 8) | ((t >> 8) & 0x00FF00FFu); break;
            case 0x03: v = __builtin_bswap32(t); break;
            case 0x14: v = bitrev32(t); break;
            default: return 0;
            }
            if (RD) R(RD) = v;
            return 1;
        }
        return 0;
    case 0x12:  // COP2 transfers (branches are handled by the caller)
    case 0x18: case 0x19: case 0x1B: case 0x34: case 0x37: case 0x3C: case 0x3F:
    case 0x32: case 0x35: case 0x36: case 0x3A: case 0x3D: case 0x3E:
        vfpu_exec(c, pc, w);
        return 1;
    }
    return 0;
load:
    if (RT) R(RT) = v;
    return 1;
}

// Branch condition; *likely = branch-likely form; *link = sets $ra. Returns -1 if w is not a branch.
static int branch_taken(Ctx *c, uint32_t w, int *likely, int *link) {
    uint32_t op = w >> 26;
    *likely = *link = 0;
    switch (op) {
    case 0x04: case 0x14: *likely = op == 0x14; return R(RS) == R(RT);
    case 0x05: case 0x15: *likely = op == 0x15; return R(RS) != R(RT);
    case 0x06: case 0x16: *likely = op == 0x16; return S(RS) <= 0;
    case 0x07: case 0x17: *likely = op == 0x17; return S(RS) > 0;
    case 0x01: {
        uint32_t k = RT;
        if (k != 0x00 && k != 0x01 && k != 0x02 && k != 0x03 && (k & ~3u) != 0x10) return -1;
        *likely = (k & 2) != 0;
        *link = (k & 0x10) != 0;
        return (k & 1) ? S(RS) >= 0 : S(RS) < 0;
    }
    case 0x11:
        if (RS != 0x08) return -1;
        *likely = (RT & 2) != 0;
        return (RT & 1) ? c->fcc != 0 : c->fcc == 0;
    case 0x12:
        if (RS != 0x08) return -1;
        *likely = (RT & 2) != 0;
        return ((c->vfpu_ctrl[3] >> ((RT >> 2) & 7)) & 1) == (RT & 1);
    }
    return -1;
}

static void delay(Ctx *c, uint32_t pc) {
    uint32_t w = mem_r32(pc);
    if (!exec_one(c, pc, w)) recomp_trap(c, pc, "interp: unsupported instruction in delay slot");
}

int interp_known(uint32_t addr);  // main.c: a recompiled function or an import stub starts here

void interp_call(Ctx *c, uint32_t entry) {
    static int logged;
    if (logged < 64) {
        logged++;
        fprintf(stderr, "[interp] ejecutando %08X sin traducir (ra=%08X)\n", entry, c->r[31]);
    }
    if (++interp_depth > 64) recomp_trap(c, entry, "interp: recursion too deep");
    uint32_t saved[10], ra0 = c->r[31];
    for (int k = 0; k < 8; k++) saved[k] = c->r[16 + k];
    saved[8] = c->r[29];
    saved[9] = c->r[30];
    uint32_t pc = entry;
    for (;;) {
        uint32_t w = mem_r32(pc), op = w >> 26;
        if (op == 0 && (FN == 0x08 || FN == 0x09)) {  // jr / jalr
            uint32_t t = R(RS), rs = RS, rd = RD;
            delay(c, pc + 4);
            if (FN == 0x09) {
                if (rd) R(rd) = pc + 8;
                call_indirect(c, t);
                pc += 8;
                continue;
            }
            if (rs == 31) break;  // return
            pc = t;
            continue;
        }
        if (op == 0x02 || op == 0x03) {
            uint32_t t = ((pc + 4) & 0xF0000000u) | ((w & 0x03FFFFFFu) << 2);
            delay(c, pc + 4);
            if (op == 0x03) {
                R(31) = pc + 8;
                call_indirect(c, t);
                pc += 8;
                continue;
            }
            if (interp_known(t)) {  // tail call
                call_indirect(c, t);
                break;
            }
            pc = t;
            continue;
        }
        int likely, link, taken = branch_taken(c, w, &likely, &link);
        if (taken >= 0) {
            uint32_t t = pc + 4 + (IMM << 2);
            if (link) R(31) = pc + 8;
            if (taken || !likely) delay(c, pc + 4);
            if (taken && link) {
                call_indirect(c, t);
                pc += 8;
            } else {
                pc = taken ? t : pc + 8;
            }
            continue;
        }
        if (op == 0 && (FN == 0x0C || FN == 0x0D)) recomp_trap(c, pc, "interp: syscall/break");
        if (!exec_one(c, pc, w)) recomp_trap(c, pc, "interp: unsupported instruction");
        pc += 4;
    }
    interp_depth--;
    static int bad;
    for (int k = 0; k < 10 && bad < 40; k++) {
        int reg = k < 8 ? 16 + k : (k == 8 ? 29 : 30);
        if (c->r[reg] != saved[k]) {
            bad++;
            fprintf(stderr, "[interp] %08X (ra=%08X) cambió $%d %08X -> %08X\n", entry, ra0, reg, saved[k], c->r[reg]);
        }
    }
}
