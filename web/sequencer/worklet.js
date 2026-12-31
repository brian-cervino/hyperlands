// SPDX-License-Identifier: GPL-3.0-only
// Hyperlands song page: the firmware (seq.wasm, web/sequencer/seq.c) in an AudioWorklet. The page sends the song's record
// whenever it changes; the firmware plays it as the FM-1 would and says where it is. After web/emu/worklet.js.
class Seq extends AudioWorkletProcessor {
  constructor() {
    super();
    this.ex = null; this.offs = []; this.frame = 0; this.sent = 0; this.was = ""; this.busy = 0;
    this.port.onmessage = (e) => { try { this.on(e.data); } catch (err) { this.port.postMessage({ type: "error", message: String(err && err.message || err) }); } };
  }
  put(rec, fresh) {
    const ex = this.ex;
    new Uint8Array(ex.memory.buffer, ex.seq_rec(), rec.length).set(rec);
    return ex.seq_put(rec.length, fresh ? 1 : 0);
  }
  on(m) {
    if (m.type === "load") {
      WebAssembly.instantiate(m.wasm, {}).then(({ instance }) => {
        const ex = instance.exports;
        ex._initialize(); ex.web_nor_erase(); ex.web_master(1023); ex.web_boot();
        for (let i = 0; i < 400; i++) ex.web_render(128);          // (past the splash)
        this.ex = ex;
        this.port.postMessage({ type: "ready" });
      }).catch((e) => this.port.postMessage({ type: "error", message: String(e && e.message || e) }));
      return;
    }
    const ex = this.ex; if (!ex) return;
    if (m.type === "put") this.put(m.rec, m.fresh);
    else if (m.type === "go") { this.put(m.rec, false); ex.seq_go(m.sec); }
    else if (m.type === "halt") ex.seq_halt();
    else if (m.type === "sec") ex.seq_to_sec(m.sec);
    else if (m.type === "row") ex.seq_to_row(m.row);
    else if (m.type === "mix") ex.seq_mix(m.mute, m.solo);
    else if (m.type === "note") {
      this.offs = this.offs.filter((o) => { if (o.k === m.k) ex.seq_note(o.k, o.n, 0); return o.k !== m.k; });   // (one preview at a time)
      for (const n of m.notes) { ex.seq_note(m.k, n, m.vel || 100); this.offs.push({ at: this.frame + sampleRate * (m.ms || 220) / 1000, k: m.k, n }); }
    }
  }
  process(_, outputs) {
    const ex = this.ex, out = outputs[0], n = out[0].length;
    if (!ex) return true;
    if (this.offs.length) this.offs = this.offs.filter((o) => { if (o.at > this.frame) return true; ex.seq_note(o.k, o.n, 0); return false; });
    ex.web_render(n);
    out[0].set(new Float32Array(ex.memory.buffer, ex.web_out_l(), n));
    if (out[1]) out[1].set(new Float32Array(ex.memory.buffer, ex.web_out_r(), n));
    this.frame += n;
    if (this.frame - this.sent >= sampleRate / 40) {
      this.sent = this.frame;
      const at = Array.from(new Int32Array(ex.memory.buffer, ex.seq_where(), 18)), key = at.join();
      if (key !== this.was) { this.was = key; this.port.postMessage({ type: "at", at }); }
    }
    return true;
  }
}
registerProcessor("seq", Seq);
