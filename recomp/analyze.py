"""Whole-program analysis: decode .text, find functions, gather stats."""
import bisect
import struct
import sys
from collections import Counter

from . import elf, mips


def eh_frame_functions(img):
    """(start, size) of every FDE; pc_begin is absolute after relocation."""
    sec = img.sections.get(".eh_frame")
    if sec is None:  # fixed-address executables built without unwind tables
        return []
    m, o = img.mem, sec.addr - img.base
    end = o + sec.size
    out = []
    while o < end:
        length, = struct.unpack_from("<I", m, o)
        if length == 0:
            break
        cie_id, = struct.unpack_from("<I", m, o + 4)
        if cie_id != 0:
            out.append(struct.unpack_from("<II", m, o + 8))
        o += 4 + length
    return out


def import_stubs(img):
    """stub address -> (library, nid)"""
    sec = img.sections[".lib.stub"]
    stubs = {}
    o, end = sec.addr, sec.addr + sec.size
    while o < end:
        name_va, _ver, _attr, entsz, _nv, nfuncs, nids_va, stubs_va = struct.unpack_from(
            "<IHHBBHII", img.mem, o - img.base)
        lib = img.cstr(name_va)
        for k in range(nfuncs):
            stubs[stubs_va + 8 * k] = (lib, img.u32(nids_va + 4 * k))
        o += (entsz or 5) * 4
    return stubs


def data_constructors(img):
    """UFC Undisputed 2010's toolchain keeps its static constructors in .data, called through a table of
    pointers (also in .data) that the C runtime walks at start-up. Returns their addresses and sets
    nothing if the executable has none: a table is a run of >= 8 consecutive words pointing into .data at
    `addiu sp, sp, -N` prologues."""
    sec = img.sections.get(".data")
    if sec is None:
        return []
    lo, hi = sec.addr, sec.addr + sec.size
    ctors = img.sections.get(".ctors")
    if ctors is not None:  # an overlay: its header gives the table
        ptrs = [img.u32(a) for a in range(ctors.addr, ctors.addr + ctors.size, 4)]
        ptrs = sorted({v for v in ptrs if lo <= v < hi and not v & 3})
        if not ptrs:
            return []
        data_constructors.table = ctors.addr
        return ptrs
    is_prologue = lambda a: lo <= a < hi and not a & 3 and img.u32(a) >> 16 == 0x27BD and img.u32(a) & 0x8000
    best, run = [], []
    for a in range(lo, hi, 4):
        v = img.u32(a)
        if is_prologue(v):
            run.append((a, v))
            continue
        if len(run) > len(best):
            best = run
        run = []
    if len(run) > len(best):
        best = run
    if len(best) < 8:
        return []
    data_constructors.table = best[0][0]
    return sorted({v for _, v in best})


# (load address, bytes) of code that runs alongside this executable and calls into it (overlays)
EXTERNAL_CODE = []


class Program:
    def __init__(self, path):
        self.img = img = elf.load(path)
        # code = .init + .text + .fini (contiguous); import stubs are handled apart
        first = img.sections.get(".init") or img.sections[".text"]
        last = img.sections.get(".fini") or img.sections[".text"]
        self.text_start, self.text_end = first.addr, last.addr + last.size
        # extra code outside .text: static constructors that this toolchain places in .data
        self.ctor_starts, self.ranges = data_constructors(img), [(self.text_start, self.text_end)]
        if self.ctor_starts:
            self.ctor_table = data_constructors.table
            self.ranges.append((min(self.ctor_starts), self.ctor_table))
        self.insns = {}
        for lo, hi in self.ranges:
            for a in range(lo, hi, 4):
                self.insns[a] = mips.decode(a, img.u32(a))
        self.stubs = import_stubs(img)
        self.jump_tables = self._find_jump_tables()
        self._find_functions()

    def _after_return(self, a):
        """a follows `jr ra` + delay slot (+ alignment nops), starts a code range, or is a stack-frame
        prologue (`addiu sp, sp, -N`) right after an unconditional jump"""
        if any(a == lo for lo, _ in self.ranges):
            return True
        w = self.img.u32(a)
        if w >> 16 == 0x27BD and w & 0x8000:
            j = a - 4
            while j > a - 20 and self.in_text(j) and self.img.u32(j) == 0:
                j -= 4
            # the jump itself, never its delay slot: a jump at a - 4 would make `a` the delay slot
            for k in ((j, j - 4) if j < a - 4 else (j - 4,)):
                x = self.img.u32(k)
                if x >> 26 == 2 or x == 0x03E00008 or x >> 16 == 0x1000:  # j / jr ra / b
                    return True
        j = a - 4
        while j > a - 20 and self.in_text(j) and self.img.u32(j) == 0:
            j -= 4
        tables = getattr(self, "jump_tables", {})
        for k in ((j, j - 4) if j < a - 4 else (j - 4,)):
            x = self.img.u32(k)
            # jr ra, or a tail call through a register (jr t9), but not a switch's jr: its case labels follow
            if x == 0x03E00008 or x >> 26 == 2 or (x >> 26 == 0 and x & 0x1FFFFF == 0x8 and k not in tables):
                return a not in getattr(self, "_case_labels", ())
        return False

    def in_text(self, a):
        return any(lo <= a < hi for lo, hi in self.ranges)

    def range_end(self, a):
        return next(hi for lo, hi in self.ranges if lo <= a < hi)

    def _find_jump_tables(self):
        """jr address -> list of case targets.

        GCC emits: sltiu at,idx,N / beqz at,default / sll / lui+addu / lw r,%lo(T)(at) / jr r
        """
        img, tables = self.img, {}
        for a, i in self.insns.items():
            if i.op != "jr" or i.rs == 31:
                continue
            table = count = lw_off = None
            for back in range(1, 24):
                j = self.insns.get(a - 4 * back)
                if j is None or (j.op in ("jr", "j") and back > 1):
                    break
                rel = img.relocs.get(j.addr)
                lo = rel[1] if rel and rel[0] == elf.R_MIPS_LO16 else None
                if lw_off is None and j.op == "lw" and j.rt == i.rs:
                    if lo is not None:  # lw r, %lo(T)(at)
                        table = lo
                    lw_off = 0 if lo is not None else j.imm
                elif table is None and lw_off is not None and lo is not None and j.op == "addiu":
                    table = lo + lw_off  # addiu at, at, %lo(T); lw r, 0(at)
                elif table is not None and j.op == "sltiu":
                    count = j.imm
                    break
            if table is None or count is None:
                continue
            tables[a] = [img.u32(table + 4 * k) for k in range(count)]
        return tables

    def _find_functions(self):
        img = self.img
        case_labels = {t for targets in self.jump_tables.values() for t in targets}
        self._case_labels = case_labels
        overlay = ".ctors" in img.sections
        if overlay:
            dsec = img.sections[".data"]
            own_lo, own_hi = self.text_start - 0x40, dsec.addr + dsec.size
        starts = {}
        for pc, size in eh_frame_functions(img):
            if self.in_text(pc):
                starts[pc] = "eh_frame"
        for i in self.insns.values():
            if i.op == "jal" and self.in_text(i.target):
                starts.setdefault(i.target, "jal")
        # pointers to code stored in data (vtables, callbacks, ctors)
        for loc, (typ, target) in img.relocs.items():
            if target in case_labels:
                continue
            if typ == elf.R_MIPS_32 and self.in_text(target) and not self.in_text(loc):
                # an overlay: the main executable's data also points into the other overlays that share
                # this address range, so trust those pointers only where a function plausibly starts
                if overlay and not own_lo <= loc < own_hi and not self._after_return(target):
                    continue
                starts.setdefault(target, "dataptr")
            # la/addiu pairs building a code address (callbacks passed as args)
            if typ == elf.R_MIPS_LO16 and self.in_text(target) and self.in_text(loc):
                starts.setdefault(target, "codeptr")
        for s in (".init", ".fini"):
            if s in img.sections:
                starts.setdefault(img.sections[s].addr, "section")
        starts.setdefault(img.entry, "entry")
        # calls into this executable from code loaded later (UFC 2010's overlays): jal/j targets and
        # lui+addiu code addresses found in those blobs
        for base, blob in EXTERNAL_CODE:
            words = struct.unpack_from(f"<{len(blob) // 4}I", blob)
            for k, w in enumerate(words):
                op = w >> 26
                if op in (2, 3):
                    t = ((base + 4 * k) & 0xF0000000) | ((w & 0x3FFFFFF) << 2)
                    if self.in_text(t) and t not in case_labels:
                        starts.setdefault(t, "external")
                elif op == 0x0F:  # lui rt, hi ... addiu rX, rt, lo
                    rt, hi = (w >> 16) & 31, w & 0xFFFF
                    for x in words[k + 1:k + 9]:
                        if x >> 26 == 0x09 and (x >> 21) & 31 == rt:
                            t = ((hi << 16) + ((x & 0xFFFF) ^ 0x8000) - 0x8000) & 0xFFFFFFFF
                            if self.in_text(t) and not t & 3 and t not in case_labels:
                                starts.setdefault(t, "external")
                            break
        # functions reached only through pointers built at run time: `addiu sp, sp, -N` right after a
        # `jr ra`, its delay slot and any alignment nops starts a function
        for lo, hi in self.ranges:
            for a in range(lo + 8, hi, 4):
                w = img.u32(a)
                if w >> 16 != 0x27BD or not w & 0x8000:
                    continue
                j = a - 4  # skip alignment nops back to the previous function's delay slot
                while j > a - 20 and j >= lo and img.u32(j) == 0:
                    j -= 4
                if any(x == 0x03E00008 or x >> 26 == 2 for x in (img.u32(j), img.u32(j - 4))):
                    starts.setdefault(a, "prologue")
        for a in self.ctor_starts:
            starts.setdefault(a, "ctor")
        for lo, _ in self.ranges[1:]:
            starts.setdefault(lo, "ctor")

        # .eh_frame boundaries are authoritative: anything else landing strictly
        # inside one is a label (unrecognised jump table, computed goto), not a function
        eh = sorted((a, a + sz) for a, sz in eh_frame_functions(img) if self.in_text(a))
        eh_starts = [a for a, _ in eh]
        self.internal_labels = set(case_labels)
        for a in [a for a, src in starts.items() if src != "eh_frame"]:
            k = bisect.bisect_right(eh_starts, a) - 1
            if k >= 0 and eh[k][0] < a < eh[k][1]:
                del starts[a]
                self.internal_labels.add(a)
        # Cross-jumping: GCC lets functions jump (j / branches) into code of
        # another function, typically a shared epilogue. Every such target
        # becomes an entry point of its own ("fragment"); repeat until stable.
        while True:
            ordered = sorted(starts)
            added = 0
            for i in self.insns.values():
                if not (i.op == "j" or i.is_branch) or not self.in_text(i.target):
                    continue
                k = bisect.bisect_right(ordered, i.addr) - 1
                lo = ordered[k] if k >= 0 else self.text_start
                hi = min(ordered[k + 1] if k + 1 < len(ordered) else self.range_end(i.addr), self.range_end(i.addr))
                if not lo <= i.target < hi and i.target not in starts:
                    starts[i.target] = "fragment"
                    added += 1
            if not added:
                break
        self.func_starts = starts
        ordered = sorted(starts)
        self.functions = [(a, min(ordered[k + 1] if k + 1 < len(ordered) else self.range_end(a), self.range_end(a)) - a)
                          for k, a in enumerate(ordered)]
        assert all(sz > 0 for _, sz in self.functions)


def main(path):
    p = Program(path)
    ops = Counter(i.op for i in p.insns.values())
    total = len(p.insns)
    print(f".text: {total} instructions, {len(p.functions)} functions")
    print("  by source:", dict(Counter(p.func_starts.values())))
    unknown = ops.pop("?", 0)
    print(f"  undecoded: {unknown}")
    vfpu = sum(n for o, n in ops.items() if o.startswith(("vfpu", "lv", "sv", "mfv", "mtv", "bv")))
    fpu = sum(n for o, n in ops.items() if o.endswith(".s") or o in ("lwc1", "swc1", "mfc1", "mtc1", "cvt.s.w") or o.startswith("bc1"))
    print(f"  FPU: {fpu} ({100 * fpu / total:.1f}%)  VFPU: {vfpu} ({100 * vfpu / total:.1f}%)")
    indirect = sum(1 for i in p.insns.values() if i.op == "jr" and i.rs != 31)
    print(f"  jr non-$ra: {indirect}, recognised jump tables: {len(p.jump_tables)}")
    print("  jalr (indirect calls):", ops.get("jalr", 0))
    print("  syscall:", ops.get("syscall", 0), " imports:", len(p.stubs))
    print("  top ops:", ", ".join(f"{o} {n}" for o, n in ops.most_common(40)))


if __name__ == "__main__":
    main(sys.argv[1])
