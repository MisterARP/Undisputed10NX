"""Load a PSP executable: a PRX (ET_SCE_PRX), relocated to a fixed base address, or a
fixed-address ELF (ET_EXEC, e.g. UFC Undisputed 2010) whose relocations are rebuilt by scanning."""
import struct
from dataclasses import dataclass, field

BASE = 0x08804000  # where the PSP kernel loads the first user PRX

SHT_PRXRELOC = 0x700000A0
R_MIPS_32, R_MIPS_26, R_MIPS_HI16, R_MIPS_LO16 = 2, 4, 5, 6


@dataclass
class Section:
    name: str
    type: int
    addr: int  # relocated address (0 if not allocated)
    offset: int
    size: int
    info: int


@dataclass
class Segment:
    vaddr: int  # relocated
    offset: int
    filesz: int
    memsz: int


@dataclass
class Image:
    base: int
    mem: bytearray  # covers [base, base + len(mem))
    segments: list
    sections: dict
    entry: int
    # address -> (type, target) for every relocated location
    relocs: dict = field(default_factory=dict)

    def u32(self, addr):
        return struct.unpack_from("<I", self.mem, addr - self.base)[0]

    def cstr(self, addr):
        o = addr - self.base
        return self.mem[o:self.mem.index(b"\0", o)].decode(errors="replace")

    def contains(self, addr):
        return self.base <= addr < self.base + len(self.mem)


def load(path, base=BASE):
    d = open(path, "rb").read()
    e_type, = struct.unpack_from("<H", d, 0x10)
    entry, phoff, shoff = struct.unpack_from("<III", d, 0x18)
    fixed = e_type == 2  # ET_EXEC: addresses are already absolute
    phnum, = struct.unpack_from("<H", d, 0x2C)
    shnum, shstrndx = struct.unpack_from("<HH", d, 0x30)

    segs = []
    for i in range(phnum):
        p_type, off, vaddr, _paddr, filesz, memsz, _flags, _align = struct.unpack_from(
            "<8I", d, phoff + 32 * i)
        if p_type == 1:
            segs.append(Segment(vaddr if fixed else base + vaddr, off, filesz, memsz))
    if fixed:
        base = min(s.vaddr for s in segs)

    size = max(s.vaddr + s.memsz for s in segs) - base
    mem = bytearray(size)
    for s in segs:
        mem[s.vaddr - base:s.vaddr - base + s.filesz] = d[s.offset:s.offset + s.filesz]

    raw = [struct.unpack_from("<10I", d, shoff + 40 * i) for i in range(shnum)]
    strtab = raw[shstrndx][4]
    sections = {}
    for name_off, typ, flags, addr, off, sz, _link, info, _align, _entsz in raw:
        name = d[strtab + name_off:d.index(b"\0", strtab + name_off)].decode()
        alloc = flags & 2
        sections[name] = Section(name, typ, (addr if fixed else base + addr) if alloc else 0, off, sz, info)

    img = Image(base, mem, segs, sections, entry if fixed else base + entry)
    if fixed:
        synth_relocs(img)
        return img
    for sec in sections.values():
        if sec.type == SHT_PRXRELOC:
            _apply_relocs(img, d[sec.offset:sec.offset + sec.size])
    return img


def _sext16(x):
    return x - 0x10000 if x & 0x8000 else x


def _apply_relocs(img, data):
    """PSP-style relocation: each entry names the segment holding the location
    (ofs_base) and the segment the stored value is relative to (addr_base).

    Patching follows the PSP kernel loader: a HI16 takes its low half from the
    next LO16 in list order; a LO16 just adds the base to its own 16 bits.
    """
    m, b = img.mem, img.base
    entries = []
    for i in range(0, len(data), 8):
        r_offset, info = struct.unpack_from("<II", data, i)
        loc = img.segments[(info >> 8) & 0xFF].vaddr + r_offset
        entries.append((info & 0xFF, loc, img.segments[(info >> 16) & 0xFF].vaddr))
    orig = {loc: struct.unpack_from("<I", m, loc - b)[0] for _, loc, _ in entries}
    next_lo, nxt = [None] * len(entries), None
    for k in range(len(entries) - 1, -1, -1):
        next_lo[k] = nxt
        if entries[k][0] == R_MIPS_LO16:
            nxt = entries[k]

    for k, (typ, loc, rel_to) in enumerate(entries):
        word = orig[loc]
        if typ == R_MIPS_32:
            word = (word + rel_to) & 0xFFFFFFFF
        elif typ == R_MIPS_26:
            target = ((word & 0x03FFFFFF) << 2) + rel_to
            word = (word & 0xFC000000) | ((target >> 2) & 0x03FFFFFF)
        elif typ == R_MIPS_HI16:
            lo = _sext16(orig[next_lo[k][1]] & 0xFFFF) if next_lo[k] else 0
            full = ((word & 0xFFFF) << 16) + lo + rel_to
            hi = ((full >> 16) + (1 if full & 0x8000 else 0)) & 0xFFFF
            word = (word & 0xFFFF0000) | hi
        elif typ == R_MIPS_LO16:
            word = (word & 0xFFFF0000) | ((word + rel_to) & 0xFFFF)
        else:
            raise ValueError(f"unsupported reloc type {typ} at {loc:#x}")
        struct.pack_into("<I", m, loc - b, word)

    # Targets for analysis, from the patched code. A LO16 user reads the
    # register the matching lui wrote; pair them by register in list order.
    hi_val = {}
    for typ, loc, _ in entries:
        word = img.u32(loc)
        if typ == R_MIPS_32:
            img.relocs[loc] = (typ, word)
        elif typ == R_MIPS_26:
            img.relocs[loc] = (typ, ((loc + 4) & 0xF0000000) | ((word & 0x03FFFFFF) << 2))
        elif typ == R_MIPS_HI16:
            hi_val[(word >> 16) & 31] = (word & 0xFFFF) << 16
        elif typ == R_MIPS_LO16:
            reg = (word >> 21) & 31
            if reg in hi_val:
                img.relocs[loc] = (typ, (hi_val[reg] + _sext16(word & 0xFFFF)) & 0xFFFFFFFF)
    # every HI16 gets the target of the LO16 sharing its register, if any
    for typ, loc, _ in entries:
        if typ == R_MIPS_HI16:
            word = img.u32(loc)
            img.relocs.setdefault(loc, (typ, (word & 0xFFFF) << 16))


def synth_relocs(img):
    """Rebuild the relocation facts analyze.py relies on for an ET_EXEC with no relocations.

    - R_MIPS_32: aligned words outside .text whose value points into .text (vtables, callbacks).
    - R_MIPS_LO16: the low half of a `lui rX, hi` + `addiu/ori/lw/sw.. rY, lo(rX)` pair, recorded at
      the second instruction with the full address as target (jump tables, code pointers).
    """
    text = img.sections[".text"]
    t0, t1 = text.addr, text.addr + text.size
    lo_seg = min(s.vaddr for s in img.segments)
    hi_seg = max(s.vaddr + s.memsz for s in img.segments)
    m, b = img.mem, img.base
    for a in range(b, b + len(m) - 3, 4):
        if t0 <= a < t1:
            continue
        v = struct.unpack_from("<I", m, a - b)[0]
        if t0 <= v < t1 and not v & 3:
            img.relocs[a] = (R_MIPS_32, v)
    LOAD_STORE_ADDI = {0x08, 0x09, 0x0D, 0x20, 0x21, 0x23, 0x24, 0x25, 0x28, 0x29, 0x2B, 0x31, 0x39}
    # code ranges: .text, plus .data (UFC 2010 keeps static constructors there; pairs found in plain data
    # are ignored later because analyze.py only uses those whose location is code)
    data = img.sections.get(".data")
    spans = [(t0, t1)] + ([(data.addr, data.addr + data.size)] if data else [])
    for a in (x for lo, hi in spans for x in range(lo, hi, 4)):
        t1 = next(hi for lo, hi in spans if lo <= a < hi)
        w = struct.unpack_from("<I", m, a - b)[0]
        if w >> 26 != 0x0F:  # lui
            continue
        rt, hi = (w >> 16) & 31, w & 0xFFFF
        for k in range(1, 12):
            c = a + 4 * k
            if c >= t1:
                break
            x = struct.unpack_from("<I", m, c - b)[0]
            op, rs, rt2 = x >> 26, (x >> 21) & 31, (x >> 16) & 31
            if op in LOAD_STORE_ADDI and rs == rt:
                imm = x & 0xFFFF if op == 0x0D else _sext16(x & 0xFFFF)
                full = ((hi << 16) + imm) & 0xFFFFFFFF
                if lo_seg <= full < hi_seg:
                    img.relocs[c] = (R_MIPS_LO16, full)
                if op in (0x08, 0x09, 0x0D, 0x20, 0x21, 0x23, 0x24, 0x25) and rt2 == rt:
                    break  # register redefined
                continue
            if (op == 0 and (x & 0x3F) in (0x08, 0x09)) or op in (0x02, 0x03):
                break  # control flow
            dest = (x >> 11) & 31 if op == 0 else rt2
            if dest == rt and op not in (0x28, 0x29, 0x2B, 0x39) and op not in range(0x04, 0x08):
                break  # register overwritten
