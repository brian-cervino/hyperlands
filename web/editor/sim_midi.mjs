// SPDX-License-Identifier: GPL-3.0-only
// A MIDI port with the stand-in FM-1 behind it (web/editor/sim.c): what navigator.requestMIDIAccess gives a page.
// flash: what is stored on it already (another firmware's, web/test_own.mjs); else a new one
export async function simFm1(wasm, flash = null) {
  const { instance } = await WebAssembly.instantiate(wasm, {});
  const ex = instance.exports; ex._initialize();
  ex.web_nor_erase(); if (flash) new Uint8Array(ex.memory.buffer).set(flash, ex.web_nor()); ex.web_boot();
  for (let k = 0; k < 400; k++) ex.web_render(128);
  const input = { name: "FM-1", state: "connected", onmidimessage: null, open: async () => {} };
  const out = (n) => {
    const b = new Uint8Array(ex.memory.buffer, ex.sim_reply(), n).slice(); ex.sim_clear();
    for (let i = 0; i < b.length;) { let e = b.indexOf(0xF7, i); if (e < 0) break; const m = b.slice(i, e + 1); i = e + 1; setTimeout(() => input.onmidimessage?.({ data: m }), 0); }
  };
  const output = { name: "FM-1", state: "connected", open: async () => {}, send(bytes) {
    const b = Uint8Array.from(bytes).slice(1, -1); new Uint8Array(ex.memory.buffer).set(b, ex.sim_buf());
    ex.web_render(128); const n = ex.sim_send(b.length); if (n) out(n);
  } };
  const run = (ms) => { for (let k = 0; k < Math.ceil(ms * 44.1 / 128); k++) ex.web_render(128); const n = ex.sim_poll(); if (n) out(n); };
  const access = { inputs: new Map([["i", input]]), outputs: new Map([["o", output]]), onstatechange: null };
  const stored = () => new Uint8Array(ex.memory.buffer, ex.web_nor(), ex.web_nor_size()).slice();
  return { ex, access, run, stored, unplug() { input.state = output.state = "disconnected"; access.onstatechange?.(); }, plug() { input.state = output.state = "connected"; access.onstatechange?.(); } };
}
