// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Leo Kuroshita (@kurogedelic), Hügelton Instruments
// Local, complete musical archives. Requests name whitelisted objects, never flash addresses.
// 8: the FM6 patch bank of 1.0..1.0.2 (listed empty since 1.0.3: a restore of an older archive's bank moves its patches
// into the user presets restored before it); 9: the user presets' FM6 patches (1.0.3)
export const BACKUP_IDS = [0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 32, 33, 34];
const BACKUP_IDS_V2 = BACKUP_IDS.filter((id) => id !== 9);              // 1.0..1.0.2, and their archives
const BACKUP_IDS_V1 = BACKUP_IDS_V2.filter((id) => id !== 8);           // firmware before FM6, and its archives
// Hyperlands (Dec 16): its 32 songs follow, ids 40..71 (slots U01..U32: each song's record as the FM-1 stores it)
export const SONG_ID0 = 40, SONG_SLOTS = 32;
const BACKUP_IDS_HL = [...BACKUP_IDS, ...Array.from({ length: SONG_SLOTS }, (_, i) => SONG_ID0 + i)];
const isSample = (id) => id >= 32 && id < SONG_ID0;
const idsOf = (n) => [BACKUP_IDS_HL, BACKUP_IDS, BACKUP_IDS_V2, BACKUP_IDS_V1].find((ids) => ids.length === n) || null;
export const BACKUP_CMD = { LIST: 65, GET: 66, PUT: 67 };
const BACKUP_CHUNK = 256;
export const bkU32 = (n) => Array.from({ length: 5 }, (_, i) => (n >>> (i * 7)) & (i === 4 ? 15 : 127));
export const bkR32 = (a, off = 0) => {
  if (a.length < off + 5 || a[off + 4] > 15) throw new Error("Invalid archive number");
  return (a[off] | a[off + 1] << 7 | a[off + 2] << 14 | a[off + 3] << 21 | a[off + 4] << 28) >>> 0;
};
export function bkPack(bytes) {
  const a = [];
  for (let off = 0; off < bytes.length; off += 7) {
    const chunk = bytes.subarray(off, off + 7);
    a.push(chunk.reduce((m, b, i) => m | (b >>> 7) << i, 0), ...chunk.map((b) => b & 127));
  }
  return a;
}
export function bkUnpack(a, size) {
  const out = new Uint8Array(size); let i = 0, j = 0;
  while (j < size) {
    const n = Math.min(7, size - j), mask = a[i++];
    if (mask == null || mask >>> n) throw new Error("Invalid archive bytes");
    for (let k = 0; k < n; k++) {
      if (a[i] == null || a[i] > 127) throw new Error("Short archive chunk");
      out[j++] = a[i++] | (mask >>> k & 1) << 7;
    }
  }
  if (i !== a.length) throw new Error("Trailing archive bytes");
  return out;
}
export function bkCrc(bytes) {
  let c = 0xffffffff;
  for (const b of bytes) {
    c ^= b;
    for (let k = 0; k < 8; k++) c = c >>> 1 ^ (c & 1 ? 0xedb88320 : 0);
  }
  return (~c) >>> 0;
}
function bkCheck(rc) {
  if (rc) throw new Error(({ 1: "Invalid archive object", 2: "Archive data failed validation", 3: "Stop playback first", 4: "Flash write failed", 5: "Start a fresh backup" })[rc] || `Archive error ${rc}`);
}
export function bkManifest(a) {
  if (a[0] !== 1) throw new Error("Unsupported archive protocol");
  bkCheck(a[1]);
  const ids = idsOf(a[2]);
  if (!ids || a.length !== 3 + a[2] * 11) throw new Error("Incomplete archive manifest");
  return ids.map((id, i) => {
    const p = 3 + i * 11;
    if (a[p] !== id) throw new Error("Unexpected archive object");
    const size = bkR32(a, p + 1), crc = bkR32(a, p + 6);
    if (size > (id >= 32 ? 81920 : 3840) || (!size && crc)) throw new Error("Archive object too large");
    return { id, size, crc };
  });
}
const bkBase64 = (bytes) => { let s = ""; for (const b of bytes) s += String.fromCharCode(b); return btoa(s); };
export function readBackup(file) {
  if (typeof file === "string") file = JSON.parse(file);
  const ids = file && Array.isArray(file.objects) ? idsOf(file.objects.length) : null;
  if (!file || file.format !== "felucca-backup" || file.version !== 1 || !ids)
    throw new Error("Not a complete Felucca backup");
  const objects = file.objects.map((o, i) => {
    if (!o || o.id !== ids[i] || !Number.isInteger(o.size) || o.size < 0 || o.size > (o.id >= 32 ? 81920 : 3840) ||
        !Number.isInteger(o.crc) || o.crc < 0 || o.crc > 0xffffffff || typeof o.data !== "string" ||
        o.data.length !== 4 * Math.ceil(o.size / 3) || !/^(?:[A-Za-z0-9+/]{4})*(?:[A-Za-z0-9+/]{2}==|[A-Za-z0-9+/]{3}=)?$/.test(o.data))
      throw new Error("Invalid backup object");
    const bytes = Uint8Array.from(atob(o.data), (c) => c.charCodeAt(0));
    if (bytes.length !== o.size || bkCrc(bytes) !== o.crc) throw new Error("Backup checksum mismatch");
    if (isSample(o.id) && o.size) {
      if (o.size < 512) throw new Error("Short sample backup");
      const view = new DataView(bytes.buffer), length = view.getUint32(16, true), count = bytes[6];
      if (view.getUint32(0, true) !== 0x504d5346 || view.getUint16(4, true) !== 1 || !count || count > 16 ||
          length !== o.size - 512 || bkCrc(bytes.subarray(512)) !== view.getUint32(20, true)) throw new Error("Invalid sample backup");
      for (let z = 0; z < count; z++) {
        const off = 32 + z * 28, start = view.getUint32(off,true), n = view.getUint32(off+4,true),
          ls = view.getUint32(off+8,true), le = view.getUint32(off+12,true), rate = view.getUint32(off+16,true);
        if (!n || start > length || Math.ceil(n/2) > length - start || n > 163840 || ls > le || le >= n ||
            !rate || rate > 262144 || bytes[off+24] > 88 || bytes[off+25] > bytes[off+26]) throw new Error("Invalid sample zone");
      }
    }
    return { ...o, bytes };
  });
  // (Hyperlands: a song longer than Felucca's 4 bars has no runtime object: the songs, ids 40..71, carry the music)
  if ((!objects[0].size && ids !== BACKUP_IDS_HL) || !objects[1].size) throw new Error("Backup is missing the current music or settings");
  return { ...file, objects };
}
export async function captureBackup(request, firmware, onProgress = () => {}) {
  const manifest = bkManifest(await request([BACKUP_CMD.LIST, []], { timeout: 3000, retries: 0 }));
  const objects = [], total = manifest.reduce((n, o) => n + o.size, 0); let done = 0;
  for (const o of manifest) {
    const bytes = new Uint8Array(o.size);
    for (let off = 0; off < o.size; off += BACKUP_CHUNK) {
      const size = Math.min(BACKUP_CHUNK, o.size - off);
      const a = await request([BACKUP_CMD.GET, [o.id, ...bkU32(off), size & 127, size >>> 7]], { timeout: 1000, retries: 1 });
      bkCheck(a[1]);
      if (a[0] !== o.id || bkR32(a, 2) !== off || (a[7] | a[8] << 7) !== size) throw new Error("Unexpected backup reply");
      bytes.set(bkUnpack(a.slice(9), size), off);
      done += size; onProgress(done, total);
    }
    if (bkCrc(bytes) !== o.crc) throw new Error("The device changed during backup. Try again while stopped.");
    objects.push({ ...o, data: bkBase64(bytes) });
  }
  const file = { format: "felucca-backup", version: 1, firmware, created: new Date().toISOString(), objects };
  readBackup(file); return file;
}
export async function restoreBackup(request, file, onProgress = () => {}) {
  const archive = readBackup(file); // Validate every byte before the first destructive request.
  const total = archive.objects.reduce((n, o) => n + o.size, 0); let done = 0;
  const ask = async (r, o = {}) => request(r, { timeout: 4000, retries: 0, ...o });
  const put = async (args) => { const a = await ask([BACKUP_CMD.PUT, args]); bkCheck(a[2]); return a; };
  // Restore live music last. Other objects commit individually; a disconnect can leave a partial restore.
  for (const o of [...archive.objects.slice(2), archive.objects[1], archive.objects[0]]) {
    if (o.id === 0 && !o.size) continue;   // (Hyperlands: no runtime object in the archive)
    if (isSample(o.id)) {
      const slot = o.id - 32;
      const check = (a) => { if (a[0] !== slot) throw new Error("Unexpected sample reply"); bkCheck(a.at(-1)); };
      if (!o.size) check(await ask([14, [slot]]));
      else {
        if (o.size < 512) throw new Error("Short sample backup");
        check(await ask([11, [slot]]));
        for (let off = 512; off < o.size; off += BACKUP_CHUNK) {
          const chunk = o.bytes.subarray(off, off + BACKUP_CHUNK);
          check(await ask([12, [slot, off & 127, off >>> 7 & 127, off >>> 14 & 127, ...bkPack(chunk)]]));
          done += chunk.length; onProgress(done, total);
        }
        check(await ask([13, [slot, ...bkPack(o.bytes.subarray(0, 480))]]));
        done += 512; onProgress(done, total);
      }
    } else {
      if (o.id === 9) {                    // firmware before 1.0.3 does not take id 9 (rc 1 at begin, nothing written): skip it
        const a = await ask([BACKUP_CMD.PUT, [0, o.id, ...bkU32(o.size), ...bkU32(o.crc)]]);
        if (a[2] === 1) { done += o.size; onProgress(done, total); continue; }
        bkCheck(a[2]);
      } else await put([0, o.id, ...bkU32(o.size), ...bkU32(o.crc)]);
      try {
        for (let off = 0; off < o.size; off += BACKUP_CHUNK) {
          const chunk = o.bytes.subarray(off, off + BACKUP_CHUNK);
          await put([1, o.id, ...bkU32(off), ...bkPack(chunk)]);
          done += chunk.length; onProgress(done, total);
        }
        await put([2, o.id]);
      } catch (e) { await put([3, o.id]).catch(() => {}); throw e; }
    }
  }
  return archive;
}

// whose music a page works with: its firmware's mark, in every song and sound it stores (core.h OWN_MAGIC).
// A song holds the numbers of its own firmware's sounds, so another's is refused by name, never opened with wrong sounds.
export const OWN = { mark: /^[A-Z0-9]{3}$/.test("{{mark}}") ? "{{mark}}" : "OWS", name: "{{name}}" };
export const HL_MARK = "OWS";
export const markOfSong = (b) => { const m = String.fromCharCode(...b.subarray(0, 4)); return /^[A-Z0-9]{3}1$/.test(m) ? m.slice(0, 3) : ""; };
export const notOurs = (name) => new Error(`This file is from ${name || "another firmware"}. {{name}} would play it with the wrong sounds. Install ${name || "that firmware"} again to use it.`);

// Hyperlands (Dec 16): the songs alone, U01..U32, to a file and back (the installer page's "Your songs").
// File: { format: "hyperlands-songs", version: 1, firmware, created, songs: [{ slot (1..32), size, crc, data }] }
// (only the slots with a song). Restoring writes each song into its slot; slots not in the file are left as they are.
const SONG_MAX = 28672;
async function getObject(request, o, onPiece) {
  const bytes = new Uint8Array(o.size);
  for (let off = 0; off < o.size; off += BACKUP_CHUNK) {
    const size = Math.min(BACKUP_CHUNK, o.size - off);
    const a = await request([BACKUP_CMD.GET, [o.id, ...bkU32(off), size & 127, size >>> 7]], { timeout: 1000, retries: 1 });
    bkCheck(a[1]);
    if (a[0] !== o.id || bkR32(a, 2) !== off || (a[7] | a[8] << 7) !== size) throw new Error("Unexpected backup reply");
    bytes.set(bkUnpack(a.slice(9), size), off);
    onPiece(size);
  }
  if (bkCrc(bytes) !== o.crc) throw new Error("The device changed during backup. Try again while stopped.");
  return bytes;
}
export function readSongs(file, mark = OWN.mark) {
  if (typeof file === "string") file = JSON.parse(file);
  // (Dec 18: the editor is not in Hyperlands 1.0: a complete backup, as the page saves before returning to the official
  // firmware, gives back its songs here; the songs alone, U01..U32)
  if (file && file.format === "felucca-backup") {
    const full = readBackup(file), songs = full.objects.filter((o) => o.id >= SONG_ID0 && o.id < SONG_ID0 + SONG_SLOTS && o.size);
    if (full.objects.length !== BACKUP_IDS_HL.length) throw new Error("This backup holds no {{name}} songs");
    file = { format: "hyperlands-songs", version: 1, firmware: file.firmware, created: file.created,
      songs: songs.map((o) => ({ slot: o.id - SONG_ID0 + 1, size: o.size, crc: o.crc, data: o.data })) };
  }
  if (!file || file.format !== "hyperlands-songs" || file.version !== 1 || !Array.isArray(file.songs))
    throw new Error("Not a {{name}} songs file");
  const seen = new Set();
  const songs = file.songs.map((o) => {
    if (!o || !Number.isInteger(o.slot) || o.slot < 1 || o.slot > SONG_SLOTS || seen.has(o.slot) ||
        !Number.isInteger(o.size) || o.size < 24 || o.size > SONG_MAX || !Number.isInteger(o.crc) || o.crc < 0 ||
        o.crc > 0xffffffff || typeof o.data !== "string") throw new Error("Invalid song in the file");
    seen.add(o.slot);
    const bytes = Uint8Array.from(atob(o.data), (c) => c.charCodeAt(0));
    if (bytes.length !== o.size || bkCrc(bytes) !== o.crc) throw new Error(`Song U${String(o.slot).padStart(2, "0")}: checksum mismatch`);
    const whose = markOfSong(bytes);
    if (!whose) throw new Error("Not a {{name}} song");
    if (whose !== mark) throw notOurs(file.from?.name || (whose === HL_MARK ? "Hyperlands" : ""));
    return { ...o, bytes };
  });
  return { ...file, songs };
}
export async function captureSongs(request, firmware, onProgress = () => {}, mark = OWN.mark) {
  const manifest = bkManifest(await request([BACKUP_CMD.LIST, []], { timeout: 5000, retries: 0 }))
    .filter((o) => o.id >= SONG_ID0 && o.id < SONG_ID0 + SONG_SLOTS);
  if (manifest.length !== SONG_SLOTS) throw new Error("This firmware cannot back up songs. Install the current Hyperlands build first.");
  const total = manifest.reduce((n, o) => n + o.size, 0); let done = 0;
  const songs = [];
  for (const o of manifest.filter((o) => o.size)) {
    const bytes = await getObject(request, o, (n) => { done += n; onProgress(done, total); });
    songs.push({ slot: o.id - SONG_ID0 + 1, size: o.size, crc: o.crc, data: bkBase64(bytes) });
  }
  const file = { format: "hyperlands-songs", version: 1, firmware, created: new Date().toISOString(), songs };
  readSongs(file, mark); return file;
}
export async function restoreSongs(request, file, onProgress = () => {}) {
  const archive = readSongs(file);   // every byte checked before the first write
  const total = archive.songs.reduce((n, o) => n + o.size, 0); let done = 0;
  const put = async (args) => { const a = await request([BACKUP_CMD.PUT, args], { timeout: 6000, retries: 0 }); bkCheck(a[2]); return a; };
  for (const o of archive.songs) {
    const id = SONG_ID0 + o.slot - 1;
    await put([0, id, ...bkU32(o.size), ...bkU32(o.crc)]);
    try {
      for (let off = 0; off < o.size; off += BACKUP_CHUNK) {
        const chunk = o.bytes.subarray(off, off + BACKUP_CHUNK);
        await put([1, id, ...bkU32(off), ...bkPack(chunk)]);
        done += chunk.length; onProgress(done, total);
      }
      await put([2, id]);
    } catch (e) { await put([3, id]).catch(() => {}); throw e; }
  }
  return archive;
}

// Installer connection: no editor page or watcher owns this input simultaneously.
export class BackupConnection {
  constructor(input, output) {
    this.input = input; this.output = output; this.pending = null;
    input.onmidimessage = (e) => {
      const d = e.data;
      if (d.length < 6 || d[0] !== 240 || d[1] !== 125 || d[2] !== 70 || d[3] !== 76 || d.at(-1) !== 247) return;
      if (this.pending?.cmd === d[4]) { const p = this.pending; this.pending = null; clearTimeout(p.timer); p.resolve(Array.from(d.slice(5, -1))); }
    };
  }
  async request([cmd, args], opt = {}) {
    if (this.pending || this.closed || this.input.state === "disconnected" || this.output.state === "disconnected") throw new Error("Backup connection closed or busy");
    return new Promise((resolve, reject) => {
      const timer = setTimeout(() => { this.pending = null; reject(new Error("Backup timed out. Keep the FM-1 connected and stopped.")); }, opt.timeout || 1200);
      this.pending = { cmd, timer, resolve, reject };
      try { this.output.send([240, 125, 70, 76, cmd, ...args, 247]); }
      catch (e) { clearTimeout(timer); this.pending = null; reject(e); }
    });
  }
  close() {
    this.closed = true; this.input.onmidimessage = null;
    if (this.pending) { const p = this.pending; this.pending = null; clearTimeout(p.timer); p.reject(new Error("Backup connection closed")); }
  }
}
