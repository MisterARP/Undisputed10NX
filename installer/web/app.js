// SPDX-License-Identifier: MIT
// Undisputed10NX web installer: builds the Switch port from the player's own ISO, entirely in this browser.
import { Iso, discId, sha256hex } from "./iso.js";
import { downloadZip } from "https://cdn.jsdelivr.net/npm/client-zip@2.6.0/+esm";

const GAME = await (await fetch("game.json")).json();
const $ = (id) => document.getElementById(id);
const CFLAGS = ["-O2", "-fPIE", "-ffunction-sections", "-fdata-sections", "-fwrapv", "-fno-strict-aliasing",
  "-fsigned-char", "-ffp-contract=off", "-mcpu=cortex-a57+crypto", "-D__SWITCH__", "-w",
  "-nostdinc", "-isystem", "/usr/include", "-isystem", "/usr/clang-include", "-I", "/usr/include"];
// same order as the local build (CMakeLists.txt, pkg-config --static for switch-ffmpeg, SDL2 and Mesa)
const LIBS = ["libundisputednx_runtime.a", "libat3.a", "libimgui.a", "libavcodec.a", "libdav1d.a", "libz.a",
  "libswresample.a", "libavutil.a", "libSDL2.a", "libEGL.a", "libGLESv2.a", "libglapi.a", "libdrm_nouveau.a",
  "libnx.a", "libstdc++.a", "libm.a", "libc.a", "libsysbase.a", "libgcc.a"];

function step(name, state, detail = "") {
  const li = document.querySelector(`li[data-s="${name}"]`);
  if (li) { li.className = state; li.querySelector("small").textContent = detail; }
}
function fail(msg) { $("msg").textContent = msg; $("msg").className = "err"; $("go").disabled = false; }

// a pool of tool workers, one per core
class Pool {
  constructor(n) { this.workers = Array.from({ length: n }, () => new Worker("tool-worker.js", { type: "module" })); this.seq = 0; }
  run(job) {
    return new Promise((resolve) => {
      const w = this.workers[this.seq++ % this.workers.length];
      const id = this.seq;
      const on = ({ data }) => { if (data.id !== id) return; w.removeEventListener("message", on); resolve(data); };
      w.addEventListener("message", on);
      w.postMessage({ ...job, id });
    });
  }
  async map(jobs, onDone) {
    const results = new Array(jobs.length);
    let next = 0, done = 0;
    const lane = async (w) => {
      while (next < jobs.length) {
        const k = next++;
        results[k] = await new Promise((resolve) => {
          const id = ++this.seq;
          const on = ({ data }) => { if (data.id !== id) return; w.removeEventListener("message", on); resolve(data); };
          w.addEventListener("message", on);
          w.postMessage({ ...jobs[k], id });
        });
        onDone(++done, jobs.length, results[k]);
      }
    };
    await Promise.all(this.workers.map(lane));
    return results;
  }
}

async function build(file) {
  $("go").disabled = true;
  $("msg").textContent = "";
  // 1. check the disc
  step("check", "now");
  const iso = await Iso.open(file).catch(() => null);
  if (!iso) return fail("This file is not a PSP disc image.");
  const id = discId(await iso.read("PSP_GAME/PARAM.SFO"));
  if (id !== GAME.disc_id) return fail(`This disc is ${id}. The port needs ${GAME.disc_id} (UFC Undisputed 2010, Europe).`);
  const eboot = await iso.read("PSP_GAME/SYSDIR/EBOOT.BIN");
  if (await sha256hex(eboot) !== GAME.eboot_sha256) return fail("Your copy does not match the supported version (ULES01410 v1.00).");
  step("check", "ok", id);

  const pool = new Pool(Math.max(1, Math.min(navigator.hardwareConcurrency || 4, 12)));

  // 2. decrypt
  step("decrypt", "now");
  const dec = await pool.run({ wasm: "tools/prxdecrypt.wasm", args: ["prxdecrypt", "/EBOOT.BIN", "/EBOOT.ELF"],
    files: { "EBOOT.BIN": eboot }, want: ["EBOOT.ELF"] });
  const elf = dec.files["EBOOT.ELF"];
  if (!elf || await sha256hex(elf) !== GAME.elf_sha256) return fail("Could not decrypt the executable. " + dec.log);
  step("decrypt", "ok");

  // 3. MIPS -> C
  step("recompile", "now");
  const overlays = {};
  for (const name of GAME.overlays) {
    const b = await iso.read(`PSP_GAME/USRDIR/DAT/overlay/${name}`);
    if (b.length > 0x80) overlays[name] = b;
  }
  const gen = await new Promise((resolve, reject) => {
    const w = new Worker("recomp-worker.js");
    w.onmessage = ({ data }) => {
      if (data.progress) step("recompile", "now", data.progress);
      if (data.error) reject(new Error(data.error));
      if (data.done) { w.terminate(); resolve(data.files); }
    };
    w.postMessage({ elf, overlays });
  }).catch((e) => fail("Translation to C failed: " + e.message));
  if (!gen) return;
  const sources = Object.keys(gen).filter((n) => n.endsWith(".c"));
  step("recompile", "ok", `${sources.length} files`);

  // 4. C -> AArch64 objects
  step("compile", "now", `0/${sources.length}`);
  const t0 = performance.now();
  const objs = await pool.map(sources.map((src) => ({
    wasm: "tc/llvm.wasm",
    args: ["clang", "--target=aarch64-none-elf", ...CFLAGS, "-c", `/src/${src}`, "-o", `/out/${src}.o`],
    files: { [`src/${src}`]: gen[src] },
    mounts: { "usr/include": "bundle/include.tar", "usr/clang-include": "tc/include.tar" },
    want: [`out/${src}.o`],
  })), (n, total) => step("compile", "now", `${n}/${total} · ${Math.round((performance.now() - t0) / 1000)} s`));
  const bad = objs.find((r) => r.code !== 0);
  if (bad) return fail("Compilation failed: " + bad.log.slice(0, 2000));
  step("compile", "ok", `${Math.round((performance.now() - t0) / 1000)} s`);

  // 5. link with the prebuilt runtime
  step("link", "now");
  const files = {};
  objs.forEach((r) => Object.assign(files, r.files));
  const L = (f) => `/lib/${f}`;
  const link = await pool.run({
    wasm: "tc/llvm.wasm",
    args: ["ld.lld", "-T", L("switch.ld"), "-pie", "--no-dynamic-linker", "--spare-dynamic-tags=0", "--gc-sections",
      "-z", "text", "-z", "now", "-z", "nodynamic-undefined-weak", "-z", "pack-relative-relocs", "--build-id=sha1",
      "-o", "/undisputednx.elf", L("crti.o"), L("crtbegin.o"), ...Object.keys(files).map((p) => `/${p}`),
      "--require-defined=main", "--start-group", ...LIBS.map(L), "--end-group", L("crtend.o"), L("crtn.o")],
    files,
    mounts: { lib: "bundle/lib.tar" },
    want: ["undisputednx.elf"],
  });
  if (link.code !== 0) return fail("Linking failed: " + link.log.slice(0, 2000));
  step("link", "ok");

  // 6. ELF -> NRO
  const nacp = new Uint8Array(await (await fetch("bundle/undisputednx.nacp")).arrayBuffer());
  const nro = await pool.run({ wasm: "tools/elf2nro.wasm",
    args: ["elf2nro", "/undisputednx.elf", "/undisputednx.nro", "--nacp=/undisputednx.nacp"],
    files: { "undisputednx.elf": link.files["undisputednx.elf"], "undisputednx.nacp": nacp }, want: ["undisputednx.nro"] });
  if (!nro.files["undisputednx.nro"]) return fail("Creating the .nro failed: " + nro.log);
  step("link", "ok", "undisputednx.nro");

  // 7. the SD card folder, as a zip streamed to disk
  step("package", "now");
  const dir = "switch/undisputednx/";
  const config = await (await fetch("config.txt")).text();
  const entries = [
    { name: dir + "undisputednx.nro", input: nro.files["undisputednx.nro"] },
    { name: dir + "image.bin", input: gen["image.bin"] },
    { name: dir + "config.txt", input: config },
    { name: dir + "ms0/PSP/SAVEDATA/", input: "" },
    { name: dir + "logs/", input: "" },
    { name: dir + "game.iso", input: file },
  ];
  const zip = downloadZip(entries);
  if (window.showSaveFilePicker) {
    const h = await showSaveFilePicker({ suggestedName: "Undisputed10NX.zip" });
    await zip.body.pipeTo(await h.createWritable());
  } else {
    const a = document.createElement("a");
    a.href = URL.createObjectURL(await zip.blob());
    a.download = "Undisputed10NX.zip";
    a.click();
  }
  step("package", "ok");
  $("msg").textContent = "Done! Unzip Undisputed10NX.zip to the root of your microSD card.";
}

$("go").onclick = () => {
  const f = $("iso").files[0];
  if (f) build(f).catch((e) => fail(String(e)));
};
