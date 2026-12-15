#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Undisputed10NX web installer.

Builds the UFC Undisputed 2010 (PSP) port for Nintendo Switch from the user's own ISO. This
repository contains nothing from the game: the ISO is read on this PC, the EBOOT is decrypted here,
recompiled to C here and compiled here. The result contains game code, so it is only for the console
of whoever owns the copy: do not share it.

The window is a page this PC serves to its own browser (127.0.0.1). Each stage is skipped if its
output already exists, so an interrupted run can be repeated without losing work.
"""
import hashlib
import http.server
import json
import os
import secrets
import shutil
import struct
import subprocess
import sys
import threading
import urllib.parse
import urllib.request
import webbrowser
import zipfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
HERE = ROOT / "installer"
WORK = ROOT / "work"
OUTPUT = ROOT / "output"
GAME = json.loads((HERE / "game.json").read_text(encoding="utf-8"))
SD_FOLDER = "switch/undisputednx"
SECTOR = 2048
UI_PORT = 47231
MAX_ISO_BYTES = 2 * 1024 * 1024 * 1024
FREE_BYTES_NEEDED = 4 * 1024 * 1024 * 1024

# Tools that are downloaded once and verified by SHA-256.
PSPDECRYPT_URL = "https://github.com/John-K/pspdecrypt/releases/download/1.0/pspdecrypt-1.0-windows.zip"
PSPDECRYPT_SHA256 = "b915e4ce30f4e0309c71b7044584a466be17a181f889f40bcc7f6fd82ba2d045"

STATE = {"step": "idle", "progress": 0, "log": [], "error": None, "done": False}
TOKEN = secrets.token_urlsafe(16)


def log(msg):
    STATE["log"].append(msg)
    print(msg, flush=True)
    WORK.mkdir(exist_ok=True)
    with open(WORK / "install.log", "a", encoding="utf-8") as f:
        f.write(msg + "\n")


def sha256_file(path, chunk=4 << 20):
    h = hashlib.sha256()
    with open(path, "rb") as f:
        while block := f.read(chunk):
            h.update(block)
    return h.hexdigest()


# --- Minimal ISO 9660: just enough to read a PSP UMD ---------------------------------------------

class Iso:
    def __init__(self, path):
        self.f = open(path, "rb")
        self.f.seek(16 * SECTOR)
        pvd = self.f.read(SECTOR)
        if pvd[1:6] != b"CD001":
            raise ValueError("not_iso")
        self.root = self._record(pvd[156:190])

    @staticmethod
    def _record(rec):
        lba, size = struct.unpack_from("<I", rec, 2)[0], struct.unpack_from("<I", rec, 10)[0]
        return lba, size, bool(rec[25] & 2)

    def _list(self, lba, size):
        self.f.seek(lba * SECTOR)
        data = self.f.read(size)
        out, i = {}, 0
        while i < len(data):
            n = data[i]
            if n == 0:
                i = (i // SECTOR + 1) * SECTOR
                continue
            rec = data[i:i + n]
            name = rec[33:33 + rec[32]].decode("ascii", "replace").split(";")[0]
            if name not in ("\x00", "\x01"):
                out[name.upper()] = self._record(rec)
            i += n
        return out

    def find(self, path):
        lba, size, _ = self.root
        entry = None
        for part in path.strip("/").upper().split("/"):
            entry = self._list(lba, size).get(part)
            if entry is None:
                raise FileNotFoundError(path)
            lba, size, _ = entry
        return entry

    def read(self, path):
        lba, size, _ = self.find(path)
        self.f.seek(lba * SECTOR)
        return self.f.read(size)

    def walk(self, path="", lba=None, size=None):
        if lba is None:
            lba, size, _ = self.root
        for name, (l, s, is_dir) in self._list(lba, size).items():
            full = f"{path}/{name}" if path else name
            if is_dir:
                yield from self.walk(full, l, s)
            else:
                yield full, l, s

    def extract(self, lba, size, dest):
        dest.parent.mkdir(parents=True, exist_ok=True)
        self.f.seek(lba * SECTOR)
        with open(dest, "wb") as o:
            left = size
            while left:
                block = self.f.read(min(left, 4 << 20))
                o.write(block)
                left -= len(block)


def disc_id(sfo):
    """Reads DISC_ID from a PARAM.SFO."""
    _, _, key_off, data_off, count = struct.unpack_from("<4sIIII", sfo, 0)
    for i in range(count):
        k_off, _, d_len, _, d_off = struct.unpack_from("<HHIII", sfo, 0x14 + i * 16)
        key = sfo[key_off + k_off:sfo.index(b"\0", key_off + k_off)].decode()
        if key == "DISC_ID":
            return sfo[data_off + d_off:data_off + d_off + d_len].rstrip(b"\0").decode()
    return None


# --- Stages ---------------------------------------------------------------------------------------

def step_check(iso_path):
    STATE["step"] = "check"
    if os.path.getsize(iso_path) > MAX_ISO_BYTES:
        raise ValueError("not_iso")
    if shutil.disk_usage(ROOT).free < FREE_BYTES_NEEDED:
        raise ValueError("disk")
    iso = Iso(iso_path)
    found = disc_id(iso.read("PSP_GAME/PARAM.SFO"))
    if found != GAME["disc_id"]:
        raise ValueError(f"wrong_game:{found}")
    eboot = iso.read("PSP_GAME/SYSDIR/EBOOT.BIN")
    if hashlib.sha256(eboot).hexdigest() != GAME["eboot_sha256"]:
        raise ValueError("wrong_version")
    log(f"ISO OK: {found}")
    return iso


def step_extract(iso):
    STATE["step"] = "extract"
    dest = WORK / "disc"
    if (dest / ".done").exists():
        return
    files = list(iso.walk())
    for n, (path, lba, size) in enumerate(files, 1):
        iso.extract(lba, size, dest / path)
        STATE["progress"] = n * 100 // len(files)
    (dest / ".done").touch()
    log(f"Extracted {len(files)} files from the disc")


def fetch(url, sha, dest):
    if dest.exists() and sha256_file(dest) == sha:
        return dest
    dest.parent.mkdir(parents=True, exist_ok=True)
    log(f"Downloading {url}")
    urllib.request.urlretrieve(url, dest)
    if sha256_file(dest) != sha:
        dest.unlink()
        raise ValueError("download")
    return dest


def step_decrypt():
    STATE["step"] = "decrypt"
    elf = WORK / "EBOOT.ELF"
    if elf.exists() and sha256_file(elf) == GAME["elf_sha256"]:
        return elf
    tools = WORK / "tools"
    z = fetch(PSPDECRYPT_URL, PSPDECRYPT_SHA256, tools / "pspdecrypt.zip")
    with zipfile.ZipFile(z) as zf:
        zf.extractall(tools / "pspdecrypt")
    exe = next((tools / "pspdecrypt").rglob("pspdecrypt.exe"))
    subprocess.run([str(exe), str(WORK / "disc/PSP_GAME/SYSDIR/EBOOT.BIN"), "-o", str(elf)], check=True)
    if sha256_file(elf) != GAME["elf_sha256"]:
        raise ValueError("wrong_version")
    log("EBOOT decrypted")
    return elf


def step_unpack():
    STATE["step"] = "unpack"
    sys.path.insert(0, str(ROOT / "tools"))
    import ppk  # noqa: E402  (tools/ppk.py)
    for name in GAME["archives"]:
        out = WORK / "data" / Path(name).stem
        if (out / ".done").exists():
            continue
        ppk.extract(WORK / "disc/PSP_GAME/USRDIR/DAT" / name, out)
        (out / ".done").touch()
        log(f"Unpacked {name}")


def step_recompile(elf):
    STATE["step"] = "recompile"
    gen = WORK / "gen"
    if (gen / ".done").exists():
        return
    ovdir = WORK / "disc/PSP_GAME/USRDIR/DAT/overlay"
    callers = ",".join(str(ovdir / n) for n in GAME["overlays"] if (ovdir / n).stat().st_size > 0x80)
    subprocess.run([sys.executable, "-m", "recomp.emit", str(elf), str(gen), f"--callers={callers}"], cwd=ROOT,
                   check=True)
    for name in GAME["overlays"]:
        ov = WORK / "disc/PSP_GAME/USRDIR/DAT/overlay" / name
        if ov.stat().st_size <= 0x80:  # GameCore / MenuCore: header only, no code
            continue
        ov_elf = WORK / "overlays" / (ov.stem + ".elf")
        ov_elf.parent.mkdir(exist_ok=True)
        subprocess.run([sys.executable, "-I", str(ROOT / "tools/overlay_elf.py"), str(elf), str(ov), str(ov_elf)],
                       check=True)
        subprocess.run([sys.executable, "-m", "recomp.emit", str(ov_elf), str(gen), ov.stem.lower()],
                       cwd=ROOT, check=True)
    (gen / ".done").touch()
    log("Game code translated to C")


def step_build():
    STATE["step"] = "build"
    build = WORK / "build"
    nro = build / "undisputednx.nro"
    if not nro.exists():
        bash = Path(os.environ.get("DEVKITPRO_MSYS", r"C:\devkitPro\msys2")) / "usr/bin/bash.exe"
        if not bash.exists():
            raise ValueError("devkitpro")
        to_posix = lambda p: "/" + p.drive[0].lower() + p.as_posix()[2:]
        subprocess.run([str(bash), "-lc", f"sh '{to_posix(ROOT / 'nx/build.sh')}' '{to_posix(WORK / 'gen')}' "
                        f"'{to_posix(build)}'"], check=True)
    dest = OUTPUT / SD_FOLDER
    dest.mkdir(parents=True, exist_ok=True)
    shutil.copy2(nro, dest / "undisputednx.nro")
    shutil.copy2(WORK / "gen" / "image.bin", dest / "image.bin")
    log("undisputednx.nro built")


def step_package(iso_path):
    STATE["step"] = "package"
    dest = OUTPUT / SD_FOLDER
    dest.mkdir(parents=True, exist_ok=True)
    shutil.copy2(HERE / "config.txt", dest / "config.txt")
    log(f"Done: copy {OUTPUT / 'switch'} to the root of your microSD card and put your ISO at {SD_FOLDER}/game.iso")


def run(iso_path):
    try:
        iso = step_check(iso_path)
        step_extract(iso)
        elf = step_decrypt()
        step_unpack()
        step_recompile(elf)
        step_build()
        step_package(iso_path)
        STATE["done"] = True
    except Exception as e:  # the error is shown on the page
        STATE["error"] = str(e)
        log(f"ERROR in {STATE['step']}: {e!r}")


# --- Local server ---------------------------------------------------------------------------------

class Handler(http.server.BaseHTTPRequestHandler):
    def log_message(self, *a):
        pass

    def _send(self, code, body, ctype="application/json"):
        self.send_response(code)
        self.send_header("Content-Type", ctype)
        self.end_headers()
        self.wfile.write(body if isinstance(body, bytes) else body.encode())

    def do_GET(self):
        u = urllib.parse.urlparse(self.path)
        if u.path == "/":
            html = (HERE / "ui.html").read_text(encoding="utf-8").replace("{{TOKEN}}", TOKEN)
            return self._send(200, html, "text/html; charset=utf-8")
        if u.path == "/state":
            return self._send(200, json.dumps(STATE))
        self._send(404, "{}")

    def do_POST(self):
        u = urllib.parse.urlparse(self.path)
        q = urllib.parse.parse_qs(u.query)
        if q.get("t", [""])[0] != TOKEN:
            return self._send(403, "{}")
        if u.path == "/start":
            body = json.loads(self.rfile.read(int(self.headers["Content-Length"])))
            iso = Path(body["iso"])
            if not iso.is_file():
                return self._send(400, json.dumps({"error": "receive"}))
            threading.Thread(target=run, args=(iso,), daemon=True).start()
            return self._send(200, "{}")
        self._send(404, "{}")


def main():
    if len(sys.argv) > 1:  # console mode: install.py <path to the ISO>
        run(Path(sys.argv[1]))
        sys.exit(0 if STATE["done"] else 1)
    srv = http.server.ThreadingHTTPServer(("127.0.0.1", UI_PORT), Handler)
    url = f"http://127.0.0.1:{UI_PORT}/"
    print(f"Installer open at {url}")
    webbrowser.open(url)
    srv.serve_forever()


if __name__ == "__main__":
    main()
