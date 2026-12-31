// SPDX-License-Identifier: GPL-3.0-only
// Hyperlands (Dec 18): the installer page's song tools (web/hlsong.js) against the firmware's own record code
// (tests/song_fixture.c): the constants agree; a record the firmware made decodes to its steps and encodes back to the
// same bytes; MIDI export plays what the sequencer plays (chords, ties, swing, ratchets, the drums on channel 10, the
// arrangement); a MIDI import makes a record the firmware reads back step for step.
// usage: node web/test_songs.mjs <path to song_fixture>
import { execFileSync } from "node:child_process";
import { writeFileSync, mkdtempSync } from "node:fs";
import { tmpdir } from "node:os";
import { join } from "node:path";
import { K, decodeSong, encodeSong, exportMidi, parseMidi, importMidi, songBars, songFile, readSongFile } from "./hlsong.js";

const fx = process.argv[2];
let bad = 0;
const check = (what, ok) => { console.log(`songs: ${what.padEnd(76)} ${ok ? "ok" : "FAIL"}`); if (!ok) bad++; };
const fixture = JSON.parse(execFileSync(fx, ["make"]).toString());
const rec = Uint8Array.from(Buffer.from(fixture.record, "base64"));
const stepArr = (s) => [...s.note.map((x, i) => (i < s.n ? x : 0)), s.n, s.time, s.flags, s.vel, s.hit, s.acc, s.prob];
const nonEmpty = (t) => { const o = {}; t.steps.slice(0, t.len).forEach((s, i) => { const a = stepArr(s); if (a.some((x) => x)) o[i] = a; }); return o; };

check("the constants are the firmware's", Object.entries(K).every(([k, v]) => JSON.stringify(fixture.const[k]) === JSON.stringify(v)));

const song = decodeSong(rec);
let ok = song.name === "FIXTURE" && song.g[K.G_BPM] === 128 && song.g[K.G_SWING] === 10;
fixture.tracks.forEach((t, k) => {
  const s = song.tracks[k];
  ok &&= s.engine === t.engine && s.len === t.len && (s.values[K.P_SDIV] | 0) === t.div && JSON.stringify(nonEmpty(s)) === JSON.stringify(t.steps);
});
check("a firmware record decodes: name, tempo, swing, each track's engine, LEN, DIV and steps", ok);
check("the drums' own effects come along (Dec 26)", song.drumfx && song.drumfx[1] === 0x88 && song.drumfx.length === 34 && song.drumfx[2 + 6] === 101 && song.drumfx[2 + 7] === 90);
check("decoded and encoded again: the same bytes", Buffer.compare(Buffer.from(encodeSong(song)), Buffer.from(rec)) === 0);
check("one song to a file and back", Buffer.compare(Buffer.from(readSongFile(songFile(rec, "FIXTURE"))), Buffer.from(rec)) === 0);

// MIDI export
const mid = parseMidi(exportMidi(song));
const t1 = mid.tracks.find((t) => t.channel === 0), dr = mid.tracks.find((t) => t.channel === 9);
const at = (t, tick) => t.notes.filter((n) => n.t === tick);
ok = mid.bpm === 128 && mid.ppq === 96 && t1 && dr;
// step 0: a chord tied over 3 steps (ends in step 2 at GATE: 64 = half); swing 10 at 1/16: odd steps 1 tick late
ok &&= t1 && JSON.stringify(at(t1, 0).map((n) => n.note).sort()) === "[48,55,60]" && at(t1, 0).every((n) => n.vel === 127);
const g = (song.tracks[0].values[K.P_SGATE] || 64), sw = Math.round(10 * 24 / 250);
ok &&= t1 && at(t1, 0)[0]?.len === 48 + Math.floor((24 + sw) * g / 128);
ok &&= t1 && at(t1, 96).length === 1 && at(t1, 96)[0].len === 24 + sw + 1;   // (step 4 slides into step 5)
ok &&= t1 && [120 + sw, 120 + sw + 7, 120 + sw + 14].every((x) => at(t1, x).length === 1);   // (step 5: 3 ratchets)
check("MIDI export: chords, ties, gate, swing, slide, ratchets, accents, the tempo", ok);
ok = dr && at(dr, 0).some((n) => n.note === 36) && at(dr, 96).some((n) => n.note === 38 && n.vel === 127) &&
  at(dr, 48).some((n) => n.note === 44) && at(dr, 48).some((n) => n.note === 42);
const bars = songBars(song);
ok &&= bars.length === 64;   // (the longest track: 64 bars)
check("MIDI export: the drums on channel 10 (lanes, accents, keys); the length the longest track's", ok);
song.arr = { mode: 0, nrow: 2, end: 0, sec: [{ start: 0, len: 2, name: 0 }, { start: 4, len: 1, name: 0 }, ...Array(6).fill({ start: 0, len: 0, name: 0 })],
  row: [{ sec: 1, rep: 2, mute: 1, flags: 0 }, { sec: 0, rep: 1, mute: 0, flags: 0 }], raw: new Uint8Array(164) };
const ab = songBars(song);
ok = JSON.stringify(ab) === JSON.stringify([{ bar: 4, mute: 1 }, { bar: 4, mute: 1 }, { bar: 0, mute: 0 }, { bar: 1, mute: 0 }]);
const am = parseMidi(exportMidi(song)), a1 = am.tracks.find((t) => t.channel === 0);
ok &&= a1 && a1.notes[0].t === 2 * 384;   // (rows 1-2 mute track 1; row 3 plays bar 1: the chord)
song.arr = null;
check("MIDI export follows the arrangement: rows, repeats, mutes", ok);

// MIDI import: the export back in, on the fixture's sounds
const midi = parseMidi(exportMidi(song));
const map = [midi.tracks.indexOf(t1), -1, -1, midi.tracks.indexOf(dr)];
const im = importMidi(midi, song, map, "IMPORTED");
const out = encodeSong(im), dir = mkdtempSync(join(tmpdir(), "hls-")), f = join(dir, "imp.bin");
writeFileSync(f, out);
const back = JSON.parse(execFileSync(fx, ["dump", f]).toString());
ok = back.ok && back.name === "IMPORTED" && back.bpm === 128;
im.tracks.forEach((t, k) => { ok &&= back.tracks[k].len === t.len && JSON.stringify(back.tracks[k].steps) === JSON.stringify(nonEmpty(t)); });
check("MIDI import: a record the firmware reads back step for step", ok);
const s0 = im.tracks[0].steps;
ok = s0[0].n === 3 && s0[0].note.slice(0, 3).join() === "48,55,60" && s0[1].time === 1 && s0[2].time === 1 && s0[4].note[0] === 50;
const d0 = im.tracks[3].steps;
ok &&= (d0[0].hit & 1) && (d0[4].hit & 2) && (d0[4].acc & 2) && d0[2].note[0] === 44 && (d0[2].hit & 8);
ok &&= im.tracks[1].len === song.tracks[1].len && JSON.stringify(nonEmpty(im.tracks[1])) === JSON.stringify(nonEmpty(song.tracks[1]));
check("MIDI import: chords and held notes as ties, the drums onto their lanes, unpicked tracks kept", ok);

console.log(bad ? "SONG TOOLS TEST FAILED" : "SONG TOOLS TEST PASSED");
process.exit(bad ? 1 : 0);
