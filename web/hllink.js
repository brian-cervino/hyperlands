// SPDX-License-Identifier: GPL-3.0-only
// Hyperlands (Dec 22): the pages' link to an FM-1 (web/EDITOR_PROTOCOL.md): find it, ask it one thing at a time, hear
// what it says by itself; its 128 sounds (list, read, write, files); songs and sounds in one backup file and back.
// Used by the install page and the editor (web/make_site.py puts it into both), checked by web/test_editor.mjs.
import { BACKUP_CMD, SONG_ID0, SONG_SLOTS, bkCrc, bkManifest, bkPack, bkR32, bkU32, bkUnpack, captureSongs, readBackup, readSongs, restoreSongs, OWN, HL_MARK, notOurs } from "./fm1backup.js";

export const ED = { INFO: 1, GET: 2, SET: 3, DUMP: 4, PRESET: 8, UP_LIST: 16, UP_GET: 17, UP_PUT: 18, UP_STORE: 19, UP_LOAD: 20,
  UP_ERASE: 21, WATCH: 22, CHANGED: 23, RELOAD: 24, PING: 25, TRACK: 27, FM6_GET: 68, FM6_PUT: 69 };
const PUSHES = [23, 24, 26, 32];
// what stores music: a sound put, saved or erased, an FM6 sound's patch, a song or sound restored or deleted
const WRITES = ([cmd, a]) => [ED.UP_PUT, ED.UP_STORE, ED.UP_ERASE].includes(cmd) || (cmd === ED.FM6_PUT && a[0] === 3) || (cmd === BACKUP_CMD.PUT && (a[0] === 0 || a[0] === 4));
const FM1_PORT = /fm-1|felucca|hyperlands|composite|sinco|usb-midi/i;          // never probe other gear
export const v14 = (v) => { const u = Math.max(-8192, Math.min(8191, v)) + 8192; return [u & 127, u >> 7]; };
export const r14 = (a, i) => (a[i] | a[i + 1] << 7) - 8192;
const str0 = (a, i) => { const e = a.indexOf(0, i); if (e < 0) throw new Error("Unexpected reply"); return [String.fromCharCode(...a.slice(i, e)), e + 1]; };

// one MIDI in/out pair: requests one after another, each with its reply; pushes to onPush(cmd, args)
export class Fm1Link {
  constructor(input, output) {
    this.input = input; this.output = output; this.pending = null; this.tail = Promise.resolve(); this.onPush = null; this.closed = false;
    input.onmidimessage = (e) => {
      const d = e.data;
      if (d.length < 6 || d[0] !== 240 || d[1] !== 125 || d[2] !== 70 || d[3] !== 76 || d[d.length - 1] !== 247) return;
      const args = Array.from(d.slice(5, -1));
      if (PUSHES.includes(d[4])) { this.onPush?.(d[4], args); return; }
      if (this.pending?.cmd === d[4]) { const p = this.pending; this.pending = null; clearTimeout(p.timer); p.resolve(args); }
    };
  }
  get lost() { return this.closed || this.input.state === "disconnected" || this.output.state === "disconnected"; }
  once(cmd, args, ms) {
    if (this.lost) return Promise.reject(new Error("The FM-1 was unplugged."));
    return new Promise((resolve, reject) => {
      const timer = setTimeout(() => { this.pending = null; reject(new Error("The FM-1 did not answer. Check the USB cable and try again.")); }, ms);
      this.pending = { cmd, timer, resolve, reject };
      try { this.output.send([240, 125, 70, 76, cmd, ...args, 247]); }
      catch (e) { clearTimeout(timer); this.pending = null; reject(e); }
    });
  }
  // onOther: asked once, before the first write to an FM-1 with another firmware's music on it (its answer: clear
  // it and go on, or write nothing); the firmware itself refuses such a write until then (owner.c)
  async settle(r) {
    if (!this.onOther || this.settled || !WRITES(r)) return;
    const { own } = parseInfo(await this.once(ED.INFO, [], 1500));
    if (own.other) {
      if (!await this.onOther()) throw new Error("Nothing was saved. The other firmware's music is still on your FM-1.");
      const a = await this.once(BACKUP_CMD.PUT, [5, 0], 15000);
      if (a[2]) throw new Error("The FM-1 could not make room. Stop playback and try again.");
    }
    this.settled = true;
  }
  request([cmd, args = []], opt = {}) {
    const run = async () => {
      await this.settle([cmd, args]);
      for (let n = opt.retries || 0; ; n--) {
        try { return await this.once(cmd, args, opt.timeout || 1200); } catch (e) { if (n <= 0 || this.lost) throw e; }
      }
    };
    const r = this.tail.then(run, run);
    this.tail = r.catch(() => {});
    return r;
  }
  close() {
    this.closed = true; this.input.onmidimessage = null;
    if (this.pending) { const p = this.pending; this.pending = null; clearTimeout(p.timer); p.reject(new Error("The connection was closed.")); }
  }
}

export function parseInfo(a) {
  let [text, i] = str0(a, 0);
  const engines = a[i], count = a[i + 1]; i += 5;
  const names = [];
  for (let k = 0; k < engines; k++) { let s; [s, i] = str0(a, i); names.push(s); }
  const ext = a.slice(i + 1);
  const backup = /^FELUCCA /i.test(text) && ext[0] === 16 && ext[1] === 0x55 && ext[2] === 1 && ext[4] === 0x4d && ext[5] === 1 &&
    ext[8] === 0x42 && ext[9] === 1 && !!(ext[10] & 1);
  // whose music this firmware keeps: 48 01 name 0 mark(3) other(0/1), the reply's end; Hyperlands before marks
  // says nothing, and is known by its engines
  let own = names.includes("OBERVAVE") ? { mark: HL_MARK, name: "Hyperlands", other: false, asks: false } : { mark: "", name: "", other: false, asks: false };
  let k = ext.length - 6; while (k > 1 && ext[k] >= 32) k--;
  if (k > 0 && ext[ext.length - 5] === 0 && ext[k] === 1 && ext[k - 1] === 0x48)
    own = { name: String.fromCharCode(...ext.slice(k + 1, -5)), mark: String.fromCharCode(...ext.slice(-4, -1)), other: ext[ext.length - 1] === 1, asks: true };
  return { text, version: text.replace(/^FELUCCA\s*/i, ""), count, names, backup, own, mine: own.mark === OWN.mark };
}
// the first port pair that answers INFO: { link, info }, or null
export async function findFm1(access) {
  const outs = [...access.outputs.values()];
  for (const input of access.inputs.values()) {
    if (input.state === "disconnected" || !FM1_PORT.test(input.name || "")) continue;
    const output = outs.find((o) => o.name === input.name && o.state !== "disconnected");
    if (!output) continue;
    try { await input.open(); await output.open(); } catch { continue; }
    const link = new Fm1Link(input, output);
    try { return { link, info: parseInfo(await link.request([ED.INFO], { timeout: 700, retries: 2 })) }; } catch { link.close(); }
  }
  return null;
}

// ------------------------------------------------------------------------------------------------ sounds ---
const rcCheck = (rc) => { if (rc) throw new Error(({ 1: "The FM-1 did not accept this.", 2: "The FM-1 could not write it. Stop playback and try again." })[rc] || `The FM-1 answered ${rc}.`); };
export const cleanName = (s) => String(s || "").toUpperCase().replace(/[^ -~]/g, "").trim().slice(0, 12).trim();

// every slot: { slot (0..), used, engine, name, cat, bank }; bank: its sound bank + 1, null when the firmware does not say
export async function listSounds(request) {
  const out = [];
  for (let start = 0, total = 1; start < total; start += 16) {
    const a = await request([ED.UP_LIST, [start, 16]], { timeout: 1500, retries: 1 });
    const n = a[1]; let i = 3; const page = [];
    for (let k = 0; k < n; k++) { const used = a[i], engine = a[i + 1]; let name; [name, i] = str0(a, i + 2); page.push({ slot: start + k, used: !!used, engine, name }); }
    page.forEach((s, k) => { s.cat = a[i + k] || 0; }); i += n;
    total = a.length >= i + 2 ? a[i] | a[i + 1] << 7 : a[2]; i += 2;
    page.forEach((s, k) => { s.bank = a.length >= i + n ? a[i + k] : null; });
    out.push(...page);
    if (!n) break;
  }
  return out;
}
// a slot whole: { engine, name, p, pat (32 bytes), kind, hi, cat, bank, fm6 (128 bytes or null) }
export async function getSound(request, slot, count, fm6Engine) {
  const a = await request([ED.UP_GET, [slot]], { timeout: 1500, retries: 1 });
  if (!a[1]) throw new Error("This slot is empty.");
  let [name, i] = str0(a, 3);
  const p = Array.from({ length: count }, (_, k) => r14(a, i + 2 * k)); i += 2 * count;
  const pat = a.slice(i, i + 32); i += 32;
  const kind = a[i++], hi = kind ? a.slice(i, i + 16) : []; i += hi.length;
  const s = { engine: a[2], name, p, pat, kind, hi, cat: a[i] || 0, bank: a[i + 1] || 0, fm6: null };
  if (s.engine === fm6Engine) {
    const f = await request([ED.FM6_GET, [3, slot]], { timeout: 1500, retries: 1 });
    if (f.length === 131 && !f[2]) s.fm6 = f.slice(3);
  }
  return s;
}
export async function putSound(request, slot, s) {
  const name = cleanName(s.name) || "SOUND";
  const put = [slot, s.engine, ...[...name].map((c) => c.charCodeAt(0)), 0, ...s.p.flatMap((v) => v14(Math.max(-64, Math.min(127, v)))),
    ...(s.pat || Array(32).fill(0)), s.kind ? 1 : 0, ...(s.kind ? s.hi : Array(16).fill(0)), s.cat || 0, s.bank || 0];
  const a = await request([ED.UP_PUT, put], { timeout: 4000 }); rcCheck(a[1]);
  if (s.fm6) { const f = await request([ED.FM6_PUT, [3, slot, ...s.fm6]], { timeout: 4000 }); rcCheck(f[2]); }
}
export async function eraseSound(request, slot) { rcCheck((await request([ED.UP_ERASE, [slot]], { timeout: 4000 }))[1]); }
export async function storeSound(request, slot, name) {
  rcCheck((await request([ED.UP_STORE, [slot, ...[...cleanName(name)].map((c) => c.charCodeAt(0)), 0]], { timeout: 4000 }))[1]);
}
// two slots change places (either may be empty): both read first; the one that would be lost is written first
export async function swapSounds(request, a, b, list, count, fm6Engine) {
  const read = async (k) => (list[k]?.used ? getSound(request, k, count, fm6Engine) : null);
  const A = await read(a), B = await read(b);
  if (A) await putSound(request, b, A); else await eraseSound(request, b);
  if (B) await putSound(request, a, B); else await eraseSound(request, a);
}
// one sound as a file, its engine by name (a later firmware may number them otherwise)
export function soundFile(s, engineName) {
  return JSON.stringify({ format: "hyperlands-sound", version: 1, from: { mark: OWN.mark, name: OWN.name }, name: s.name, engine: engineName, created: new Date().toISOString(),
    values: s.p, pattern: s.pat || null, grid: s.kind ? s.hi : null, category: s.cat || 0, bank: s.bank || 0, fm6: s.fm6 || null });
}
export function readSoundFile(text, names, count) {
  let f; try { f = JSON.parse(text); } catch { f = null; }
  const bytes = (a, n) => a == null || (Array.isArray(a) && a.length === n && a.every((v) => Number.isInteger(v) && v >= 0 && v < 128));
  if (!f || f.format !== "hyperlands-sound" || f.version !== 1 || !Array.isArray(f.values) || f.values.some((v) => !Number.isInteger(v)))
    throw new Error("This is not a Hyperlands sound file.");
  // (a synth's settings mean the same in every firmware with that engine; a kit is a number, each firmware's own)
  if (f.engine === "DRUM" && (f.from?.mark || HL_MARK) !== OWN.mark) throw notOurs(f.from?.name || "Hyperlands");
  const engine = names.indexOf(f.engine);
  if (engine < 0 || f.values.length !== count) throw new Error("This sound was made with a different version. Update your FM-1 and try again.");
  if (!bytes(f.pattern, 32) || !bytes(f.grid, 16) || !bytes(f.fm6, 128)) throw new Error("This sound file is damaged.");
  const small = (v) => (Number.isInteger(v) && v >= 0 && v < 128 ? v : 0);
  return { engine, name: cleanName(f.name) || "SOUND", p: f.values, pat: f.pattern, kind: f.grid ? 1 : 0, hi: f.grid || [],
    cat: small(f.category) < 9 ? small(f.category) : 0, bank: small(f.bank), fm6: f.fm6 };
}

// --------------------------------------------------------------------------- songs and sounds in one file ---
// { format: "hyperlands-backup", version: 1, firmware, created, songs: [as fm1backup.js captureSongs], sounds: [{ id, size, crc, data }] }
// from: { mark, name }, the firmware it was made on (a file without it: told by its songs' and sounds' marks)
// sounds: the FM-1's own records of its sound slots (BACKUP ids 6, 7, 9: 1..32; 10..18: 33..128)
const SOUND_IDS = [6, 7, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18];
const b64 = (bytes) => { let s = ""; for (const b of bytes) s += String.fromCharCode(b); return btoa(s); };
const unb64 = (s) => Uint8Array.from(atob(s), (c) => c.charCodeAt(0));
export async function soundObjects(request) {
  const list = bkManifest(await request([BACKUP_CMD.LIST, []], { timeout: 5000 })).filter((o) => SOUND_IDS.includes(o.id));
  const a = await request([BACKUP_CMD.LIST, [1]], { timeout: 5000 }).catch(() => []);     // (firmware before 128 sounds: refused)
  if (a[0] === 1 && !a[1] && a.length === 3 + a[2] * 11)
    for (let k = 0; k < a[2]; k++) list.push({ id: a[3 + 11 * k], size: bkR32(a, 4 + 11 * k), crc: bkR32(a, 9 + 11 * k) });
  return list;
}
export async function captureSounds(request, onPiece = () => {}, list = null) {
  const out = [];
  for (const o of (list || await soundObjects(request)).filter((x) => x.size)) {
    const bytes = new Uint8Array(o.size);
    for (let off = 0; off < o.size; off += 256) {
      const n = Math.min(256, o.size - off);
      const a = await request([BACKUP_CMD.GET, [o.id, ...bkU32(off), n & 127, n >>> 7]], { timeout: 1500, retries: 1 });
      if (a[1] || a[0] !== o.id || bkR32(a, 2) !== off) throw new Error("The backup stopped. Stop playback on the FM-1 and try again.");
      bytes.set(bkUnpack(a.slice(9), n), off); onPiece(n);
    }
    if (bkCrc(bytes) !== o.crc) throw new Error("The FM-1 changed during the backup. Stop playback and try again.");
    out.push({ id: o.id, size: o.size, crc: o.crc, data: b64(bytes) });
  }
  return out;
}
export async function captureAll(request, firmware, onProgress = () => {}, from = OWN) {
  const objs = await soundObjects(request), size = objs.reduce((n, o) => n + o.size, 0); let done = 0;
  const sounds = await captureSounds(request, (n) => { done += n; onProgress(done / Math.max(1, size) * 0.4); }, objs);
  const songs = await captureSongs(request, firmware, (d, t) => onProgress(0.4 + 0.6 * d / Math.max(1, t)), from.mark);
  onProgress(1);
  return { format: "hyperlands-backup", version: 1, from: { mark: from.mark, name: from.name }, firmware, created: new Date().toISOString(), songs: songs.songs, sounds };
}
// a stored sound object's mark ("UPB1", "UPF6": Hyperlands'), "" when it has none
export const markOfSound = (b) => { const m = String.fromCharCode(...b.subarray(0, 4)); return m === "UPB1" || m === "UPF6" ? HL_MARK : /^[A-Z0-9]{3}[34]$/.test(m) ? m.slice(0, 3) : ""; };
// any backup these pages ever saved -> { songs: a songs file or null, sounds: [{ id, size, crc, bytes }] }
export function readAll(text) {
  let f; try { f = typeof text === "string" ? JSON.parse(text) : text; } catch { f = null; }
  if (!f || !["hyperlands-backup", "hyperlands-songs", "felucca-backup"].includes(f.format)) throw new Error("This is not a Hyperlands backup file.");
  let songs = null, raw = [];
  if (f.format === "hyperlands-backup") {
    if (f.version !== 1 || !Array.isArray(f.songs) || !Array.isArray(f.sounds)) throw new Error("This is not a Hyperlands backup file.");
    songs = readSongs({ format: "hyperlands-songs", version: 1, firmware: f.firmware, created: f.created, from: f.from, songs: f.songs });
    raw = f.sounds;
  } else {
    songs = readSongs(f);
    if (f.format === "felucca-backup") raw = [...readBackup(f).objects.filter((o) => SOUND_IDS.includes(o.id) && o.size), ...(Array.isArray(f.more) ? f.more : [])];
  }
  const sounds = raw.map((o) => {
    if (!o || !SOUND_IDS.includes(o.id) || typeof o.data !== "string" || !(o.size > 0 && o.size <= 4096)) throw new Error("This backup file is damaged.");
    const bytes = unb64(o.data);
    if (bytes.length !== o.size || bkCrc(bytes) !== o.crc) throw new Error("This backup file is damaged.");
    if (markOfSound(bytes) && markOfSound(bytes) !== OWN.mark) throw notOurs(f.from?.name || (markOfSound(bytes) === HL_MARK ? "Hyperlands" : ""));
    return { id: o.id, size: o.size, crc: o.crc, bytes };
  });
  return { songs: songs.songs.length ? songs : null, songCount: songs.songs.length, sounds };
}
export async function restoreAll(request, text, onProgress = () => {}) {
  const f = readAll(text);                                     // every byte checked before the first write
  const able = new Set((await soundObjects(request)).map((o) => o.id));
  if (f.sounds.some((o) => !able.has(o.id))) throw new Error("This backup has more sounds than your FM-1's version can hold. Install the current version first.");
  const part = f.sounds.length ? 0.4 : 0; let done = 0;
  const size = f.sounds.reduce((n, o) => n + o.size, 0);
  const put = async (args) => { const a = await request([BACKUP_CMD.PUT, args], { timeout: 6000 }); if (a[2]) throw new Error(a[2] === 3 ? "Stop playback on the FM-1 and try again." : "The FM-1 could not write the backup."); };
  for (const o of f.sounds) {
    await put([0, o.id, ...bkU32(o.size), ...bkU32(o.crc)]);
    try {
      for (let off = 0; off < o.size; off += 256) {
        const c = o.bytes.subarray(off, off + 256);
        await put([1, o.id, ...bkU32(off), ...bkPack(c)]); done += c.length; onProgress(done / size * part);
      }
      await put([2, o.id]);
    } catch (e) { await put([3, o.id]).catch(() => {}); throw e; }
  }
  if (f.songs) await restoreSongs(request, f.songs, (d, t) => onProgress(part + (1 - part) * d / Math.max(1, t)));
  onProgress(1);
  return f;
}
export function saveFile(data, name, type = "application/json") {
  const url = URL.createObjectURL(new Blob([data], { type }));
  const a = document.createElement("a"); a.href = url; a.download = name;
  document.body.append(a); a.click(); a.remove(); setTimeout(() => URL.revokeObjectURL(url), 1000);
}
