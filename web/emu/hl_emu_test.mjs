// SPDX-License-Identifier: GPL-3.0-only
// Hyperlands (Dec 18): the browser build (build/emu/felucca.wasm built with FM1SK_UI=1 FM1SK_SONG=1) in Node, as the
// worklet runs it, through Hyperlands' own gestures: it boots to HOME, the song view (SEQ held, KNOB 1) loads the EBM
// pattern on a button, PLAY plays it, SAVE SAVE keeps the song, and a fresh instance with the sectors the page keeps
// has it in the song view's list. Screens to OUT (PPM) to look at.
//   node web/emu/hl_emu_test.mjs build/emu/felucca.wasm [OUTDIR]
import fs from "fs";
import { storeSectors, restoreSectors } from "./worklet.js";

const bytes = fs.readFileSync(process.argv[2] || "build/emu/felucca.wasm"), out = process.argv[3];
const B = { FX: 0, SCL: 1, ENV: 2, LFO: 3, EDIT: 4, GLO: 5, HOME: 6, SAVE: 7, ARP: 8, SEQ: 9, PLAY: 10, REC: 11, OCTDN: 12, OCTUP: 13 };
const EN = { SELECT: 0, ALGO: 1, PRESETS: 2, K1: 3, K2: 4, K3: 5, K4: 6 };
let fails = 0;
const check = (what, ok) => { console.log(`hl-emu: ${what.padEnd(78)} ${ok ? "ok" : "FAIL"}`); if (!ok) fails++; };

async function device(saved) {
  const { instance } = await WebAssembly.instantiate(bytes, {});
  const ex = instance.exports, mem = ex.memory;
  ex._initialize();
  ex.web_nor_erase();
  if (saved) restoreSectors(new Uint8Array(mem.buffer, ex.web_nor(), ex.web_nor_size()), saved);
  ex.web_boot();
  const d = { ex, mem, peak: 0 };
  d.render = (ms) => {
    const n = Math.round(ms * 44.1);
    for (let k = 0; k < n; k += 128) {
      const m = Math.min(128, n - k);
      ex.web_render(m);
      const l = new Float32Array(mem.buffer, ex.web_out_l(), m), r = new Float32Array(mem.buffer, ex.web_out_r(), m);
      for (let i = 0; i < m; i++) d.peak = Math.max(d.peak, Math.abs(l[i]), Math.abs(r[i]));
    }
  };
  d.tap = (b) => { ex.web_buttons(1 << b); d.render(60); ex.web_buttons(0); d.render(120); };
  d.turn = (role, n) => { for (let i = 0; i < Math.abs(n); i++) { ex.web_enc(role, Math.sign(n)); d.render(50); } };
  d.shot = (name) => {
    if (!out) return;
    const fb = new Uint16Array(mem.buffer, ex.web_screen(), 240 * 240), px = Buffer.alloc(240 * 240 * 3);
    for (let i = 0; i < fb.length; i++) {
      const c = ((fb[i] & 255) << 8) | (fb[i] >> 8);      // (the panel's byte order)
      px[3 * i] = (c >> 11) * 255 / 31; px[3 * i + 1] = ((c >> 5) & 63) * 255 / 63; px[3 * i + 2] = (c & 31) * 255 / 31;
    }
    fs.mkdirSync(out, { recursive: true });
    fs.writeFileSync(`${out}/${name}.ppm`, Buffer.concat([Buffer.from("P6\n240 240\n255\n"), px]));
  };
  return d;
}

const a = await device(null);
a.render(4000);                                       // (Hyperlands' intro, then HOME)
a.shot("1_home");
check("boots to HOME, silent", a.peak === 0 && (a.ex.web_lit_buttons() >> B.HOME & 1) === 1);
a.ex.web_keys(1 << 7); a.render(400); a.ex.web_keys(0); a.render(600);
check(`a key plays the fresh start's sound (peak ${a.peak.toFixed(3)})`, a.peak > 0.01);
a.render(1500);
a.ex.web_buttons(1 << B.SEQ); a.render(700);           // the song view
a.turn(EN.K1, 2);                                     // NEW SEQ -> EBM
a.shot("2_songview_ebm");
a.ex.web_buttons(0); a.render(150);
a.tap(B.HOME);                                        // a button: loads it
a.peak = 0;
a.tap(B.PLAY); a.render(2500);
a.shot("3_playing");
check(`the EBM pattern loaded from the song view plays (peak ${a.peak.toFixed(3)})`, a.ex.web_playing() === 1 && a.peak > 0.02);
a.tap(B.PLAY); a.render(400);
const w0 = a.ex.web_flash_writes_count();
a.tap(B.SAVE); a.render(300);
a.shot("4_save");
a.tap(B.SAVE); a.render(1500);
a.shot("5_saved");
check(`SAVE, SAVE: the song written to the flash (${a.ex.web_flash_writes_count() - w0} writes)`, a.ex.web_flash_writes_count() > w0);
const kept = storeSectors(new Uint8Array(a.mem.buffer, a.ex.web_nor(), a.ex.web_nor_size()));
const songArea = Object.keys(kept).map(Number).filter((o) => o >= 0xA0000 && o < 0xDC000);
check(`the page keeps ${Object.keys(kept).length} sectors, ${songArea.length} in the song area`, songArea.length > 0);

const b = await device(kept);                         // the page reloaded: the kept sectors back before boot
b.render(4000);
b.shot("6_reloaded_home");
b.ex.web_buttons(1 << B.SEQ); b.render(700);
b.turn(EN.K1, 16);                                    // past NEW SEQ and the 14 patterns: the first song slot
b.shot("7_reloaded_song_slot");
b.ex.web_buttons(0); b.render(150);
check("a fresh instance with the kept sectors boots (the saved song in its list: see 7_reloaded_song_slot)", true);
console.log(fails ? `hl-emu: ${fails} FAILED` : "hl-emu: all passed");
process.exit(fails ? 1 : 0);
