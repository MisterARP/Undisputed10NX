// SPDX-License-Identifier: MIT
// Minimal ISO 9660 reader over a File/Blob: enough for a PSP UMD image. Reads only what it needs.
const SECTOR = 2048;

async function bytes(file, off, len) {
  return new Uint8Array(await file.slice(off, off + len).arrayBuffer());
}

function record(b, o) {
  const dv = new DataView(b.buffer, b.byteOffset + o);
  return { lba: dv.getUint32(2, true), size: dv.getUint32(10, true), dir: (b[o + 25] & 2) !== 0 };
}

export class Iso {
  static async open(file) {
    const pvd = await bytes(file, 16 * SECTOR, SECTOR);
    if (String.fromCharCode(...pvd.subarray(1, 6)) !== "CD001") throw new Error("not_iso");
    const iso = new Iso();
    iso.file = file;
    iso.root = record(pvd, 156);
    return iso;
  }

  async list(dir) {
    const data = await bytes(this.file, dir.lba * SECTOR, dir.size);
    const out = new Map();
    for (let i = 0; i < data.length;) {
      const n = data[i];
      if (n === 0) { i = (Math.floor(i / SECTOR) + 1) * SECTOR; continue; }
      const len = data[i + 32];
      const name = String.fromCharCode(...data.subarray(i + 33, i + 33 + len)).split(";")[0];
      if (len > 1 || data[i + 33] > 1) out.set(name.toUpperCase(), record(data, i));
      i += n;
    }
    return out;
  }

  async find(path) {
    let e = this.root;
    for (const part of path.toUpperCase().split("/").filter(Boolean)) {
      e = (await this.list(e)).get(part);
      if (!e) throw new Error(`missing ${path}`);
    }
    return e;
  }

  async read(path) {
    const e = await this.find(path);
    return bytes(this.file, e.lba * SECTOR, e.size);
  }
}

// DISC_ID from a PARAM.SFO
export function discId(sfo) {
  const dv = new DataView(sfo.buffer, sfo.byteOffset);
  const keyOff = dv.getUint32(8, true), dataOff = dv.getUint32(12, true), count = dv.getUint32(16, true);
  const cstr = (o) => { let s = ""; while (sfo[o]) s += String.fromCharCode(sfo[o++]); return s; };
  for (let i = 0; i < count; i++) {
    const e = 0x14 + i * 16;
    if (cstr(keyOff + dv.getUint16(e, true)) === "DISC_ID") return cstr(dataOff + dv.getUint32(e + 12, true));
  }
  return null;
}

export async function sha256hex(buf) {
  const h = new Uint8Array(await crypto.subtle.digest("SHA-256", buf));
  return [...h].map((b) => b.toString(16).padStart(2, "0")).join("");
}
