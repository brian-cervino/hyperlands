// SPDX-License-Identifier: GPL-3.0-only
// The editor page's messages against the firmware itself (web/editor/sim.c): sounds listed, played, changed live both
// ways, saved, renamed, moved, deleted, to a file and back; songs and sounds backed up and restored onto a new FM-1.
//   sh web/editor/build_sim.sh   (emscripten/emsdk image)   then   node web/test_editor.mjs
import { readFileSync } from "node:fs";
import { simFm1 } from "./editor/sim_midi.mjs";
import * as H from "./hllink.js";
import { captureBackup, captureSongs } from "./fm1backup.js";
import { listSongs, openSong } from "./hlsong.js";
const { ED, v14, r14 } = H;
const wasm = readFileSync(new URL("../build/editor/sim.wasm", import.meta.url));
let failed = 0; const ck = (what, ok, more = "") => { console.log(`editor page: ${what.padEnd(84)} ${ok ? "ok" : "FAIL " + more}`); if (!ok) failed++; };
const same = (a, b) => JSON.stringify(a) === JSON.stringify(b);
const wait = (ms) => new Promise((r) => setTimeout(r, ms));
async function device() { const sim = await simFm1(wasm), f = await H.findFm1(sim.access); const req = (r, o) => f.link.request(r, o); return { sim, ...f, req }; }
const dump = async (d) => { const a = await d.req([ED.DUMP]); return { eng: a[0], preset: a[1], p: Array.from({ length: d.info.count }, (_, i) => r14(a, 2 + 2 * i)), user: (a.at(-2) | a.at(-1) << 7) - 1 }; };
const FM6 = 12, KEPT = (a, b) => a.filter((v, i) => v !== b[i]).length;

const d = await device();
ck("found, and it is Hyperlands with backups", d.info.mine && d.info.own.name === "Hyperlands" && d.info.backup && d.info.count === 114, JSON.stringify(d.info));
let list = await H.listSounds(d.req);
ck("128 slots, all empty on a new FM-1", list.length === 128 && list.every((s) => !s.used && s.bank === 0));
ck("live sync answers", same(await d.req([ED.WATCH, [1]]), [1]));

await d.req([ED.TRACK, [1]]);
const jun = d.info.names.indexOf("JUNO"), sup = d.info.names.indexOf("SUPERSAW");
await d.req([ED.PRESET, [jun, 3]]); let a = await dump(d);
ck("a built-in sound onto track 2", a.eng === jun && a.preset === 3 && a.user === -1);
const E0 = 106; await d.req([ED.SET, [0, E0 + 4, ...v14(77)]]);
let b = await dump(d);
ck("a slider moves the FM-1's setting, only that one", b.p[E0 + 4] === 77 && KEPT(a.p, b.p) === 1, `${b.p[E0 + 4]} ${KEPT(a.p, b.p)}`);

const heard = []; d.link.onPush = (c, x) => heard.push([c, x]);
await d.req([ED.WATCH, [1]]);
d.sim.ex.lab_set(E0 + 5, 33); for (let k = 0; k < 4; k++) { d.sim.run(30); await wait(2); }
ck("a knob on the FM-1 moves the slider", heard.some(([c, x]) => c === 23 && x[0] === 0 && x[1] === E0 + 5 && r14(x, 2) === 33), JSON.stringify(heard));

b = await dump(d);
await H.storeSound(d.req, 40, "rust bass!"); await d.req([ED.UP_LOAD, [40]]); a = await dump(d);
list = await H.listSounds(d.req);
ck("saved in slot 41, its name, its colour, the track on it", list[40].used && list[40].name === "RUST BASS!" && list[40].bank > 1 && a.user === 40 && KEPT(a.p, b.p) === 0, JSON.stringify(list[40]));
const s0 = await H.getSound(d.req, 40, d.info.count, FM6);
await H.putSound(d.req, 40, { ...s0, name: "RUST" });
const s1 = await H.getSound(d.req, 40, d.info.count, FM6);
ck("renamed: only the name is new", s1.name === "RUST" && same({ ...s1, name: 0 }, { ...s0, name: 0 }));

await d.req([ED.PRESET, [FM6, 2]]); await d.req([ED.SET, [0, E0 + 2, ...v14(5)]]);
const pat = await d.req([ED.FM6_GET, [0, 1]]); const own = pat.slice(3); own[14] = (own[14] + 9) & 63; await d.req([ED.FM6_PUT, [0, 1, ...own]]);
const own2 = (await d.req([ED.FM6_GET, [0, 1]])).slice(3);
await H.storeSound(d.req, 127, "BELLS"); const f0 = await H.getSound(d.req, 127, d.info.count, FM6);
ck("an FM6 sound in slot 128 keeps its own patch", f0.fm6 && same(f0.fm6, own2) && f0.engine === FM6);
list = await H.listSounds(d.req);
await H.swapSounds(d.req, 40, 127, list, d.info.count, FM6);
const m1 = await H.getSound(d.req, 127, d.info.count, FM6), m2 = await H.getSound(d.req, 40, d.info.count, FM6);
ck("two slots change places, whole", same(m1, s1) && same(m2, f0));
list = await H.listSounds(d.req); await H.swapSounds(d.req, 40, 3, list, d.info.count, FM6); list = await H.listSounds(d.req);
ck("moved into an empty slot", !list[40].used && list[3].name === "BELLS" && same(await H.getSound(d.req, 3, d.info.count, FM6), f0));

const file = H.soundFile(f0, d.info.names[f0.engine]), back = H.readSoundFile(file, d.info.names, d.info.count);
await H.putSound(d.req, 60, back); ck("a sound to a file and into another slot", same(await H.getSound(d.req, 60, d.info.count, FM6), f0));
let refused = 0; for (const t of ["x", "{}", file.replace('"FM6"', '"NOPE"'), file.replace('"fm6":[', '"fm6":[300,')]) try { H.readSoundFile(t, d.info.names, d.info.count); } catch { refused++; }
ck("a wrong or damaged sound file is refused", refused === 4);
await d.req([ED.PRESET, [10, 14]]); await H.storeSound(d.req, 9, "MY BODY");
list = await H.listSounds(d.req); ck("a kit saved: the drums' colour", list[9].bank === 1 && list[9].cat === 6);
await H.eraseSound(d.req, 60); list = await H.listSounds(d.req);
ck("deleted", !list[60].used && list.filter((s) => s.used).length === 3);

ck("a song saved on the FM-1", d.sim.ex.sim_save_song(2) === 0 && (await listSongs(d.req))[2].name === "TEST SONG");
{ // (Dec 27) "open this song now": empty, changes kept until asked, opened
  const fresh = await device(); fresh.sim.ex.sim_save_song(2);
  const r = [await openSong(fresh.req, 8)]; r.push(await openSong(fresh.req, 3, true)); const p0 = (await dump(fresh)).p;
  await fresh.req([ED.SET, [0, E0 + 1, ...v14(p0[E0 + 1] === 9 ? 10 : 9)]]); r.push(await openSong(fresh.req, 3)); const p1 = (await dump(fresh)).p;
  r.push(await openSong(fresh.req, 3, true)); const p2 = (await dump(fresh)).p; r.push(await openSong(fresh.req, 3));
  ck("a song opened from the page; unsaved changes stay until the page is told", same(r, ["empty", "open", "changed", "open", "open"]) && KEPT(p0, p1) === 1 && same(p0, p2), JSON.stringify(r) + KEPT(p0, p1) + KEPT(p0, p2));
  ck("an older Hyperlands: the page knows it can't", await openSong(() => Promise.resolve([]), 3) === "old");
}
const shares = []; const all = await H.captureAll(d.req, d.info.version, (x) => shares.push(x)), text = JSON.stringify(all);
ck("songs and sounds in one backup, its progress rising to the end", all.sounds.length > 0 && shares.at(-1) === 1 && shares.every((x, i) => !i || x >= shares[i - 1]));
const n = await device(); await H.restoreAll(n.req, text);
const l2 = await H.listSounds(n.req); let eq = same(l2, list);
for (const s of list.filter((x) => x.used)) eq = eq && same(await H.getSound(n.req, s.slot, d.info.count, FM6), await H.getSound(d.req, s.slot, d.info.count, FM6));
ck("restored onto a new FM-1: the same sounds in the same slots", eq);
const song = async (x) => JSON.stringify((await captureSongs(x.req, "")).songs);
ck(".. and the same song", all.songs.length === 1 && await song(n) === await song(d));
const stock = await captureBackup(d.req, d.info.version); stock.more = (await H.captureSounds(d.req)).filter((o) => o.id >= 10);
const m = await device(); await H.restoreAll(m.req, JSON.stringify(stock));
ck("the backup made before the official firmware: every sound and song back too", same(await H.listSounds(m.req), list) && await song(m) === await song(d));
const later = await device(), calls = []; const old = (r, o) => { if (r[0] === 65 && r[1][0] === 1) return Promise.resolve([1, 1]); if (r[0] === 67) calls.push(r); return later.req(r, o); };
await H.restoreAll(old, text).then(() => calls.push(0), () => {}); ck("more sounds than an older version holds: refused before anything is written", !calls.length);
refused = 0; for (const t of ["", "{}", text.replace(/"data":"..../, '"data":"AAAA')]) try { H.readAll(t); } catch { refused++; }
ck("a damaged backup is refused before anything is written", refused === 3);
console.log(failed ? "EDITOR PAGE TEST FAILED" : "editor page test passed"); process.exit(failed ? 1 : 0);
