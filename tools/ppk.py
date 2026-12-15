# SPDX-License-Identifier: MIT
"""Extractor de archivos .ppk de UFC Undisputed 2010 (PSP).

Formato observado:
  cabecera (0x14 bytes): version=1, tam_cabecera=0x14, num_entradas, ?, sectores_tabla
  tabla en 0x800: num_entradas x {u32 sector_inicio, u32 tamano, u32 hash_nombre}
  sector = 0x800 bytes. Los nombres no se guardan: solo su hash.
Uso: python -I ppk_extract.py <archivo.ppk> <carpeta_salida> [--list]
"""
import os
import struct
import sys

SECTOR = 0x800


def guess_ext(head: bytes) -> str:
    sigs = {
        b"MWo3": ".ovl", b"RIFF": ".riff", b"\x89PNG": ".png", b"PSMF": ".pmf",
        b"\x00PSF": ".sfo", b"\x7fELF": ".elf", b"MIG.": ".gim", b"PK\x03\x04": ".zip",
        b"\x1bLua": ".luac", b"VAGp": ".vag", b"SSCF": ".sscf",
    }
    for s, e in sigs.items():
        if head.startswith(s):
            return e
    if head[:4].isalnum() and all(32 <= c < 127 for c in head[:4]):
        return "." + head[:4].decode().strip().lower()
    return ".bin"


def extract(src, out, list_only=False):
    src, out = str(src), str(out)
    size = os.path.getsize(src)
    with open(src, "rb") as f:
        ver, hsz, count, unk, tsec = struct.unpack("<5I", f.read(0x14))
        f.seek(SECTOR)
        table = [struct.unpack_from("<3I", f.read(12)) for _ in range(count)]
        stats = {}
        bad = 0
        if not list_only:
            os.makedirs(out, exist_ok=True)
        for i, (sec, ln, h) in enumerate(table):
            off = sec * SECTOR
            if off + ln > size:
                bad += 1
                continue
            f.seek(off)
            head = f.read(min(ln, 16))
            ext = guess_ext(head)
            stats[ext] = stats.get(ext, 0) + 1
            if not list_only:
                f.seek(off)
                with open(os.path.join(out, f"{i:05d}_{h:08x}{ext}"), "wb") as o:
                    o.write(f.read(ln))
    print(f"{src}: v{ver} entradas={count} tabla={tsec} sectores, fuera de rango={bad}")
    for e, n in sorted(stats.items(), key=lambda x: -x[1])[:25]:
        print(f"  {e:10s} {n}")


if __name__ == "__main__":
    extract(sys.argv[1], sys.argv[2], "--list" in sys.argv)
