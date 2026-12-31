// SPDX-License-Identifier: GPL-3.0-only
// The song page's editing (web/hlseq.js) and its player (web/sequencer/seq.c) against the firmware itself: what is
// written is what plays, step for step; sections, rows, mutes, repeats; a sound changed while it plays; the song saved
// to a (simulated) FM-1, opened there, and read back the same.
//   sh web/sequencer/build.sh   (emscripten/emsdk image; and web/editor/build_sims.sh)   then   node web/test_seq.mjs [blank]
import { readFileSync } from "node:fs";
import { K, decodeSong, encodeSong, exportMidi, parseMidi, importMidi, emptyStep, listSongs, getSong, putSong, openSong } from "./hlsong.js";
import * as Q from "./hlseq.js";
import { OWN } from "./fm1backup.js";
let failed = 0; const ck = (what, ok, more = "") => { console.log(`song page: ${what.padEnd(86)} ${ok ? "ok" : "FAIL " + more}`); if (!ok) failed++; };
const same = (a, b) => JSON.stringify(a) === JSON.stringify(b);
const { instance } = await WebAssembly.instantiate(readFileSync(new URL(`../build/sequencer/${process.argv[2] || "seq"}.wasm`, import.meta.url)), {});
const ex = instance.exports; ex._initialize(); ex.web_nor_erase(); ex.web_master(1023); ex.web_boot();
for (let i = 0; i < 400; i++) ex.web_render(128);
const text = (n) => Buffer.from(ex.memory.buffer, ex.lab_text(), n).toString();
const I = JSON.parse(text(ex.seq_info())), lanes = I.lanes, laneOf = I.laneof;
const got = (n) => decodeSong(new Uint8Array(ex.memory.buffer, ex.seq_rec(), n).slice());
const put = (song, fresh) => { const b = encodeSong(Q.seal(song)); new Uint8Array(ex.memory.buffer, ex.seq_rec(), b.length).set(b); return ex.seq_put(b.length, fresh ? 1 : 0); };
const where = () => Array.from(new Int32Array(ex.memory.buffer, ex.seq_where(), 18));

ck("the firmware says what it has: its sounds, kits and patterns, 27 drums, 16 scales", I.sounds.length > 20 && Object.keys(I.kits).length > 0 && I.beats.length > 0 && lanes.length === 27 && I.scales.length === 16, `${I.sounds.length} ${I.beats.length}`);
ck("names: its own, its kits' drums, its patterns", I.name.length > 1 && Object.values(I.kits).every((k) => k[0].length > 1) && I.beats.every(([n, bpm]) => n && bpm > 0), JSON.stringify([I.name, I.beats[0]]));
ck("a drum's lane is its note's lane", lanes.every(([n], L) => laneOf[n] === L));

OWN.mark = Buffer.from(ex.memory.buffer, ex.seq_rec(), (ex.seq_start_with(0), 3)).toString();   // (web/make_site.py writes it into the page)
const empty = got(ex.seq_start_with(0));
ck("an empty song: no steps, drums on track 4, no sections", empty.tracks.every((t) => !t.steps.some(Q.sounds)) && empty.tracks[3].engine === I.drum && empty.tracks.slice(0, 3).every((t) => t.engine !== I.drum) && !empty.arr);
const ebm = got(ex.seq_start_with(1));
ck("a pattern: the first, at its tempo, with its beat", ebm.name === I.beats[0][0] && ebm.g[K.G_BPM] === I.beats[0][1] && ebm.tracks[3].steps.some(Q.sounds));

// ------------------------------------------------------------------------------------------------- editing
const T = (n = 32) => ({ len: n, steps: Array.from({ length: n }, emptyStep), values: [] });
let t = T();
Q.putNote(t, 0, 60, { len: 4 }); Q.putNote(t, 0, 64); Q.putNote(t, 0, 55);
ck("notes that start together are one step, in order, one length", same(t.steps[0].note, [55, 60, 64, 0]) && Q.spanOf(t, 0) === 4 && Q.headOf(t, 3) === 0);
Q.putNote(t, 0, 67); ck("a fifth note is refused, a doubled one is not a fifth", !Q.putNote(t, 0, 72) && Q.putNote(t, 0, 67) && t.steps[0].n === 4);
Q.putNote(t, 2, 48, { len: 9 }); ck("a note inside a held one ends it there", Q.spanOf(t, 0) === 2 && Q.spanOf(t, 2) === 9);
ck("a length stops at the next note", Q.setSpan(t, 0, 12) === 2);
Q.setFlag(t, 2, Q.SLIDE, true); ck("a held note's slide is on its last step", (t.steps[10].flags & Q.SLIDE) && (t.steps[2].flags & Q.SLIDE));
let mv = Q.moveNotes(t, [{ i: 2, p: 48 }], 4, 12);
ck("a note moves with its length and slide", same(mv, [{ i: 6, p: 60 }]) && Q.spanOf(t, 6) === 9 && (t.steps[14].flags & Q.SLIDE) && !Q.sounds(t.steps[2]) && t.steps[3].time === 0);
const before = JSON.stringify(t.steps); ck("a move onto a full step changes nothing", Q.moveNotes(t, [{ i: 6, p: 60 }], -6, 13) === null && JSON.stringify(t.steps) === before);
Q.takeNote(t, 6, 60); ck("a note taken out takes its length along", t.steps.slice(6, 16).every((s) => s.time === 0 && !s.n));
Q.setChance(t.steps[0], 0); let c0 = t.steps[0].prob; Q.setChance(t.steps[0], 100); ck("chance: never, always, half", c0 === 101 && t.steps[0].prob === 0 && (Q.setChance(t.steps[0], 50), Q.chanceOf(t.steps[0]) === 50));
Q.setRepeats(t.steps[0], 3); ck("repeats", Q.repeatsOf(t.steps[0]) === 3 && (Q.setRepeats(t.steps[0], 1), t.steps[0].flags === 0));
t = T(16); let okl = true;
for (let L = 0; L < lanes.length; L++) { Q.setLane(t, L % 16, L, true, lanes, laneOf); okl &&= Q.lanesOf(t.steps[L % 16], lanes, laneOf).has(L); }
for (let L = 0; L < lanes.length; L++) { Q.setLaneAccent(t.steps[L % 16], L, true, laneOf); okl &&= Q.laneAccent(t.steps[L % 16], L, laneOf); Q.setLane(t, L % 16, L, false, lanes, laneOf); okl &&= !Q.lanesOf(t.steps[L % 16], lanes, laneOf).has(L); }
ck("every drum on, accented and off again", okl && !t.steps.some(Q.sounds));

// (Dec 28) whole bars copied and put down
{ const u = T(64), bar = (x, b) => x.steps.slice(b * 16, b * 16 + 16), n = (x) => x.steps.filter(Q.sounds).length;
  Q.putNote(u, 0, 60, { len: 4 }); Q.putNote(u, 4, 62, { len: 30, vel: 50 }); Q.setChance(u.steps[4], 50); Q.putNote(u, 48, 70, { len: 8 });   // (held from bar 1 into bar 3)
  let c = Q.liftBars(u, 0, 1); ck("a bar copied: its notes, and none of what follows", c.length === 16 && same(c, bar(u, 0)));
  c = Q.liftBars(u, 1, 2); ck("a note held into the copied bars is not theirs", c.length === 32 && !c.some((s) => s.time === 1 || Q.sounds(s)));
  c = Q.liftBars(u, 0, 1); Q.putBars(u, 1, c, 4);
  ck("put on the next bar: the held note ends there, and nothing is left of it after", same(bar(u, 1), bar(u, 0)) && Q.spanOf(u, 4) === 12 && Q.spanOf(u, 20) === 12 && bar(u, 2).every((s) => s.time === 0 && !s.n) && u.steps[48].note[0] === 70 && u.len === 64);
  u.steps[20].vel = 99; ck("the copy is its own", u.steps[4].vel === 50 && c[4].vel === 50 && Q.chanceOf(u.steps[20]) === 50);
  const v = T(16); Q.putNote(v, 0, 40, { len: 2 }); let w = structuredClone(v);
  ck("a one-bar loop pasted over its own repeat stays a one-bar loop", !Q.putBars(v, 2, Q.liftBars(v, 1, 1), 4) && same(v, w));
  Q.putBars(v, 2, Array.from({ length: 16 }, emptyStep), 4);
  ck("another bar into it: written out, the other bars as they played", v.len === 64 && [0, 1, 3].every((b) => same(bar(v, b), bar(w, 0))) && !bar(v, 2).some(Q.sounds) && n(v) === 3);
  const d = structuredClone(empty), k = d.tracks[3]; Q.setLen(k, 32); for (const L of [0, 1, 11, 25]) Q.setLane(k, 3, L, true, lanes, laneOf); Q.laneSet(k.steps[3], 1, laneOf, { roll: 3, vel: 30 }); Q.setLaneAccent(k.steps[3], 11, true, laneOf);
  Q.putBars(k, 1, Q.liftBars(k, 0, 1), 2); put(d, true); const e = got(ex.seq_get()).tracks[3];
  ck("a bar of drums, each with its own values, through the firmware", same(e.steps[19], e.steps[3]) && [0, 1, 11, 25].every((L) => same(Q.laneGet(e.steps[19], L, laneOf), Q.laneGet(k.steps[3], L, laneOf)))); }

// (Dec 28) each drum of a step its own accent, repeats, chance and velocity; kept through the firmware and back
{ const x = structuredClone(empty), u = x.tracks[3], D = [0, 1, 2, 11, 23, 25]; Q.setLen(u, 32);
  const plain = (h, vel = 96) => h && !h.acc && !h.chance && h.roll === 1 && h.vel === vel, g = (i, L) => Q.laneGet(u.steps[i], L, laneOf);
  ck("a kit's own drum shows on its lane", lanes.every(([, h], L) => h < 0 || laneOf[K.DRUM_LANE_NOTE[h]] === L));
  for (const L of D) Q.setLane(u, 0, L, true, lanes, laneOf);
  Q.laneSet(u.steps[0], 1, laneOf, { roll: 3 }); Q.setLaneAccent(u.steps[0], 11, true, laneOf); Q.laneSet(u.steps[0], 23, laneOf, { chance: 50 }); Q.laneSet(u.steps[0], 2, laneOf, { vel: 40 });
  ck("one drum's accent, repeats, chance, velocity: the others of the step stay plain", plain(g(0, 0)) && plain(g(0, 25)) && g(0, 1).roll === 3 && plain({ ...g(0, 1), roll: 1 }) && g(0, 11).acc && g(0, 23).chance === 50 && g(0, 2).vel === 40);
  Q.setLane(u, 0, 1, false, lanes, laneOf); Q.setLane(u, 0, 1, true, lanes, laneOf);
  ck("a drum taken off and put back is plain", plain(g(0, 1)) && g(0, 11).acc && g(0, 2).vel === 40);
  Q.laneSet(u.steps[0], 1, laneOf, { roll: 4 }); u.steps[16] = structuredClone(u.steps[0]); Q.setLane(u, 5, 0, true, lanes, laneOf); Q.setLane(u, 5, 2, true, lanes, laneOf); Q.laneSet(u.steps[5], 2, laneOf, { roll: 2, chance: 104 });
  const a = encodeSong(Q.seal(x)); ck("through the firmware and back: the same", same(decodeSong(a).tracks[3].steps, u.steps));
  put(x, true); const n = ex.seq_get ? ex.seq_get() : 0;
  if (n) ck(".. and the firmware writes the same bytes", same(Array.from(new Uint8Array(ex.memory.buffer, ex.seq_rec(), n)).slice(-60), Array.from(a).slice(-60)));
  for (const [L, v] of [[1, { roll: 1 }], [11, { acc: false }], [23, { chance: 0 }], [2, { vel: 96 }]]) Q.laneSet(u.steps[0], L, laneOf, v);
  ck("set back to plain: nothing of it left", !u.steps[0].ds && !u.steps[0].flags && !u.steps[0].prob && !u.steps[0].acc);
  const mid = parseMidi(exportMidi(x)).tracks.flatMap((q) => q.notes); ck("MIDI export: each drum its own repeats", mid.filter((q) => q.note === lanes[1][0]).length === 5 && mid.filter((q) => q.note === lanes[0][0]).length === 3, JSON.stringify(mid.map((q) => q.note)));
  let big = false; Q.setLen(u, 256); for (let i = 0; i < 256; i++) { Q.setLane(u, i, 0, true, lanes, laneOf); Q.laneSet(u.steps[i], 0, laneOf, { vel: 1 + i % 120, roll: 1 + (i >> 7) }); Q.setLane(u, i, 1, true, lanes, laneOf); Q.laneSet(u.steps[i], 1, laneOf, { vel: 1 + (i * 7) % 120 }); }
  try { encodeSong(Q.seal(x)); } catch { big = true; } ck("more different hits than the FM-1 holds: said, not lost", big); }

// ------------------------------------------------------------------------------------- bars and sections
let s = structuredClone(ebm);
const bars = (k) => { const u = s.tracks[k], out = []; for (let b = 0; b < Q.songLen(s); b++) out.push(JSON.stringify(Array.from({ length: 16 }, (_, j) => u.steps[(b * 16 + j) % u.len]))); return out; };
Q.addSection(s, 0, false);
ck("the first section: the song is A, its copy B, both in the song", same(Q.secs(s).map((x) => [x.start, x.len]), [[0, 1], [1, 1]]) && s.arr.nrow === 2 && s.tracks[3].len === 16);
Q.addSection(s, 0, true); ck("an empty section is empty, and the rest sounds as before", bars(3)[0] === bars(3)[1] && !JSON.parse(bars(3)[2]).some(Q.sounds) && s.tracks[3].len === 48);
Q.putNote(s.tracks[0], 0, 36, { len: 2 }); Q.setSectionLen(s, 0, 4);
ck("a longer section repeats itself, and the others move along", same(Q.secs(s).map((x) => [x.start, x.len]), [[0, 4], [4, 1], [5, 1]]) && bars(0)[0] === bars(0)[3] && Q.sounds(JSON.parse(bars(0)[3])[0]) && !JSON.parse(bars(3)[5]).some(Q.sounds) && bars(3)[4] === bars(3)[0]);
Q.setSectionLen(s, 0, 2); ck("a shorter one gives its bars back", same(Q.secs(s).map((x) => [x.start, x.len]), [[0, 2], [2, 1], [3, 1]]) && Q.songLen(s) === 4);
s.motion = [1, 2, 0 << 6 | 3, 5, 9, 0 << 6 | 40, 5, 9]; Q.unroll(s.tracks[0], 64); Q.deleteSection(s, 1);
ck("a section deleted: its bars, its rows; knob moves after it move along", same(Q.secs(s).map((x) => x.start), [0, 2]) && s.arr.nrow === 2 && s.arr.row[1].sec === 2 && same(s.motion, [1, 1, 3, 5, 9]), JSON.stringify([Q.secs(s), s.motion]));
{ const x = structuredClone(ebm); Q.addSection(x, 0, false); Q.addRow(x, 0); const was = JSON.stringify(x.tracks[3].steps.slice(0, 16)), n = Q.splitBlock(x, 2);
  ck("a block made separate: its own section, the same notes, the song as long as before", n === 2 && same(x.arr.row.slice(0, x.arr.nrow).map((r) => r.sec), [0, 1, 2]) && x.arr.sec[2].name === x.arr.sec[0].name && Array.from({ length: 16 }, (_, j) => x.tracks[3].steps[(32 + j) % x.tracks[3].len]).every((v, j) => JSON.stringify(v) === JSON.stringify(JSON.parse(was)[j])));
  Q.addRow(x, 0); const p = Q.removeBlock(x, 0); ck("a block out of the song: its section stays while another block plays it", p === 0 && Q.secs(x).length === 3 && x.arr.nrow === 3);
  Q.removeBlock(x, 2); ck("the last block of a section takes the section along", Q.secs(x).length === 2 && x.arr.nrow === 2 && Q.songLen(x) === 2);
  { const y = structuredClone(ebm); y.arr = null; Q.addSection(y, 0, false); Q.addSection(y, 0, false); y.arr.sec[1].len = 0; const n = y.arr.nrow, d = decodeSong(encodeSong(Q.seal(y)));
    ck("rows of a section taken away on an FM-1 with 1.0: left out", n === 3 && d.arr.nrow === 2 && d.arr.row.slice(0, 2).every((r) => d.arr.sec[r.sec].len) && d.arr.row[1].sec === y.arr.row[2].sec, JSON.stringify([n, d.arr.nrow])); }
  ck("one plain block left: a loop again", Q.removeBlock(x, 0) === -1 && x.arr === null && Q.songLen(x) === 1); }
let full = false; try { const f = structuredClone(ebm); Q.setLen(f.tracks[0], 1024); Q.addSection(f, 0, false); } catch (e) { full = e.message === "FULL"; } ck("64 bars at most", full);

// ------------------------------------------------------------------------ what is written is what plays
function song1() {
  const x = structuredClone(empty); x.g[K.G_BPM] = 240;
  const a = x.tracks[0]; Q.setLen(a, 64);
  for (let i = 0; i < 64; i++) if ((i * 7) % 5 < 2) Q.putNote(a, i, 40 + i % 24, { len: 1 + i % 3 });
  Q.setLane(x.tracks[3], 0, 0, true, lanes, laneOf); Q.setLane(x.tracks[3], 8, 11, true, lanes, laneOf);
  x.arr = Q.newArr(); x.arr.sec[0] = { start: 0, len: 1, name: 0 }; x.arr.sec[1] = { start: 2, len: 2, name: 3 };
  x.arr.nrow = 3; x.arr.row[0] = { sec: 1, rep: 1, mute: 0, flags: 0 }; x.arr.row[1] = { sec: 0, rep: 2, mute: 1, flags: 0 }; x.arr.row[2] = { sec: 1, rep: 1, mute: 8, flags: 0 };
  return x;
}
// play: every (bar played, step) of track k that starts a note -> its lowest note
function play(x, how, nbars, during) {
  const p = Q.forPlay(x, how), hit = []; put(p.song, false); ex.seq_go(p.sec); let n = -1, last = -1, was = -1, w;
  const max = Math.ceil((nbars + 0.5) * 44100 / 128);         // (240 a minute: a bar a second)
  for (let i = 0; i < max; i++) {
    ex.web_render(128); w = where();
    if (!w[0]) { if (n >= 0) break; continue; }
    if (w[5] !== last) { if (w[5] < last || last < 0) n++; last = w[5]; if (during) during(n, last); if (n >= nbars) break; }
    const now = w[9] ? n * 16 + last : -1;
    if (now >= 0 && now !== was && w[13] >= 0 && !(w[17] & 1)) hit.push([n, last, w[4], w[13]]);
    was = now;
  }
  const playing = where()[0]; ex.seq_halt(); for (let i = 0; i < 40; i++) ex.web_render(128);
  return { hit, n, playing };
}
const x1 = song1();
ck("a song goes into the player", put(Q.forPlay(x1).song, true) === 0);
const starts = (a, bar) => { const o = []; for (let j = 0; j < 16; j++) if (Q.sounds(a.steps[(bar * 16 + j) % a.len])) o.push([j, a.steps[(bar * 16 + j) % a.len].note[0]]); return o; };
const heads = (r, n) => r.hit.filter((h) => h[0] === n && Q.sounds(x1.tracks[0].steps[h[2] * 16 + h[1]])).map((h) => [h[1], h[3]]);
let r = play(x1, {}, 9);
let want = [2, 3, -1, -1, 2, 3], ok = want.every((b, n) => same(heads(r, n), b < 0 ? [] : starts(x1.tracks[0], b)));
ck("the arrangement: its rows, repeats and mutes, every note, then it stops", ok && r.n === 5 && !r.playing, JSON.stringify([r.n, r.playing, want.map((b, n) => [b, heads(r, n).length, b < 0 ? 0 : starts(x1.tracks[0], b).length])]));
r = play(x1, { row: 2 }, 5); ck("from the third row", same(heads(r, 0), starts(x1.tracks[0], 2)) && same(heads(r, 1), starts(x1.tracks[0], 3)) && r.n === 1 && !r.playing, JSON.stringify(r.n));
r = play(x1, { sec: 1 }, 4); ck("one section round and round", [2, 3, 2, 3].every((b, n) => same(heads(r, n), starts(x1.tracks[0], b))) && r.playing === 1);
r = play(x1, { sec: 1 }, 3, (n, j) => { if (n === 0 && j === 8) { const y = Q.forPlay(x1, { sec: 0 }); put(y.song, false); ex.seq_to_sec(0); } });
ck("another section at the next bar line, without stopping", same(heads(r, 1), starts(x1.tracks[0], 0)) && same(heads(r, 2), starts(x1.tracks[0], 0)), JSON.stringify([heads(r, 1), starts(x1.tracks[0], 0)]));
const x2 = structuredClone(x1); let changed = false;
r = play(x2, { sec: 0 }, 3, (n, j) => { if (n === 1 && j === 2 && !changed) { changed = true; Q.setLen(x2.tracks[0], 64); for (let i = 0; i < 16; i++) if (Q.sounds(x2.tracks[0].steps[i])) Q.takeNote(x2.tracks[0], i, x2.tracks[0].steps[i].note[0]); Q.putNote(x2.tracks[0], 4, 71); put(Q.forPlay(x2, { sec: 0 }).song, false); } });
ck("a note written while it plays is heard on the next time round", r.hit.some((h) => h[0] === 2 && h[1] === 4 && h[3] === 71) && !r.hit.some((h) => h[0] === 2 && h[1] !== 4), JSON.stringify(r.hit.filter((h) => h[0] === 2)));

// --------------------------------------------------------------------- it sounds, and a computer keeps up
{ const x = structuredClone(ebm); x.arr = null; [[0, 36, 2], [1, 48, 16], [2, 60, 4]].forEach(([k, p, len]) => { for (let i = 0; i < 16; i += len) { Q.putNote(x.tracks[k], i, p, { len }); if (k === 1) { Q.putNote(x.tracks[k], i, p + 7); Q.putNote(x.tracks[k], i, p + 12); } } });
  const p = Q.forPlay(x, { sec: 0 }); put(p.song, true); ex.seq_go(p.sec); let peak = 0; const t0 = performance.now(), n = Math.round(4 * 44100 / 128);
  for (let i = 0; i < n; i++) { ex.web_render(128); for (const v of new Float32Array(ex.memory.buffer, ex.web_out_l(), 128)) peak = Math.max(peak, Math.abs(v)); }
  const share = (performance.now() - t0) / 4000; ex.seq_halt(); for (let i = 0; i < 40; i++) ex.web_render(128);
  ck(`four tracks sound (peak ${peak.toFixed(2)}), in ${Math.round(share * 100)} % of real time here`, peak > .05 && peak <= 1 && share < .7); }

// ------------------------------------------------------------------------------------------------- sounds
put(Q.forPlay(x1).song, true); let bads = [];
I.sounds.forEach(([c, name, e, pr], n) => { const g = got(ex.seq_sound(1, n)); if (g.tracks[1].engine !== e || g.tracks[1].preset !== pr || g.tracks[0].engine !== x1.tracks[0].engine || !same(g.tracks[0].steps, x1.tracks[0].steps)) bads.push(name); });
ck("every built-in sound and kit onto a track, the others as they were", !bads.length, bads.join());

// -------------------------------------------------------------------------------------- through MIDI, to an FM-1
const m = parseMidi(exportMidi(Q.seal(ebm))), im = importMidi(m, empty, Q.autoMap(m, empty), "BACK");
ck("a MIDI file's drums find the drum track", im.tracks[3].steps.filter(Q.sounds).length === ebm.tracks[3].steps.filter(Q.sounds).length);
const { simFm1 } = await import("./editor/sim_midi.mjs"), H = await import("./hllink.js");
const sim = await simFm1(readFileSync(new URL(`../build/editor/${process.argv[2] || "sim"}.wasm`, import.meta.url))), dev = await H.findFm1(sim.access), req = (a, o) => dev.link.request(a, o);
const rec = encodeSong(Q.seal({ ...x1, name: "FROM THE PC" }));
await putSong(req, 7, rec); const list = await listSongs(req);
ck("saved in U07, by its name", list[6].name === "FROM THE PC" && list.filter((o) => o.size).length === 1);
ck("read back the same", Buffer.compare(Buffer.from(await getSong(req, list[6])), Buffer.from(rec)) === 0);
ck("opened on the FM-1", (await openSong(req, 7, true)) === "open");
console.log(failed ? `${failed} FAILED` : "SONG PAGE TEST PASSED"); process.exit(failed ? 1 : 0);
