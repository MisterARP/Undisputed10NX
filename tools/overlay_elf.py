# SPDX-License-Identifier: MIT
"""Wrap a UFC Undisputed 2010 MWo3 overlay as an ET_EXEC ELF that recomp/ can analyze.

The PSP game loads the whole overlay file (0x40-byte header included) at its load address and
clears bss after it. The ELF built here maps the main executable plus the overlay, and exposes only
the overlay's code as .text, so the recompiler emits just the overlay functions; calls into the main
executable go through the runtime's address dispatch. Its .lib.stub is the main executable's.

  python -I tools/overlay_elf.py <EBOOT.ELF> <overlay.bin> <out.elf>
"""
import struct
import sys

HDR = 0x40


def parse_overlay(data):
    magic, ov_id, load, text, dat, bss, ctor, dtor = struct.unpack_from("<4s7I", data)
    if magic != b"MWo3":
        raise ValueError("not an MWo3 overlay")
    name = data[0x20:HDR].split(b"\0")[0].decode()
    return dict(id=ov_id, load=load, text=text, data=dat, bss=bss, ctor=ctor, dtor=dtor, name=name)


def main(main_elf, ov_path, out):
    d = open(main_elf, "rb").read()
    ov = open(ov_path, "rb").read()
    h = parse_overlay(ov)
    phoff, shoff = struct.unpack_from("<II", d, 0x1C)
    phnum, = struct.unpack_from("<H", d, 0x2C)
    shnum, shstrndx = struct.unpack_from("<HH", d, 0x30)
    loads = [struct.unpack_from("<8I", d, phoff + 32 * i) for i in range(phnum)]
    loads = [p for p in loads if p[0] == 1]
    raw = [struct.unpack_from("<10I", d, shoff + 40 * i) for i in range(shnum)]
    strtab = raw[shstrndx][4]
    secname = lambda r: d[strtab + r[0]:d.index(b"\0", strtab + r[0])].decode()
    stub = next(r for r in raw if secname(r) == ".lib.stub")

    blobs, phdrs = [], []
    off = 0x1000
    for p in loads:  # main executable
        blobs.append((off, d[p[1]:p[1] + p[4]]))
        phdrs.append((1, off, p[2], p[2], p[4], p[5], 7, 16))
        off += (p[4] + 0xFFF) & ~0xFFF
    # the overlay; the main image's bss is truncated where the overlay begins
    phdrs[-1] = (*phdrs[-1][:5], min(phdrs[-1][5], h["load"] - phdrs[-1][2]), 7, 16)
    blobs.append((off, ov))
    phdrs.append((1, off, h["load"], h["load"], len(ov), len(ov) + h["bss"], 7, 16))
    off += len(ov)

    names = b"\0.text\0.lib.stub\0.shstrtab\0.data\0.ctors\0"
    sh_off = (off + len(names) + 3) & ~3
    sections = [
        (0, 0, 0, 0, 0, 0, 0, 0, 0, 0),
        (1, 1, 6, h["load"] + HDR, phdrs[-1][1] + HDR, h["text"], 0, 0, 4, 0),
        (7, 1, 2, stub[3], stub[4] - loads[0][1] + phdrs[0][1], stub[5], 0, 0, 4, 0),
        (17, 3, 0, 0, off, len(names), 0, 0, 1, 0),
        # the data part: static constructors live here, listed by the header's constructor table
        (27, 1, 3, h["load"] + HDR + h["text"], phdrs[-1][1] + HDR + h["text"], h["data"], 0, 0, 4, 0),
        (33, 1, 3, h["ctor"], phdrs[-1][1] + h["ctor"] - h["load"], h["dtor"] - h["ctor"], 0, 0, 4, 0),
    ]
    entry = h["load"] + HDR  # ctor/dtor point at tables in the data part, not at code
    ehdr = bytearray(52)
    ehdr[:16] = b"\x7fELF\x01\x01\x01" + bytes(9)
    struct.pack_into("<HHIIIIIHHHHHH", ehdr, 16, 2, 8, 1, entry, 52, sh_off, 0,
                     52, 32, len(phdrs), 40, len(sections), 3)
    img = bytearray(sh_off + 40 * len(sections))
    img[:52] = ehdr
    for k, ph in enumerate(phdrs):
        struct.pack_into("<8I", img, 52 + 32 * k, *ph)
    for o, b in blobs:
        img[o:o + len(b)] = b
    img[off:off + len(names)] = names
    for k, s in enumerate(sections):
        struct.pack_into("<10I", img, sh_off + 40 * k, *s)
    open(out, "wb").write(img)
    print(f"{h['name']}: id {h['id']} load {h['load']:#010x} text {h['text']:#x} data {h['data']:#x} bss {h['bss']:#x}")


if __name__ == "__main__":
    main(*sys.argv[1:4])
