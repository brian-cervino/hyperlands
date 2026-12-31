// SPDX-License-Identifier: GPL-3.0-only
// Hyperlands (Dec 18): a song as the FM-1 stores it (firmware/src/ow_song.c, the OWS1 record), read and written here
// for the installer page's song tools: setlists (the songs' order, one song to a file and back, delete), MIDI export
// (a Standard MIDI File of a song, as it plays) and MIDI import (a .mid file's notes into a song's steps, on the
// sounds of a song already saved). tests: web/test_songs.mjs against tests/song_fixture.c (the firmware's own code).

// the firmware's constants (song_fixture make prints them; the test checks these)
export const K = {
  P_SLEN: 29, P_SDIV: 30, P_SSWING: 31, P_SGATE: 32, G_BPM: 0, G_SWING: 1, PROJ_NAME_LEN: 12, FM6_PACKED: 128,
  ENGI_DRUM: 10, ENGI_FM6: 12, TSTEP: 1024, NTRK: 4, STEP_SIZE: 11, NLANE: 8, MOTION_MAX: 128, OWS_MAX: 28672,
  DRUM_LANE_NOTE: [36, 38, 39, 42, 46, 45, 37, 56],
};
const ST_NOTE = 0, ST_TIE = 1, ST_REST = 2;
const SF_ACCENT = 1, SF_SLIDE = 2, SF_RATCH_SH = 3;
const ARR_NSEC = 8, ARR_NROW = 32, ARR_SIZE = ARR_NSEC * 4 + ARR_NROW * 4 + 4;
// a step of each division, in MIDI ticks at 96 a quarter (fx.c div_samples: N_DIV 1/4 1/8 1/16 1/32 8T 16T 1/2 1/1 2BAR 4BAR)
export const PPQ = 96;
const DIV_TICKS = [96, 48, 24, 12, 32, 16, 192, 384, 768, 1536];

export const emptyStep = () => ({ note: [0, 0, 0, 0], n: 0, time: 0, flags: 0, vel: 0, hit: 0, acc: 0, prob: 0 });
const stepBytes = (s) => [s.note[0], s.note[1], s.note[2], s.note[3], s.n, s.time, s.flags, s.vel, s.hit, s.acc, s.prob];
const stepOf = (b) => ({ note: [b[0], b[1], b[2], b[3]], n: b[4], time: b[5], flags: b[6], vel: b[7], hit: b[8], acc: b[9], prob: b[10] });
// (Dec 28) each drum of a step with its own accent, chance, repeats and velocity (firmware/src/ow_dset.c): where they
// differ, s.ds holds 3 bytes for each drum that is not plain, as the song record's 'S' block does; it is replaced, never
// changed in place (copies of a step share it). s.prob is 0 then.
export const DS_SETS = 143, DS_BYTES = 1024;
export function drumsOf(s) {   // ds_open: [{ note, acc, chance (as s.prob), roll, vel }], its notes, then its hits
  const out = [], all = !!(s.flags & SF_ACCENT), ds = s.ds;
  const add = (note, acc) => {
    if (out.some((h) => h.note === note)) return;
    const h = { note, acc: all || acc, chance: ds ? 0 : s.prob, roll: ds ? 1 : (s.flags >> SF_RATCH_SH & 3) + 1, vel: s.vel || 96 };
    if (ds) for (let j = 0; j < ds.length; j += 3) if ((ds[j] & 127) === note) { h.acc = ds[j] > 127; h.chance = ds[j + 1] & 127; h.roll = 1 + (ds[j + 1] >> 7) + 2 * (ds[j + 2] >> 7); h.vel = ds[j + 2] & 127; }
    out.push(h);
  };
  for (let i = 0; i < s.n && i < 4; i++) add(s.note[i] & 127, false);
  for (let l = 0; l < K.NLANE; l++) if (s.hit >> l & 1) add(K.DRUM_LANE_NOTE[l], !!(s.acc >> l & 1));
  return out;
}
export function setDrums(s, d) {   // ds_close: the step plays the drums d, written the plainest way
  const hit = (h) => K.DRUM_LANE_NOTE.indexOf(h.note), notes = d.filter((h) => hit(h) < 0).slice(0, 4);
  let vel = d[0].vel, best = 0;
  for (const h of d) { const c = d.filter((x) => x.vel === h.vel).length; if (c > best) { best = c; vel = h.vel; } }
  const alike = d.every((h) => h.roll === d[0].roll && h.chance === d[0].chance && h.vel === d[0].vel), nacc = notes.some((h) => h.acc), all = d.every((h) => h.acc);
  const own = !alike || (nacc && !all);
  s.note = [0, 1, 2, 3].map((k) => notes[k]?.note || 0); s.n = notes.length; s.hit = s.acc = 0;
  for (const h of d) if (hit(h) >= 0) { s.hit |= 1 << hit(h); if (h.acc) s.acc |= 1 << hit(h); }
  s.vel = vel; s.flags = s.flags & ~(SF_ACCENT | 3 << SF_RATCH_SH) | (own ? 0 : (nacc ? SF_ACCENT : 0) | d[0].roll - 1 << SF_RATCH_SH); s.prob = own ? 0 : d[0].chance;
  delete s.ds;
  if (own) s.ds = d.filter((h) => h.roll > 1 || h.chance || h.vel !== vel || (h.acc && hit(h) < 0))
    .flatMap((h) => [h.note | (h.acc ? 128 : 0), h.chance | (h.roll - 1 & 1) << 7, h.vel | (h.roll - 1 & 2) << 6]);
}
const canon = (s) => (s.n ? s : { ...s, note: [0, 0, 0, 0] });
function kind(s) {   // 1 empty, 2 rest, 3 tie (all else 0), 0 anything else (ow_song.c ows_kind)
  const b = stepBytes(canon(s));
  for (let i = 0; i < b.length; i++) if (b[i] && i !== 5) return 0;
  return s.time === 0 ? 1 : s.time === ST_REST ? 2 : s.time === ST_TIE ? 3 : 0;
}

// ---------------------------------------------------------------------------------------------- the record ---
function stepsGet(b, o, n) {   // ows_steps_get: n steps from b at o -> { steps, end }
  const steps = [];
  while (steps.length < n) {
    if (o >= b.length) throw new Error("Song damaged (steps)");
    const c = b[o++];
    if (c < 0x80) {
      const k = c >> 5, r = (c & 31) + 1;
      if (!k || k > 3 || steps.length + r > n) throw new Error("Song damaged (a run)");
      for (let i = 0; i < r; i++) steps.push({ ...emptyStep(), time: k === 2 ? ST_REST : k === 3 ? ST_TIE : 0 });
    } else {
      if (o >= b.length) throw new Error("Song damaged (a step)");
      const m = (c & 0x7f) | b[o++] << 7, v = new Array(K.STEP_SIZE).fill(0);
      for (let j = 0; j < K.STEP_SIZE; j++) if (m >> j & 1) { if (o >= b.length) throw new Error("Song damaged"); v[j] = b[o++]; }
      steps.push(stepOf(v));
    }
  }
  return { steps, end: o };
}
function stepsPut(out, steps) {   // ows_steps_put
  let i = 0;
  while (i < steps.length) {
    const c = canon(steps[i]), k = kind(c);
    if (k) {
      let r = 1;
      while (i + r < steps.length && r < 32 && kind(canon(steps[i + r])) === k) r++;
      out.push(k << 5 | (r - 1)); i += r;
    } else {
      const v = stepBytes(c); let m = 0;
      v.forEach((x, j) => { if (x) m |= 1 << j; });
      out.push(0x80 | (m & 0x7f), m >> 7, ...v.filter((x) => x)); i++;
    }
  }
}
// a record -> { name, g, mch, tracks: [{ engine, preset, fm, len, values (by the record's index), fm6, steps }],
// motion: [on, count, ...], drums ('D' block bytes or null), arr (parsed or null), np, ng }
export function decodeSong(bytes) {
  const b = bytes instanceof Uint8Array ? bytes : Uint8Array.from(bytes);
  const dv = new DataView(b.buffer, b.byteOffset, b.byteLength), rd16 = (o) => b[o] | b[o + 1] << 8;
  if (b.length < 8 + K.PROJ_NAME_LEN || !markOfSong(b) || b[4] !== 1) throw new Error("Not a {{name}} song");
  if (markOfSong(b) !== OWN.mark) throw notOurs(markOfSong(b) === HL_MARK ? "Hyperlands" : "");
  const np = b[5], ng = b[6];
  let o = 8 + K.PROJ_NAME_LEN;
  const name = String.fromCharCode(...b.subarray(8, o)).replace(/\0.*$/s, "");
  const g = []; for (let i = 0; i < ng; i++, o += 2) g.push(dv.getInt16(o, true));
  const mch = Array.from(b.subarray(o, o + K.NTRK)); o += K.NTRK;
  const tracks = [];
  for (let k = 0; k < K.NTRK; k++) {
    if (o + 5 > b.length) throw new Error("Song damaged (a track)");
    const engine = b[o], preset = b[o + 1], fm = b[o + 2] & 1, len = rd16(o + 3), nm = (np + 7) >> 3;
    if (!len || len > K.TSTEP) throw new Error("Song damaged (a length)");
    let v = o + 5 + nm;
    const values = [];
    for (let i = 0; i < np; i++) values.push(b[o + 5 + (i >> 3)] >> (i & 7) & 1 ? b[v++] - 64 : 0);
    o = v;
    const fm6 = fm ? b.slice(o, o + K.FM6_PACKED) : null; if (fm) o += K.FM6_PACKED;
    const s = stepsGet(b, o, len); o = s.end;
    tracks.push({ engine, preset, fm, len, values, fm6, steps: s.steps });
  }
  if (o + 2 > b.length || o + 2 + 3 * b[o + 1] > b.length) throw new Error("Song damaged (automation)");
  const motion = Array.from(b.subarray(o, o + 2 + 3 * b[o + 1])); o += motion.length;
  let drums = null, arr = null;
  if (o + 2 <= b.length && b[o] === 0x44) {   // 'D': the drums' own values
    const m = b[o + 1]; let e = o + 2;
    for (let k = 0; k < K.NTRK; k++) if (m >> k & 1) e += 24;
    drums = b.slice(o, e); o = e;
  }
  if (o + 1 + ARR_SIZE <= b.length && b[o] === 0x41) {   // 'A': the arrangement (ow_arr.c arr_t)
    const a = b.slice(o + 1, o + 1 + ARR_SIZE), R = ARR_NSEC * 4;
    // (Dec 29) rows whose section was taken away, in songs saved before 1.1: out, as the firmware does when it loads one
    for (let r = Math.min(a[ARR_SIZE - 4], ARR_NROW) - 1; r >= 0; r--) if (!a[(a[R + r * 4] % ARR_NSEC) * 4 + 1]) { a.copyWithin(R + r * 4, R + r * 4 + 4, R + ARR_NROW * 4); a[ARR_SIZE - 4]--; }
    arr = {
      sec: Array.from({ length: ARR_NSEC }, (_, i) => ({ start: a[i * 4], len: a[i * 4 + 1], name: a[i * 4 + 2] })),
      row: Array.from({ length: ARR_NROW }, (_, i) => { const p = ARR_NSEC * 4 + i * 4; return { sec: a[p], rep: a[p + 1], mute: a[p + 2], flags: a[p + 3] }; }),
      nrow: a[ARR_SIZE - 4], end: a[ARR_SIZE - 3], mode: a[ARR_SIZE - 2], raw: a.slice(),
    };
    o += 1 + ARR_SIZE;
  }
  // 'N': which of the user's sounds each track plays (its name and colour; the sound itself is in the track)
  const users = b[o] === 0x4e && o + 1 + 3 * K.NTRK <= b.length ? b.slice(o, o + 1 + 3 * K.NTRK) : null;
  if (users) o += users.length;
  // 'F': the drums' own effect amounts, a mask of the tracks that have any, then 32 bytes each (0x80 not set: 24)
  let drumfx = null;
  if (o + 2 <= b.length && b[o] === 0x46) {
    const m = b[o + 1]; let e = o + 2;
    for (let k = 0; k < K.NTRK; k++) if (m >> k & 1) e += m & 0x80 ? 32 : 24;
    if (e <= b.length) { drumfx = b.slice(o, e); o = e; }
  }
  // 'S': the sets of drums with settings of their own, then the steps that have one (ow_song.c ds_song_put)
  if (o + 2 <= b.length && b[o] === 0x53) {
    const sets = []; let e = o + 2, bad = false;
    for (let i = 0; i < b[o + 1] && !bad; i++) { const n = b[e] * 3; bad = !n || n > 36 || e + 1 + n > b.length; if (!bad) sets.push(Array.from(b.subarray(e + 1, e + 1 + n))); e += 1 + n; }
    if (!bad && e + 2 <= b.length)
      for (let n = rd16(e), q = e + 2; n-- && q + 3 <= b.length; q += 3) {
        const at = rd16(q), s = tracks[at >> 10 & 3].steps[at % K.TSTEP];
        if (s && sets[b[q + 2]] && s.time === ST_NOTE && (s.n || s.hit) && !s.prob) s.ds = sets[b[q + 2]];
      }
  }
  return { name, sel: b[7], g, mch, tracks, motion, drums, arr, users, drumfx, np, ng };
}
// the song -> a record (ows_encode's layout), the arrangement left out when song.arr is null
export function encodeSong(song) {
  const out = [...OWN.mark].map((c) => c.charCodeAt(0)).concat(0x31, 1, song.np, song.ng, song.sel | 0);   // (its firmware's mark: "OWS1")
  const nm = (song.name || "").toUpperCase().replace(/[^\x20-\x7e]/g, "").slice(0, K.PROJ_NAME_LEN);
  for (let i = 0; i < K.PROJ_NAME_LEN; i++) out.push(i < nm.length ? nm.charCodeAt(i) : 0);
  for (let i = 0; i < song.ng; i++) { const v = song.g[i] & 0xffff; out.push(v & 255, v >> 8); }
  out.push(...song.mch);
  for (const t of song.tracks) {
    const len = Math.max(1, Math.min(K.TSTEP, t.len));
    out.push(t.engine, t.preset, t.fm6 ? 1 : 0, len & 255, len >> 8);
    const mask = new Array((song.np + 7) >> 3).fill(0), vals = [];
    for (let i = 0; i < song.np; i++) {
      const v = i === K.P_SLEN ? 0 : t.values[i] | 0;
      if (v < -64 || v > 191) throw new Error("A value the song cannot hold");
      if (v) { mask[i >> 3] |= 1 << (i & 7); vals.push(v + 64); }
    }
    out.push(...mask, ...vals);
    if (t.fm6) out.push(...t.fm6);
    const st = t.steps.slice(0, len); while (st.length < len) st.push(emptyStep());
    stepsPut(out, st);
  }
  out.push(...song.motion);
  if (song.drums) out.push(...song.drums);
  if (song.arr) out.push(0x41, ...song.arr.raw);
  if (song.users) out.push(...song.users);
  if (song.drumfx) out.push(...song.drumfx);
  const num = new Map(), refs = [];
  song.tracks.forEach((t, k) => t.steps.slice(0, Math.min(K.TSTEP, t.len)).forEach((s, i) => {
    if (!s.ds?.length || s.prob || s.time !== ST_NOTE || !(s.n || s.hit)) return;
    const key = s.ds.join(); if (!num.has(key)) num.set(key, { i: num.size, ds: s.ds });
    refs.push((k << 10 | i) & 255, (k << 10 | i) >> 8, num.get(key).i);
  }));
  if (num.size) {
    const sets = [...num.values()].flatMap(({ ds }) => [ds.length / 3, ...ds]), n = refs.length / 3;
    if (num.size > DS_SETS || sets.length > DS_BYTES) throw new Error("More different drum hits than the FM-1 can hold");
    out.push(0x53, num.size, ...sets, n & 255, n >> 8, ...refs);
  }
  if (out.length > K.OWS_MAX) throw new Error("The song is too big for the FM-1 (64 bars of busy steps at most)");
  return Uint8Array.from(out);
}

// ------------------------------------------------------------------------------------------- MIDI export ---
const vlq = (n) => { const a = [n & 127]; while ((n >>= 7)) a.unshift(n & 127 | 128); return a; };
function mtrk(events) {   // events: [{ t, d: [bytes] }] -> an MTrk chunk
  events.sort((a, b) => a.t - b.t || a.o - b.o);
  const body = []; let last = 0;
  for (const e of events) { body.push(...vlq(e.t - last), ...e.d); last = e.t; }
  body.push(0, 0xff, 0x2f, 0);
  return [0x4d, 0x54, 0x72, 0x6b, body.length >>> 24, body.length >> 16 & 255, body.length >> 8 & 255, body.length & 255, ...body];
}
const textMeta = (type, s) => { const b = Array.from(s, (c) => c.charCodeAt(0) & 127); return [0xff, type, ...vlq(b.length), ...b]; };
// the bars as they play: [{ bar (material, 0-based), mute (bits) }]; the arrangement (SONG mode, rows) or the longest track
export function songBars(song) {
  const a = song.arr;
  if (a && a.mode === 0 && a.nrow) {
    const out = [];
    for (let r = 0; r < a.nrow; r++) {
      const row = a.row[r], sec = a.sec[row.sec % ARR_NSEC];
      if (!sec.len) continue;
      for (let p = 0; p < Math.max(1, row.rep); p++)
        for (let i = 0; i < sec.len; i++) out.push({ bar: sec.start + i, mute: row.mute & 15 });
    }
    if (out.length) return out;
  }
  const quarters = Math.max(...song.tracks.map((t) => t.len * DIV_TICKS[(t.values[K.P_SDIV] | 0) % 10] / PPQ));
  return Array.from({ length: Math.max(1, Math.ceil(quarters / 4)) }, (_, i) => ({ bar: i, mute: 0 }));
}
// a song -> a Standard MIDI File (format 1, 96 ticks a quarter): a tempo track, then a track for each of the four with
// notes, on its MIDI channel (the drums on 10); the arrangement played as written; ties, slides, ratchets, accents,
// swing and gate as the sequencer plays them; chance steps exported as written
export function exportMidi(song, opt = {}) {
  const bpm = Math.max(40, Math.min(240, song.g[K.G_BPM] || 120)), bars = songBars(song);
  const chunks = [mtrk([{ t: 0, o: 0, d: textMeta(3, song.name || "HYPERLANDS") },
    { t: 0, o: 1, d: [0xff, 0x51, 3, ...[16, 8, 0].map((s) => Math.round(60000000 / bpm) >> s & 255)] },
    { t: 0, o: 2, d: [0xff, 0x58, 4, 4, 2, 24, 8] }])];
  song.tracks.forEach((t, k) => {
    const drum = t.engine === K.ENGI_DRUM, ch = drum ? 9 : k;
    const per = DIV_TICKS[(t.values[K.P_SDIV] | 0) % 10], gate = Math.max(1, Math.min(127, t.values[K.P_SGATE] || 64));
    const swing = Math.min(100, (t.values[K.P_SSWING] | 0) + (song.g[K.G_SWING] | 0)), sw = Math.round(swing * per / 250);
    const ev = [], perBar = 4 * PPQ / per;   // (steps a bar: 16 at 1/16)
    let pos = 0, idx = 0;                    // the song's step count for this track, and its step in the track
    const startOf = (n) => n * per + (n & 1 ? sw : 0);
    const lenOf = (n) => per + (n & 1 ? -sw : sw);
    for (const { bar, mute } of bars) {
      for (let j = 0; j < perBar; j++, pos++) {
        idx = Math.round(bar * perBar + j) % t.len;
        const s = t.steps[idx];
        if (mute >> k & 1 || !s || s.time !== ST_NOTE || (!s.n && !s.hit) || s.prob === 101) continue;
        // the chain: ties after it (on the track, wrapping), a slide holds into the next step
        let span = 1;
        while (span < t.len && t.steps[(idx + span) % t.len]?.time === ST_TIE) span++;
        const hold = !!(s.flags & SF_SLIDE);
        const t0 = startOf(pos), last = pos + span - 1;
        const notes = drumsOf(s).filter((h) => h.chance !== 101).map((h) => [h.note, h.acc ? 127 : s.vel || s.ds ? h.vel : 100, h.roll]);
        for (const hits of [...new Set(notes.map((x) => x[2]))]) for (let h = 0; h < hits; h++) {
          const part = Math.floor(lenOf(pos) / hits), a = t0 + h * part;
          const end = hits > 1 ? a + Math.max(1, Math.floor(part * gate / 128))
            : hold ? startOf(last + 1) + 1 : startOf(last) + Math.max(1, Math.floor(lenOf(last) * gate / 128));
          for (const [n, v, r] of notes) {
            if (r !== hits) continue;
            ev.push({ t: a, o: 1, d: [0x90 | ch, n & 127, Math.max(1, Math.min(127, v))] });
            ev.push({ t: end, o: 0, d: [0x80 | ch, n & 127, 0] });
          }
        }
      }
    }
    if (!ev.length && !opt.allTracks) return;
    ev.push({ t: 0, o: -1, d: textMeta(3, drum ? `T${k + 1} DRUMS` : `T${k + 1}`) });
    chunks.push(mtrk(ev));
  });
  const head = [0x4d, 0x54, 0x68, 0x64, 0, 0, 0, 6, 0, 1, 0, chunks.length, 0, PPQ];
  return Uint8Array.from([...head, ...chunks.flat()]);
}

// ------------------------------------------------------------------------------------------- MIDI import ---
// a Standard MIDI File -> { ppq, bpm, tracks: [{ name, channel, notes: [{ t, len, note, vel }] }] } (format 0 split by
// channel; running status; note-on at velocity 0 as an off)
export function parseMidi(bytes) {
  const b = bytes instanceof Uint8Array ? bytes : Uint8Array.from(bytes);
  const u32 = (o) => (b[o] << 24 | b[o + 1] << 16 | b[o + 2] << 8 | b[o + 3]) >>> 0, u16 = (o) => b[o] << 8 | b[o + 1];
  if (b.length < 14 || u32(0) !== 0x4d546864) throw new Error("Not a MIDI file");
  const ntr = u16(10), div = u16(12);
  if (div & 0x8000) throw new Error("This MIDI file uses SMPTE time, which isn't supported");
  let o = 8 + u32(4), bpm = 0;
  const out = [];
  for (let n = 0; n < ntr && o + 8 <= b.length; n++) {
    if (u32(o) !== 0x4d54726b) { o += 8 + u32(o + 4); n--; continue; }
    const end = Math.min(b.length, o + 8 + u32(o + 4));
    let p = o + 8, t = 0, run = 0, name = "";
    const open = new Map(), byCh = new Map();
    const vl = () => { let v = 0, c; do { c = b[p++]; v = v << 7 | c & 127; } while (c & 128 && p < end); return v; };
    while (p < end) {
      t += vl();
      let st = b[p];
      if (st & 0x80) p++; else st = run;
      if (st === 0xff) {
        const type = b[p++], l = vl();
        if (type === 0x51 && !bpm && l === 3) bpm = 60000000 / (b[p] << 16 | b[p + 1] << 8 | b[p + 2]);
        if (type === 3 && !name) name = String.fromCharCode(...b.subarray(p, p + l));
        p += l; continue;
      }
      if (st === 0xf0 || st === 0xf7) { p += vl(); continue; }
      run = st;
      const ty = st & 0xf0, ch = st & 15, d1 = b[p], d2 = b[p + 1];
      p += ty === 0xc0 || ty === 0xd0 ? 1 : 2;
      if (ty === 0x90 && d2) {
        const key = ch << 8 | d1;
        if (!open.has(key)) open.set(key, { t, vel: d2 });
      } else if (ty === 0x80 || ty === 0x90) {
        const key = ch << 8 | d1, on = open.get(key);
        if (on) {
          open.delete(key);
          if (!byCh.has(ch)) byCh.set(ch, []);
          byCh.get(ch).push({ t: on.t, len: Math.max(1, t - on.t), note: d1, vel: on.vel });
        }
      }
    }
    for (const [ch, notes] of byCh) out.push({ name: name.trim(), channel: ch, notes: notes.sort((x, y) => x.t - y.t) });
    o = end;
  }
  return { ppq: div || 96, bpm: bpm ? Math.round(bpm) : 0, tracks: out.filter((x) => x.notes.length) };
}
// the MIDI parts picked for each track (map[k]: an index into midi.tracks, or -1: the track keeps its own steps) ->
// a new song on the template's sounds: the parts quantised to 1/16 (up to 4 notes a step, the loudest kept; held notes
// as ties), at most 64 bars; a drum track's kit notes onto its lanes, other notes as its keys; the tempo from the file;
// the arrangement left out (its bars were the template's)
export function importMidi(midi, template, map, name) {
  const song = { ...template, tracks: template.tracks.map((t) => ({ ...t, values: [...t.values], steps: t.steps.slice() })), g: [...template.g], arr: null };
  if (name != null) song.name = name;
  if (midi.bpm) song.g[K.G_BPM] = Math.max(40, Math.min(240, midi.bpm));
  const q = midi.ppq / 4;   // a 1/16 in the file's ticks
  map.forEach((m, k) => {
    if (m < 0 || !midi.tracks[m]) return;
    const t = song.tracks[k], drum = t.engine === K.ENGI_DRUM, notes = midi.tracks[m].notes;
    const last = notes.reduce((x, n) => Math.max(x, Math.round(n.t / q) + (drum ? 1 : Math.max(1, Math.round(n.len / q)))), 1);
    const len = Math.min(K.TSTEP, Math.max(16, Math.ceil(last / 16) * 16));
    const steps = Array.from({ length: len }, emptyStep), cand = Array.from({ length: len }, () => []);
    for (const n of notes) {
      const i = Math.round(n.t / q);
      if (i < len) cand[i].push(n);
    }
    for (let i = 0; i < len; i++) {
      if (!cand[i].length) continue;
      const s = steps[i];                              // (a new note where a held one was going: the hold ends here)
      const lanes = [], keys = [];
      for (const n of cand[i].sort((x, y) => y.vel - x.vel)) {
        const l = drum ? K.DRUM_LANE_NOTE.indexOf(n.note) : -1;
        if (l >= 0) { if (!lanes.some((x) => x.l === l)) lanes.push({ l, n }); }
        else if (!keys.some((x) => x.note === n.note) && keys.length < 4) keys.push(n);
      }
      s.time = ST_NOTE;
      s.n = keys.length;
      keys.sort((x, y) => x.note - y.note).forEach((n, j) => { s.note[j] = n.note; });
      s.vel = Math.max(...[...keys, ...lanes.map((x) => x.n)].map((n) => n.vel));
      for (const { l, n } of lanes) { s.hit |= 1 << l; if (n.vel >= 120) s.acc |= 1 << l; }
      if (!drum && keys.length) {   // held: ties to the longest's end, up to the next note
        const span = Math.max(1, Math.round(Math.max(...keys.map((n) => n.len)) / q));
        for (let j = 1; j < span && i + j < len && !cand[i + j].length; j++) steps[i + j] = { ...emptyStep(), time: ST_TIE };
      }
    }
    t.len = len;
    t.values[K.P_SLEN] = len;
    t.values[K.P_SDIV] = 2;   // (1/16)
    t.steps = steps;
  });
  return song;
}

// ------------------------------------------------------------------------- the songs on the FM-1 (setlists) ---
// (the backup protocol, web/fm1backup.js: LIST / GET / PUT; ids 40..71 = U01..U32; PUT op 4 deletes a song)
import { BACKUP_CMD, bkManifest, bkU32, bkR32, bkUnpack, bkPack, bkCrc, SONG_ID0, SONG_SLOTS, OWN, HL_MARK, markOfSong, notOurs } from "./fm1backup.js";
const CHUNK = 256;
function songCheck(rc) {
  if (rc) throw new Error(({ 1: "The FM-1 refused the request (update to the current Hyperlands build)", 2: "The song failed its check",
    3: "Stop playback first", 4: "Flash write failed (the songs may be full)", 5: "Start again" })[rc] || `Error ${rc}`);
}
async function getBytes(request, id, size, off = 0) {
  const out = new Uint8Array(size);
  for (let o = 0; o < size; o += CHUNK) {
    const n = Math.min(CHUNK, size - o);
    const a = await request([BACKUP_CMD.GET, [id, ...bkU32(off + o), n & 127, n >>> 7]], { timeout: 1500, retries: 1 });
    songCheck(a[1]);
    if (a[0] !== id || bkR32(a, 2) !== off + o) throw new Error("Unexpected reply");
    out.set(bkUnpack(a.slice(9), n), o);
  }
  return out;
}
// every slot: { slot (1..32), size, crc, name } (the name read from each song's first bytes)
export async function listSongs(request) {
  const man = bkManifest(await request([BACKUP_CMD.LIST, []], { timeout: 5000, retries: 0 }))
    .filter((o) => o.id >= SONG_ID0 && o.id < SONG_ID0 + SONG_SLOTS);
  if (man.length !== SONG_SLOTS) throw new Error("This firmware has no song tools. Install the current Hyperlands build first.");
  const out = [];
  for (const o of man) {
    let name = "";
    if (o.size >= 8 + K.PROJ_NAME_LEN) {
      const h = await getBytes(request, o.id, 8 + K.PROJ_NAME_LEN);
      name = String.fromCharCode(...h.subarray(8)).replace(/\0.*$/s, "");
    }
    out.push({ slot: o.id - SONG_ID0 + 1, size: o.size, crc: o.crc, name });
  }
  return out;
}
export async function getSong(request, entry) {
  const b = await getBytes(request, SONG_ID0 + entry.slot - 1, entry.size);
  if (bkCrc(b) !== entry.crc) throw new Error("The song changed while it was read. Stop playback and try again.");
  return b;
}
export async function putSong(request, slot, bytes) {
  decodeSong(bytes);   // (whole and readable, before anything is written)
  const id = SONG_ID0 + slot - 1, crc = bkCrc(bytes);
  const put = async (args) => { const a = await request([BACKUP_CMD.PUT, args], { timeout: 6000, retries: 0 }); songCheck(a[2]); };
  await put([0, id, ...bkU32(bytes.length), ...bkU32(crc)]);
  try {
    for (let o = 0; o < bytes.length; o += CHUNK) await put([1, id, ...bkU32(o), ...bkPack(bytes.subarray(o, o + CHUNK))]);
    await put([2, id]);
  } catch (e) { await put([3, id]).catch(() => {}); throw e; }
}
// open a song on the FM-1 now, as picking it there: "open", "changed" (its music has changes not saved: ask, then
// anyway), "busy", "empty" or "old" (Hyperlands 1.0.9 and before can't)
export async function openSong(request, slot, anyway = false) {
  const a = await request([9, [anyway ? 3 : 0, slot - 1]], { timeout: 2500 });
  return a.length < 3 ? "old" : ["open", "empty", "changed", "busy"][a[2]] || "busy";
}
export async function deleteSong(request, slot) {
  const a = await request([BACKUP_CMD.PUT, [4, SONG_ID0 + slot - 1]], { timeout: 6000, retries: 0 });
  songCheck(a[2]);
}
// two slots' songs swapped (either may be empty): both read first, then written (an empty one deleted)
export async function swapSongs(request, songs, a, b) {
  const A = songs.find((s) => s.slot === a), B = songs.find((s) => s.slot === b);
  const ba = A?.size ? await getSong(request, A) : null, bb = B?.size ? await getSong(request, B) : null;
  if (bb) await putSong(request, a, bb); else await deleteSong(request, a);
  if (ba) await putSong(request, b, ba); else await deleteSong(request, b);
}
// one song as a file ({ format: "hyperlands-song", version 1, name, data (base64) }) and back
export function songFile(bytes, name) {
  let s = ""; for (const x of bytes) s += String.fromCharCode(x);
  return JSON.stringify({ format: "hyperlands-song", version: 1, name, created: new Date().toISOString(), data: btoa(s) });
}
export function readSongFile(text) {
  const f = typeof text === "string" ? JSON.parse(text) : text;
  if (!f || f.format !== "hyperlands-song" || f.version !== 1 || typeof f.data !== "string") throw new Error("Not a {{name}} song file");
  const b = Uint8Array.from(atob(f.data), (c) => c.charCodeAt(0));
  decodeSong(b);
  return b;
}
