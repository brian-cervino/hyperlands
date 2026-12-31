// SPDX-License-Identifier: GPL-3.0-only
// Hyperlands (Dec 27): a song (web/hlsong.js decodeSong) edited on the song page (web/sequencer/): notes with a length
// (a step and the ties after it), drums by lane, bars put in and taken out, sections and the song's rows, and the record
// the page's player gets. Only what the FM-1 itself can hold and play. tests: web/test_seq.mjs, against the firmware.
import { K, emptyStep, drumsOf, setDrums } from "./hlsong.js";

export const BAR = 16, MAXBARS = K.TSTEP / BAR, NSEC = 8, NROW = 32, NOTE = 0, TIE = 1;
export const ACCENT = 1, SLIDE = 2, RATCH = 3 << 3;
export const LETTER = "ABCDEFGH";
const NEXTNAME = [1, 3, 4, 5, 6, 0, 9, 11];     // a new section's name: VERSE CHORUS BRIDGE BREAK DROP INTRO HOOK OUTRO
const copy = (s) => ({ ...s, note: [...s.note] });
export const sounds = (s) => !!s && s.time === NOTE && (s.n > 0 || s.hit > 0);
const tie = (slide) => ({ ...emptyStep(), time: TIE, flags: slide ? SLIDE : 0 });

// ------------------------------------------------------------------------------------------ one track's steps ---
// the step whose note is still sounding at i (i itself if a note starts there), -1 none
export function headOf(t, i) {
  let j = i;
  while (j > 0 && t.steps[j].time === TIE) j--;
  return sounds(t.steps[j]) ? j : -1;
}
export function spanOf(t, i) { let n = 1; while (i + n < t.len && t.steps[i + n].time === TIE) n++; return n; }
// the note at i n steps long (up to the next note, or the track's end); -> what it became
export function setSpan(t, i, n) {
  const old = spanOf(t, i);
  let max = 1; while (i + max < t.len && !sounds(t.steps[i + max])) max++;
  n = Math.max(1, Math.min(max, n));
  for (let j = 1; j < Math.max(n, old); j++) t.steps[i + j] = j < n ? tie(t.steps[i].flags & SLIDE) : emptyStep();
  return n;
}
function clearAt(t, i) { const n = spanOf(t, i); for (let j = 0; j < n; j++) t.steps[i + j] = emptyStep(); }
// room for a new note at i: one held over it ends there
function open(t, i) {
  const h = headOf(t, i);
  if (h >= 0 && h < i) setSpan(t, h, i - h);
  if (!sounds(t.steps[i])) t.steps[i] = emptyStep();
}
// notes that start together are one step: one length, one velocity, up to four. false: full
export function putNote(t, i, p, { len = 1, vel = 0, like = null } = {}) {
  const s = t.steps[i];
  if (sounds(s) && s.n) {
    if (s.note.slice(0, s.n).includes(p)) return true;
    if (s.n >= 4) return false;
    const a = [...s.note.slice(0, s.n), p].sort((x, y) => x - y);
    s.n = a.length; s.note = [0, 1, 2, 3].map((k) => a[k] || 0);
    return true;
  }
  open(t, i);
  t.steps[i] = { ...emptyStep(), ...(like ? { flags: like.flags, vel: like.vel, prob: like.prob } : { vel }), n: 1, note: [p, 0, 0, 0] };
  setSpan(t, i, len);
  return true;
}
export function takeNote(t, i, p) {
  const s = t.steps[i], a = s.note.slice(0, s.n).filter((x) => x !== p);
  if (a.length === s.n) return;
  if (!a.length && !s.hit) { clearAt(t, i); return; }
  s.n = a.length; s.note = [0, 1, 2, 3].map((k) => a[k] || 0);
}
// notes [{ i, p }] taken out as they are, for a move or the clipboard: [{ i, p: [pitches], len, like }]
export function liftNotes(t, sel) {
  const by = new Map();
  for (const { i, p } of sel) if (sounds(t.steps[i]) && t.steps[i].note.slice(0, t.steps[i].n).includes(p)) by.set(i, [...(by.get(i) || []), p]);
  return [...by].sort((a, b) => a[0] - b[0]).map(([i, p]) => ({ i, p, len: spanOf(t, i), like: copy(t.steps[i]) }));
}
// .. and put down di steps and dp semitones away -> the new selection, null when a step would hold more than four
export function dropNotes(t, lifted, di, dp) {
  const out = [];
  for (const g of lifted)
    for (const p of g.p) {
      const i = g.i + di, q = p + dp;
      if (i < 0 || i >= t.len || q < 0 || q > 127 || !putNote(t, i, q, { len: g.len, like: g.like })) return null;
      out.push({ i, p: q });
    }
  return out;
}
export function moveNotes(t, sel, di, dp) {
  const was = t.steps.map(copy), g = liftNotes(t, sel);
  for (const x of g) for (const p of x.p) takeNote(t, x.i, p);
  const out = dropNotes(t, g, di, dp);
  if (!out) t.steps = was;
  return out;
}
export function setFlag(t, i, f, on) {
  const s = t.steps[i]; s.flags = on ? s.flags | f : s.flags & ~f;
  if (f === SLIDE) for (let j = 1, n = spanOf(t, i); j < n; j++) t.steps[i + j].flags = on ? SLIDE : 0;   // (a held note slides from its last step)
}
export const repeatsOf = (s) => (s.flags >> 3 & 3) + 1;
export function setRepeats(s, n) { s.flags = s.flags & ~RATCH | Math.max(0, Math.min(3, n - 1)) << 3; }
// chance: 0..100, or 102..112 a condition; stored 0 for always and 101 for never
export const chanceOf = (s) => (s.prob === 0 ? 100 : s.prob === 101 ? 0 : s.prob);
export function setChance(s, v) { s.prob = toChance(v); }
export const velOf = (s) => s.vel || 96;                // (a step that says nothing plays at 96: seq.c)

// the track's steps written out to n steps, its loop repeated as it plays
export function unroll(t, n) {
  n = Math.min(K.TSTEP, n);
  for (let i = t.len; i < n; i++) t.steps[i] = copy(t.steps[i % t.len]);
  if (n > t.len) t.len = n;
}
export function setLen(t, n) {
  unroll(t, n);
  t.len = Math.max(1, Math.min(K.TSTEP, n)); t.steps.length = t.len;
}

// n bars of a track as they play, for the clipboard: a note held over from the bar before is not theirs (Dec 28)
export function liftBars(t, at, n) {
  const out = Array.from({ length: n * BAR }, (_, i) => copy(t.steps[(at * BAR + i) % t.len]));
  for (let i = 0; i < out.length && out[i].time === TIE; i++) out[i] = emptyStep();
  return out;
}
// .. and put over the bars from `at` on. What is held into them ends there, and so does what was held out of them. A track
// that repeats is written out over the song's `total` bars first, unless it plays just that already
export function putBars(t, at, steps, total) {
  const a = at * BAR, m = steps.length, held = t.steps[(a + m) % t.len].time === TIE;
  if (!held && steps.every((s, i) => JSON.stringify(s) === JSON.stringify(t.steps[(a + i) % t.len]))) return false;
  unroll(t, Math.max(total * BAR, a + m));
  steps.forEach((s, i) => { t.steps[a + i] = copy(s); });
  for (let i = a + m; i < t.len && t.steps[i].time === TIE; i++) t.steps[i] = emptyStep();
  return true;
}

// ---------------------------------------------------------------------------------------------------- drums ---
// lanes: the firmware's 27 [note, hit or -1]; laneOf: the lane each note shows on (ow_ui.c ow_lset, ow_lacc)
export function lanesOf(s, lanes, laneOf) {
  const on = new Set();
  if (s.time !== NOTE) return on;
  lanes.forEach(([, h], L) => { if (h >= 0 && s.hit >> h & 1) on.add(L); });
  for (let k = 0; k < s.n; k++) on.add(laneOf[s.note[k]]);
  return on;
}
// what the drum of lane L plays on step s: { note, acc, chance, roll, vel }, null when it does not; and one of its values
// set, the step's other drums as they are (Dec 28)
export const laneGet = (s, L, laneOf) => (s.time === NOTE ? drumsOf(s).find((h) => laneOf[h.note] === L) || null : null);
export function laneSet(s, L, laneOf, v) {
  const d = drumsOf(s), mine = d.filter((h) => laneOf[h.note] === L);
  if (mine.length) { mine.forEach((h) => Object.assign(h, v)); setDrums(s, d); }
}
export const laneChance = (h) => (h.chance === 0 ? 100 : h.chance === 101 ? 0 : h.chance);
export const toChance = (v) => (v >= 102 ? v : v >= 100 ? 0 : v <= 0 ? 101 : v);
export function setLane(t, i, L, on, lanes, laneOf, vel = 0) {
  const [n, h] = lanes[L]; let s = t.steps[i];
  if (s.time !== NOTE) { if (!on) return true; open(t, i); s = t.steps[i]; }
  const fresh = !sounds(s);
  if (!fresh) {                                         // (a drum put on is plain, the others stay as they are)
    const d = drumsOf(s), has = d.some((h) => laneOf[h.note] === L);
    if (on === has) return true;
    if (on && h < 0 && s.n >= 4) return false;
    const left = on ? [...d, { note: n, acc: false, chance: 0, roll: 1, vel: s.vel || 96 }] : d.filter((h) => laneOf[h.note] !== L);
    if (left.length) setDrums(s, left); else t.steps[i] = emptyStep();
    return true;
  }
  if (on) {
    if (h >= 0) s.hit |= 1 << h;
    else { s.note[0] = n; s.n = 1; }
    s.vel = vel;
  }
  return true;
}
export const laneAccent = (s, L, laneOf) => !!laneGet(s, L, laneOf)?.acc;
export const setLaneAccent = (s, L, on, laneOf) => laneSet(s, L, laneOf, { acc: !!on });

// ------------------------------------------------------------------------------------- bars and the arrangement ---
export const trackBars = (t) => Math.ceil(t.len / BAR);
export const secs = (song) => (song.arr ? song.arr.sec.map((s, i) => ({ ...s, i })).filter((s) => s.len) : []);
export const songLen = (song) => Math.max(1, ...song.tracks.map(trackBars), ...secs(song).map((s) => s.start + s.len));
export const playedBars = (song) => (song.arr ? song.arr.row.slice(0, song.arr.nrow).reduce((n, r) => n + song.arr.sec[r.sec].len * r.rep, 0) : 0);
export function arrRaw(a) {
  const b = [];
  for (let i = 0; i < NSEC; i++) { const s = a.sec[i]; b.push(s.start, s.len, s.name, 0); }
  for (let i = 0; i < NROW; i++) { const r = a.row[i]; b.push(r.sec, r.rep, r.mute, r.flags); }
  return Uint8Array.from([...b, a.nrow, a.end, a.mode, 0]);
}
const freeSec = () => ({ start: 0, len: 0, name: 0 }), freeRow = () => ({ sec: 0, rep: 1, mute: 0, flags: 0 });
export const newArr = () => ({ sec: Array.from({ length: NSEC }, freeSec), row: Array.from({ length: NROW }, freeRow), nrow: 0, end: 0, mode: 0 });
export const cloneArr = (a) => ({ sec: a.sec.map((s) => ({ ...s })), row: a.row.map((r) => ({ ...r })), nrow: a.nrow, end: a.end, mode: a.mode });

// knob moves recorded on the FM-1 sit on a track's first 64 steps: they move with their bars, off the end they go
function shiftMotion(song, k, f) {
  const m = song.motion, out = [];
  for (let e = 2; e + 2 < m.length; e += 3) {
    if (m[e] >> 6 !== k) { out.push(m[e], m[e + 1], m[e + 2]); continue; }
    const s = f(m[e] & 63);
    if (s >= 0 && s < 64) out.push(k << 6 | s, m[e + 1], m[e + 2]);
  }
  song.motion = [m[0], out.length / 3, ...out];
}
// n bars put in at bar `at`; from(i): the bar the i-th new one is a copy of (null: empty). A track that repeats and
// would play the same without them stays as it is
export function insertBars(song, at, n, from = null) {
  const total = songLen(song), a = at * BAR, m = n * BAR;
  if (total + n > MAXBARS) throw new Error("FULL");
  song.tracks.forEach((t, k) => {
    if (from && at >= total && t.len <= a && Array.from({ length: n }, (_, i) => (at + i - from(i)) * BAR % t.len === 0).every(Boolean)) return;
    unroll(t, total * BAR);
    const put = [];
    for (let i = 0; i < n; i++) for (let j = 0; j < BAR; j++) put.push(from ? copy(t.steps[from(i) * BAR + j]) : emptyStep());
    t.steps.splice(a, 0, ...put); t.len = t.steps.length = total * BAR + m;
    shiftMotion(song, k, (s) => (s >= a ? s + m : s));
  });
  if (song.arr) for (const s of song.arr.sec) if (s.len) { if (s.start >= at) s.start += n; else if (s.start + s.len > at) s.len += n; }
}
export function deleteBars(song, at, n) {
  const total = songLen(song), a = at * BAR, m = n * BAR;
  song.tracks.forEach((t, k) => {
    if (t.len <= a && m % t.len === 0) return;
    if (t.len > a || at + n < total) {
      unroll(t, total * BAR);
      t.steps.splice(a, m);
      if (!t.steps.length) t.steps = Array.from({ length: BAR }, emptyStep);
      t.len = t.steps.length;
      if (t.steps[0].time === TIE) t.steps[0] = emptyStep();
      shiftMotion(song, k, (s) => (s < a ? s : s < a + m ? -1 : s - m));
    }
  });
  if (song.arr) for (const s of song.arr.sec) if (s.len) {
    const e = s.start + s.len, lost = Math.max(0, Math.min(e, at + n) - Math.max(s.start, at));
    s.len -= lost; if (s.start >= at + n) s.start -= n; else if (s.start > at) s.start = at;
    if (!s.len) Object.assign(s, freeSec());
  }
}
// the song's bars become section A when it has none yet
export function ensureArr(song) {
  if (!song.arr) song.arr = newArr();
  if (!secs(song).length) song.arr.sec[0] = { start: 0, len: songLen(song), name: NEXTNAME[0] };
}
// a new section after the rest: a copy of section `of` or as many empty bars; it goes on the end of the song too -> its index
export function addSection(song, of, blank) {
  const had = secs(song).length > 0, L = had ? song.arr.sec[of].len : songLen(song);
  if (songLen(song) + L > MAXBARS) throw new Error("FULL");
  if (had && secs(song).length >= NSEC) throw new Error("SECTIONS");
  ensureArr(song);
  const a = song.arr, src = a.sec[had ? of : 0], at = songLen(song), start = src.start;
  insertBars(song, at, L, blank ? null : (i) => start + i);
  const i = a.sec.findIndex((s) => !s.len);
  a.sec[i] = { start: at, len: L, name: NEXTNAME[i] };
  if (!had) { a.nrow = 0; addRow(song, 0); }
  if (a.nrow < NROW) addRow(song, i);
  return i;
}
export function setSectionLen(song, i, n) {
  const s = song.arr.sec[i], was = s.len, start = s.start;
  n = Math.max(1, Math.min(MAXBARS, n));
  if (n > was) { insertBars(song, start + was, n - was, (j) => start + j % was); s.len = n; }
  else if (n < was) deleteBars(song, start + n, was - n);
}
export function deleteSection(song, i) {
  const a = song.arr, s = a.sec[i], shared = secs(song).some((x) => x.i !== i && x.start < s.start + s.len && x.start + x.len > s.start);
  if (secs(song).length === 1) { song.arr = null; return; }     // (the last one: the song is its bars again)
  const { start, len } = s;
  a.sec[i] = freeSec();
  if (!shared) deleteBars(song, start, len);
  const rows = a.row.slice(0, a.nrow).filter((r) => r.sec !== i);
  a.nrow = rows.length; a.row = [...rows, ...Array.from({ length: NROW - rows.length }, freeRow)];
}
export function addRow(song, sec, at = song.arr.nrow) {
  const a = song.arr; if (a.nrow >= NROW) return false;
  a.row.splice(at, 0, { ...freeRow(), sec }); a.row.length = NROW; a.nrow++; a.mode = 0;
  return true;
}
export function removeRow(song, r) { const a = song.arr; a.row.splice(r, 1); a.row.push(freeRow()); a.nrow--; }
export function moveRow(song, r, to) { const a = song.arr; if (to < 0 || to >= a.nrow) return r; a.row.splice(to, 0, a.row.splice(r, 1)[0]); return to; }
// a block out of the song; a section no other block plays goes with it. One plain block left: the song is a loop again
// -> the block to show now (-1: the loop)
export function removeBlock(song, r) {
  const a = song.arr, i = a.row[r].sec;
  removeRow(song, r);
  if (!a.row.slice(0, a.nrow).some((x) => x.sec === i)) deleteSection(song, i);
  const b = song.arr; if (!b) return -1;
  const o = b.row[0];
  if (b.nrow === 1 && secs(song).length === 1 && o.rep === 1 && !o.mute && !o.flags && b.sec[o.sec].len === songLen(song)) { song.arr = null; return -1; }
  return Math.min(r, b.nrow - 1);
}
// block r gets a section of its own, the same to begin with -> the section
export function splitBlock(song, r) {
  const a = song.arr, was = a.row[r].sec, n = a.nrow, i = addSection(song, was, false);
  if (a.nrow > n) removeRow(song, n);
  a.sec[i].name = a.sec[was].name; a.row[r].sec = i;
  return i;
}

// the song as encodeSong wants it
export const seal = (song) => ({ ...song, arr: song.arr ? { ...song.arr, raw: arrRaw(song.arr) } : null });
// what the player gets: one section round and round (sec), or the song from row `row` -> { song, sec, off } (off: the
// row its first one is). FM-1s never see this
export function forPlay(song, { sec = -1, row = 0 } = {}) {
  let a = song.arr ? cloneArr(song.arr) : newArr(), off = 0;
  if (sec >= 0 || !a.nrow) {
    if (!a.sec.some((s) => s.len)) a.sec[0] = { start: 0, len: songLen(song), name: 0 };
    a.mode = 1; sec = Math.max(0, sec);
  } else {
    a.mode = 0;
    const rows = a.row.slice(0, a.nrow);
    if (a.end === 2) a.end = 0;                       // (NEXT SONG: there is no next one here)
    if (row > 0 && row < rows.length) {
      off = row;
      const list = a.end === 1 ? [...rows.slice(row), ...rows.slice(0, row)] : rows.slice(row);
      a.nrow = list.length; a.row = [...list, ...Array.from({ length: NROW - list.length }, freeRow)];
    }
  }
  return { song: seal({ ...song, arr: a }), sec, off };
}

// a MIDI file's parts onto the four tracks: its drums (channel 10) on the drum track, then the fullest parts -> map for importMidi
export function autoMap(midi, song) {
  const map = [-1, -1, -1, -1], dk = song.tracks.findIndex((t) => t.engine === K.ENGI_DRUM);
  const dr = midi.tracks.findIndex((x) => x.channel === 9);
  if (dk >= 0) map[dk] = dr;
  const rest = midi.tracks.map((x, i) => ({ i, n: x.notes.length, low: x.notes.reduce((s, y) => s + y.note, 0) / x.notes.length }))
    .filter((x) => x.i !== dr).sort((a, b) => b.n - a.n).slice(0, dk >= 0 ? 3 : 4).sort((a, b) => a.low - b.low);
  let j = 0; for (let k = 0; k < 4; k++) if (k !== dk && rest[j]) map[k] = rest[j++].i;
  return map;
}
