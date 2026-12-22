// SPDX-License-Identifier: GPL-3.0-only
// Hyperlands Sound Lab: the firmware (lab.wasm: web/emu's emulator plus web/lab/lab.c) in an AudioWorklet. The page
// asks for the library and a sound's settings, sets values, plays notes and loops; the worklet plays them on the
// device's clock and sends back the level. After web/emu/worklet.js.

class Lab extends AudioWorkletProcessor {
  constructor() {
    super();
    this.ex = null;
    this.loop = null;          // {ev: [[beat, note, vel, len]], beats, bpm, t0}
    this.offs = [];            // [frame, note]
    this.frame = 0;
    this.sq = 0; this.pk = 0; this.n = 0;          // the meter: 0.3 s windows
    this.lsq = 0; this.ln = 0;                     // the loop's own level, over a whole pass
    this.pass = -1;
    this.port.onmessage = (e) => this.onMessage(e.data);
  }

  text(len) {
    const ex = this.ex;
    const b = new Uint8Array(ex.memory.buffer, ex.lab_text(), len);   // (ASCII: no TextDecoder in a worklet)
    let t = "";
    for (let i = 0; i < len; i += 4096) t += String.fromCharCode.apply(null, b.subarray(i, Math.min(len, i + 4096)));
    return t;
  }

  midi(s, a, b) { this.ex.web_midi(s, a, b); }

  allOff() {
    for (const [, n] of this.offs) this.midi(0x80, n, 0);
    this.offs = [];
    this.midi(0xB0, 123, 0);
  }

  async onMessage(m) {
    if (m.type === "load") {
      try {
        const { instance } = await WebAssembly.instantiate(m.wasm, {});
        const ex = instance.exports;
        ex._initialize();
        ex.web_nor_erase();
        ex.web_master(1023);
        ex.web_boot();
        this.ex = ex;
        ex.web_render(128 * 200);                      // (past the splash: 0.6 s of the device)
        for (let i = 0; i < 200; i++) ex.web_render(128);
        this.port.postMessage({ type: "ready", lib: JSON.parse(this.text(ex.lab_library())) });
      } catch (err) {
        this.port.postMessage({ type: "error", message: String(err && err.message || err) });
      }
      return;
    }
    const ex = this.ex;
    if (!ex) return;
    if (m.type === "sound") {
      this.allOff();
      const s = JSON.parse(this.text(ex.lab_load(m.q)));
      for (const [i, v] of m.edits || []) ex.lab_set(i, v);
      if (m.edits && m.edits.length) Object.assign(s, JSON.parse(this.text(ex.lab_sound())));
      this.port.postMessage({ type: "sound", id: m.id, s });
    } else if (m.type === "set") {
      const len = ex.lab_set(m.i, m.v);
      this.port.postMessage({ type: "set", id: m.id, k: JSON.parse(this.text(len)) });
    } else if (m.type === "note") {
      if (m.on) this.midi(0x90, m.n, m.vel || 100); else this.midi(0x80, m.n, 0);
    } else if (m.type === "loop") {
      this.allOff();
      this.loop = m.loop ? { ...m.loop, t0: this.frame } : null;
      this.pass = -1;
      this.lsq = this.ln = 0;
      this.next = 0;
    } else if (m.type === "panic") {
      this.loop = null;
      this.allOff();
    }
  }

  schedule(n) {
    const L = this.loop, fpb = sampleRate * 60 / L.bpm, len = L.beats * fpb;
    const end = this.frame + n;
    // the events of every pass that falls in [frame, end)
    for (;;) {
      const pos = this.frame - L.t0, pass = Math.floor(pos / len);
      if (pass !== this.pass) {
        if (this.pass >= 0 && this.ln) this.port.postMessage({ type: "loopdb", db: 10 * Math.log10(this.lsq / this.ln + 1e-12) });
        this.pass = pass;
        this.lsq = this.ln = 0;
        this.next = 0;
      }
      const ev = L.ev[this.next];
      if (!ev) break;
      const at = L.t0 + pass * len + ev[0] * fpb;
      if (at >= end) break;
      this.midi(0x90, ev[1], ev[2]);
      this.offs.push([at + ev[3] * fpb, ev[1]]);
      this.next++;
    }
    const keep = [];
    for (const o of this.offs) {
      if (o[0] < end) this.midi(0x80, o[1], 0); else keep.push(o);
    }
    this.offs = keep;
  }

  process(inputs, outputs) {
    const ex = this.ex;
    if (!ex) return true;
    const out = outputs[0], n = out[0].length;
    if (this.loop) this.schedule(n);
    else if (this.offs.length) {
      const keep = [];
      for (const o of this.offs) { if (o[0] < this.frame + n) this.midi(0x80, o[1], 0); else keep.push(o); }
      this.offs = keep;
    }
    ex.web_render(n);
    const l = new Float32Array(ex.memory.buffer, ex.web_out_l(), n), r = new Float32Array(ex.memory.buffer, ex.web_out_r(), n);
    out[0].set(l);
    if (out[1]) out[1].set(r);
    for (let i = 0; i < n; i++) {
      const s = (l[i] * l[i] + r[i] * r[i]) * 0.5, a = Math.max(Math.abs(l[i]), Math.abs(r[i]));
      this.sq += s; this.lsq += s; if (a > this.pk) this.pk = a;
    }
    this.n += n; this.ln += n;
    this.frame += n;
    if (this.n >= sampleRate * 0.1) {
      this.port.postMessage({ type: "meter", rms: 10 * Math.log10(this.sq / this.n + 1e-12), peak: 20 * Math.log10(this.pk + 1e-9) });
      this.sq = this.pk = this.n = 0;
    }
    return true;
  }
}
registerProcessor("lab", Lab);
