// SPDX-License-Identifier: MIT
// Runs the recompiler (recomp/*.py, tools/overlay_elf.py) under Pyodide: decrypted EBOOT + overlays -> C.
// In: { elf: Uint8Array, overlays: {name: Uint8Array} }   Out: progress messages, then { done, files }
importScripts("https://cdn.jsdelivr.net/pyodide/v0.28.3/full/pyodide.js");

const PY_FILES = ["recomp/__init__.py", "recomp/analyze.py", "recomp/elf.py", "recomp/emit.py", "recomp/mips.py", "recomp/vfpu_native.py",
                  "recomp/nids.json", "recomp/hooks.json", "tools/overlay_elf.py"];

self.onmessage = async ({ data }) => {
  try {
    const py = await loadPyodide();
    const fs = py.FS;
    fs.mkdirTree("/w/recomp"); fs.mkdirTree("/w/tools"); fs.mkdirTree("/w/gen"); fs.mkdirTree("/w/ov");
    for (const f of PY_FILES) fs.writeFile(`/w/${f}`, new Uint8Array(await (await fetch(`py/${f}`)).arrayBuffer()));
    fs.writeFile("/w/EBOOT.ELF", data.elf);
    py.runPython(`import sys; sys.path.insert(0, "/w")`);
    self.postMessage({ progress: "main" });
    for (const [name, bytes] of Object.entries(data.overlays)) fs.writeFile(`/w/ov/${name}`, bytes);
    py.runPython(`
import os, struct
from recomp import analyze, emit
for n in sorted(os.listdir("/w/ov")):  # overlays call into the main executable
    b = open("/w/ov/" + n, "rb").read()
    load, text = struct.unpack_from("<II", b, 8)[0], struct.unpack_from("<I", b, 12)[0]
    analyze.EXTERNAL_CODE.append((load + 0x40, b[0x40:0x40 + text]))
emit.PREFIX = ""
emit.generate("/w/EBOOT.ELF", "/w/gen")
analyze.EXTERNAL_CODE.clear()`);
    for (const [name, bytes] of Object.entries(data.overlays)) {
      const stem = name.replace(/\.bin$/i, "");
      self.postMessage({ progress: stem });
      fs.writeFile(`/w/ov/${name}`, bytes);
      py.runPython(`
import importlib.util
spec = importlib.util.spec_from_file_location("overlay_elf", "/w/tools/overlay_elf.py")
m = importlib.util.module_from_spec(spec); spec.loader.exec_module(m)
m.main("/w/EBOOT.ELF", "/w/ov/${name}", "/w/ov/${stem}.elf")
from recomp import emit
emit.PREFIX = "${stem.toLowerCase()}"
emit.generate("/w/ov/${stem}.elf", "/w/gen")
emit.PREFIX = ""`);
    }
    const files = {};
    for (const n of fs.readdir("/w/gen")) if (n.endsWith(".c") || n === "image.bin") files[n] = fs.readFile(`/w/gen/${n}`);
    self.postMessage({ done: true, files }, Object.values(files).map((f) => f.buffer));
  } catch (e) {
    self.postMessage({ error: String(e?.stack || e) });
  }
};
