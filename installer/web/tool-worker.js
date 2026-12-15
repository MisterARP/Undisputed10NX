// SPDX-License-Identifier: MIT
// Runs one WASI program (clang/lld multicall, prxdecrypt, elf2nro) on an in-memory file system.
// Message in:  { id, wasm: url, args: [...], files: {path: Uint8Array}, mounts: {dir: url-of-tar}, want: [paths] }
// Message out: { id, code, files: {path: Uint8Array}, log }
import { WASI, File, Directory, OpenFile, ConsoleStdout, PreopenDirectory } from
  "https://cdn.jsdelivr.net/npm/@bjorn3/browser_wasi_shim@0.4.2/+esm";

const modules = new Map();  // url -> WebAssembly.Module, compiled once per worker
const tars = new Map();     // url -> Map(path -> Uint8Array)

async function module(url) {
  if (!modules.has(url)) modules.set(url, await WebAssembly.compileStreaming(fetch(url)));
  return modules.get(url);
}

// ustar reader (the bundle's header/library archives)
async function tar(url) {
  if (tars.has(url)) return tars.get(url);
  const b = new Uint8Array(await (await fetch(url)).arrayBuffer());
  const out = new Map();
  const str = (o, n) => { let s = ""; for (let i = o; i < o + n && b[i]; i++) s += String.fromCharCode(b[i]); return s; };
  for (let o = 0; o + 512 <= b.length;) {
    const name = str(o + 345, 155) ? `${str(o + 345, 155)}/${str(o, 100)}` : str(o, 100);
    if (!name) break;
    const size = parseInt(str(o + 124, 12).trim() || "0", 8);
    const type = String.fromCharCode(b[o + 156] || 48);
    if (type === "0" || type === "\0") out.set(name.replace(/^\.\//, ""), b.subarray(o + 512, o + 512 + size));
    o += 512 + Math.ceil(size / 512) * 512;
  }
  tars.set(url, out);
  return out;
}

// Build a nested Directory tree from flat {path: bytes}
function tree(entries) {
  const root = new Map();
  for (const [path, data] of entries) {
    const parts = path.split("/").filter(Boolean);
    let dir = root;
    for (const p of parts.slice(0, -1)) {
      if (!dir.has(p)) dir.set(p, new Directory(new Map()));
      dir = dir.get(p).contents;
    }
    dir.set(parts.at(-1), new File(data, { readonly: false }));
  }
  return root;
}

function collect(dir, prefix, out) {
  for (const [name, node] of dir) {
    const p = prefix ? `${prefix}/${name}` : name;
    if (node instanceof Directory) collect(node.contents, p, out);
    else out[p] = node.data;
  }
}

self.onmessage = async ({ data: job }) => {
  let log = "";
  const sink = (s) => { log += s + "\n"; };
  try {
    const entries = new Map(Object.entries(job.files || {}));
    for (const [dir, url] of Object.entries(job.mounts || {}))
      for (const [p, d] of await tar(url)) entries.set(`${dir}/${p}`, d);
    const root = new PreopenDirectory("/", tree(entries));
    const wasi = new WASI(job.args, ["PWD=/"], [
      new OpenFile(new File([])),
      ConsoleStdout.lineBuffered(sink),
      ConsoleStdout.lineBuffered(sink),
      root,
    ]);
    const inst = await WebAssembly.instantiate(await module(job.wasm), { wasi_snapshot_preview1: wasi.wasiImport });
    let code = 0;
    try { code = wasi.start(inst); } catch (e) { if (typeof e?.code === "number") code = e.code; else throw e; }
    const all = {};
    collect(root.dir.contents, "", all);
    const files = {};
    for (const p of job.want || []) if (all[p]) files[p] = all[p];
    self.postMessage({ id: job.id, code, files, log }, Object.values(files).map((f) => f.buffer));
  } catch (e) {
    self.postMessage({ id: job.id, code: -1, files: {}, log: log + String(e?.stack || e) });
  }
};
