// SPDX-License-Identifier: GPL-3.0-only
// switching between two firmwares, as the pages do it: Hyperlands' music to a file, the blank firmware on the
// same FM-1, its own music, then Hyperlands again and the file put back. Each side is the firmware's own code
// (web/editor/sim.c, built by web/editor/build_sims.sh).
import { readFileSync } from "node:fs";
import { simFm1 } from "./editor/sim_midi.mjs";
import * as H from "./hllink.js";
import { OWN, captureSongs, captureBackup } from "./fm1backup.js";
import { listSongs, getSong, putSong, songFile, readSongFile } from "./hlsong.js";
const wasm = Object.fromEntries(["sim107", "hlnext", "blank"].map((n) => [n, readFileSync(new URL(`../build/editor/${n}.wasm`, import.meta.url))]));
let failed = 0; const ck = (what, ok, more = "") => { console.log(`switching: ${what.padEnd(86)} ${ok ? "ok" : "FAIL " + more}`); if (!ok) failed++; };
const same = (a, b) => JSON.stringify(a) === JSON.stringify(b);
const no = async (f) => { try { await f(); return ""; } catch (e) { return e.message; } };
const page = (mark, name) => { OWN.mark = mark; OWN.name = name; };          // whose pages are open
async function device(which, flash) { const sim = await simFm1(wasm[which], flash), f = await H.findFm1(sim.access); return { sim, ...f, req: (r, o) => f.link.request(r, o) }; }
const { ED } = H, music = async (d) => ({ songs: (await captureSongs(d.req, "", () => {}, d.info.own.mark)).songs, sounds: (await H.captureSounds(d.req)).map((o) => [o.id, o.crc]) });

page("OWS", "Hyperlands");
const hl = await device("sim107");
ck("Hyperlands 1.0.7 is known, though it says nothing of marks", hl.info.mine && same(hl.info.own, { mark: "OWS", name: "Hyperlands", other: false, asks: false }));
await hl.req([ED.PRESET, [hl.info.names.indexOf("JUNO"), 3]]); await H.storeSound(hl.req, 0, "MY BASS"); await H.storeSound(hl.req, 99, "MY PAD");
await hl.req([ED.PRESET, [10, 14]]); await H.storeSound(hl.req, 5, "MY KIT");
hl.sim.ex.sim_save_song(2); hl.sim.ex.sim_save_song(30);
const had = await music(hl);
const synth = H.soundFile(await H.getSound(hl.req, 0, hl.info.count, 12), "JUNO"), kit = H.soundFile(await H.getSound(hl.req, 5, hl.info.count, 12), "DRUM");
const aSong = songFile(await getSong(hl.req, (await listSongs(hl.req))[2]), "TEST SONG");

page("BLK", "Blank");
let c = await H.findFm1(hl.sim.access);
ck("the other firmware's page sees Hyperlands on it", !c.info.mine && c.info.own.name === "Hyperlands");
const req = (r, o) => c.link.request(r, o), file = JSON.stringify(await H.captureAll(req, c.info.version, () => {}, c.info.own));
const full = await captureBackup(req, c.info.version); full.from = { mark: c.info.own.mark, name: c.info.own.name };
ck("and saves its songs and sounds to a file that says whose they are", JSON.parse(file).songs.length === 2 && JSON.parse(file).from.name === "Hyperlands");

let bl = await device("blank", hl.sim.stored());
ck("installed: the new firmware says its name, and that other music is there", bl.info.mine && bl.info.backup && bl.info.own.name === "BLANK" && bl.info.own.other);
ck("it lists no songs and no sounds", (await listSongs(bl.req)).every((s) => !s.size) && (await H.listSounds(bl.req)).every((s) => !s.used));
const before = bl.sim.stored();
for (const [what, text] of [["Hyperlands' backup", file], ["one from before files said whose they are", JSON.stringify({ ...JSON.parse(file), from: undefined })], ["one with sounds only", JSON.stringify({ ...JSON.parse(file), songs: [], from: undefined })], ["the full one", JSON.stringify(full)]])
  ck(`${what} is refused by name`, /from Hyperlands\./.test(await no(() => H.restoreAll(bl.req, text))));
ck("one song's file too", /from Hyperlands\./.test(await no(() => readSongFile(aSong))));
ck("and a kit's; a synth sound both firmwares can play is welcome", /from Hyperlands\./.test(await no(() => H.readSoundFile(kit, bl.info.names, bl.info.count))) && H.readSoundFile(synth, bl.info.names, bl.info.count).name === "MY BASS");
ck("a page that doesn't ask can't save", !!await no(() => H.storeSound(bl.req, 0, "MINE")));
let asked = 0; bl.link.onOther = async () => { asked++; return false; };
ck("asked, and no: nothing is written", /Nothing was saved/.test(await no(() => H.storeSound(bl.req, 0, "MINE"))) && asked === 1 && Buffer.compare(Buffer.from(before), Buffer.from(bl.sim.stored())) === 0);

const back1 = await device("sim107", bl.sim.stored());
ck("back to Hyperlands from there: every song and sound as before", same(await music(back1), had));

bl.link.onOther = async () => { asked++; return true; };
await H.storeSound(bl.req, 3, "MINE"); await H.storeSound(bl.req, 4, "MINE TOO"); bl.sim.ex.sim_save_song(0);
ck("asked, and yes: saved, and not asked again", asked === 2 && (await H.listSounds(bl.req)).filter((s) => s.used).length === 2 && (await listSongs(bl.req)).filter((s) => s.size).length === 1);
const mine = JSON.stringify(await H.captureAll(bl.req, "1", () => {}, bl.info.own));

for (const [which, says] of [["sim107", "Hyperlands 1.0.7"], ["hlnext", "this Hyperlands"]]) {
  page("OWS", "Hyperlands");
  const h = await device(which, bl.sim.stored()); let q = 0; h.link.onOther = async () => { q++; return true; };
  ck(`${says} after it: opens none of the other's`, same(await music(h), { songs: [], sounds: [] }));
  ck(".. refuses the other's backup", /from BLANK\./.test(await no(() => H.restoreAll(h.req, mine))));
  await H.restoreAll(h.req, file);
  ck(`.. and its own file brings every song and sound back${which === "hlnext" ? ", after one question" : ""}`, same(await music(h), had) && q === (which === "hlnext" ? 1 : 0), String(q));
}
const plain = await device("hlnext", hl.sim.stored()); let q = 0; plain.link.onOther = async () => { q++; return true; };
await H.storeSound(plain.req, 7, "NEXT"); await putSong(plain.req, 9, readSongFile(aSong));
ck("an ordinary update of Hyperlands: all there, nothing asked", q === 0 && (await H.listSounds(plain.req)).filter((s) => s.used).length === 4 && (await listSongs(plain.req)).filter((s) => s.size).length === 3);
console.log(failed ? "SWITCHING TEST FAILED" : "switching test passed"); process.exit(failed ? 1 : 0);
