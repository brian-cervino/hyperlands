// SPDX-License-Identifier: GPL-3.0-only
// The SMK-37's install page: the wrong keyboard refused on every path, with nothing sent to it; then whole installs
// through the real update code and the real loader (tests/smk_pipe.c) on a memory in a file.
//   node web/test_smk37.mjs PRO.fwsc ELITE.fwsc FM-1.fwsc PIPES_DIR
import { spawn } from "node:child_process";
import { readFileSync, writeFileSync, mkdtempSync } from "node:fs";
import { tmpdir } from "node:os";
import { join } from "node:path";
import { SmkUpdater, smkInstall, smkJudge, smkPackage } from "./smk37.js";
import { Updater, pack7, unpack7 } from "./fm1ota.js";
import { logicalImage, productOf } from "./fm1pkg.js";
const [, , PKG, ELITE, FM1, PIPES] = process.argv;
let failed = 0; const ck = (what, ok, more = "") => { console.log(`smk37 page: ${what.padEnd(88)} ${ok ? "ok" : "FAIL " + more}`); if (!ok) failed++; };
const raw = new Uint8Array(readFileSync(PKG)), rawFm1 = new Uint8Array(readFileSync(FM1)), pkg = smkPackage(raw), elite = smkPackage(new Uint8Array(readFileSync(ELITE))), both = [pkg, elite];
const code = async (f) => { try { await f(); return "none"; } catch (e) { return e.code || String(e); } };

// ---- the package
ck(`the package is taken (${pkg.product})`, pkg.product === productOf(raw) && pkg.image.length === raw.length - 20);
ck(`.. and the Elite's, each for its own model (${elite.product})`, pkg.model === "SMK-37 Pro" && elite.model === "SMK-37 Elite" && elite.product.startsWith("SMK-37 Elite_9"));
ck("an FM-1 package: refused", await code(() => smkPackage(rawFm1)) === "badpkg");
ck("another than the one the page was made with: refused", await code(() => smkPackage(raw, "SMK-37 Pro_999")) === "badpkg" && await code(() => smkPackage(raw, elite.product)) === "badpkg");
for (const at of [0x30, 0x500, 0x50000, raw.length - 9]) { const x = raw.slice(); x[at] ^= 4; ck(`one byte changed at ${at.toString(16)}: refused`, await code(() => smkPackage(x)) === "badpkg"); }
ck("cut short: refused", await code(() => smkPackage(raw.slice(0, 400000))) === "badpkg");
{ // named for the SMK-37, but an FM-1's inside
  const x = rawFm1.slice(); for (let i = 0; i < 20; i++) x[i * 48 + 47] = raw[i * 48 + 47];
  ck("an FM-1's firmware under this keyboard's name: refused", await code(() => smkPackage(x)) === "badpkg"); }

// ---- stand-ins that only say who they are, and count what else they are sent
const identity = (text) => { const d = new Array(34).fill(0); d[1] = 0x59; d[2] = 0x11; [...text].forEach((c, i) => { d[6 + i] = c.charCodeAt(0); }); return [0xF0, ...pack7(d), 0xF7]; };
const isQuery = (b) => b.length === 10 && b[1] === 0 && b[2] === 0x32 && b[3] === 0x45;
function instrument(name, text) {
  const input = { name, state: "connected", open: async () => {}, onmidimessage: null }, dev = { input, sent: 0 };
  dev.output = { name, state: "connected", open: async () => {}, send(b) { if (isQuery(b)) setTimeout(() => input.onmidimessage?.({ data: Uint8Array.from(identity(text)) }), 1); else dev.sent++; } };
  return dev;
}
const accessOf = (...d) => ({ inputs: new Map(d.map((x, i) => [i, x.input])), outputs: new Map(d.map((x, i) => [i, x.output])) });
let have = both;
async function refused(what, want, ...d) {
  const got = await code(() => smkInstall(new SmkUpdater(accessOf(...d)), have, () => {}));
  ck(`${what}: refused, nothing sent`, got === want && d.every((x) => x.sent === 0), `${got} ${d.map((x) => x.sent)}`);
}
await Promise.all([
  refused("an FM-1", "model", instrument("Hyperlands FM-1", "FM-1_4857")),
  refused("an FM-1 with M-VAVE's firmware", "model", instrument("FM-1", "FM-1_015")),
  refused("an MKE-P37", "model", instrument("MKE-P37", "MKE-P37_100")),
  refused("a name that only begins like it", "model", instrument("SMK-37 Pro", "SMK-37 Pro2_016")),
  refused("an FM-1 stopped half way through an update", "model", instrument("Felucca Update", "ota-FM-1_900")),
  refused("an MKE-P37 stopped half way through an update", "model", instrument("Felucca Update", "ota-MKE-P37_900")),
  refused("a Pro and an Elite", "many", instrument("SMK-37 Pro", "SMK-37 Pro_016"), instrument("SMK-37 Elite", "SMK-37 Elite_016")),
  refused("the right one and an FM-1", "model", instrument("SMK-37 Pro", "SMK-37 Pro_016"), instrument("FM-1", "FM-1_015")),
  refused("two of the right one", "many", instrument("SMK-37 Pro", "SMK-37 Pro_016"), instrument("SMK-37 Pro ", "SMK-37 Pro_920")),
  refused("no instrument", "notfound"),
  refused("another maker's gear is never asked", "notfound", { ...instrument("Prophet Rev2", "x_1"), sent: 0 }),
]);
have = [pkg];
await Promise.all([
  refused("only the Pro's file there, an Elite", "model", instrument("Melodee SMK-37", "SMK-37 Elite_601")),
  refused("only the Pro's file there, an Elite stopped half way", "model", instrument("Felucca Update", "ota-SMK-37 Elite_900")),
]);
have = [elite];
await refused("only the Elite's file there, a Pro", "model", instrument("SMK-37 Pro", "SMK-37 Pro_016"));
have = [{ ...pkg, model: "SMK-37 Elite" }];
await refused("the Pro's file said to be the Elite's", "badpkg", instrument("SMK-37 Elite", "SMK-37 Elite_016"));
{ const d = instrument("SMK-37 composite", "SMK-37 Pro_972"), up = new Updater(accessOf(d));
  const got = await code(() => up.install(logicalImage(rawFm1), productOf(rawFm1), () => {}));
  ck("the FM-1's page with an SMK-37 connected: refused, nothing sent", got === "model" && d.sent === 0, got); }
ck("the loader of either keyboard: seen as that one's update to finish", ["Pro", "Elite"].every((m) => { const j = smkJudge([{ model: "ota-SMK-37 " + m, text: "" }]); return j.state === "loader" && j.model === "SMK-37 " + m; }));

// ---- a whole keyboard: the update code and the loader as programs, its memory a file. Its ports go and come as on USB
class Keyboard {
  constructor(memory, first, { cutAt = 0, of = pkg } = {}) {
    this.of = of; this.pipes = join(PIPES, of.model.slice(7));
    this.dir = mkdtempSync(join(tmpdir(), "smk-")); this.file = join(this.dir, "nor"); writeFileSync(this.file, memory);
    this.inputs = new Map(); this.outputs = new Map(); this.exits = []; this.cutAt = cutAt; this.frames = 0; this.n = 0; this.start(first);
  }
  start(what) {
    this.what = what; const p = this.p = spawn(join(this.pipes, what), [this.file], { stdio: ["pipe", "pipe", "inherit"] }), k = ++this.n;
    const name = what === "loader" ? "Felucca Update" : this.of.model, input = { name, state: "connected", open: async () => {}, onmidimessage: null };
    const output = { name, state: "connected", open: async () => {}, send: (b) => {
      if (output.state !== "connected") throw new Error("gone");
      if (what === "loader" && this.cutAt && ++this.frames === this.cutAt) { this.cutAt = 0; p.kill("SIGKILL"); return; }
      p.stdin.write(Uint8Array.from(b)); } };
    let buf = []; p.stdin.on("error", () => {});
    p.stdout.on("data", (d) => { for (const b of d) { if (b === 0xF0) buf = []; buf.push(b); if (b === 0xF7) { input.onmidimessage?.({ data: Uint8Array.from(buf) }); buf = []; } } });
    this.inputs.set(k, input); this.outputs.set(k, output);
    p.on("exit", (rc, sig) => { this.exits.push(`${what} ${sig || rc}`); input.state = output.state = "disconnected"; this.inputs.delete(k); this.outputs.delete(k);
      if (sig === "SIGKILL" && what === "loader") this.start("loader"); else if (rc === 0) this.start(what === "loader" ? "new" : "loader"); });
  }
  memory() { return new Uint8Array(readFileSync(this.file)); }
  off() { this.p.removeAllListeners("exit"); this.p.kill(); }
}
const flashOf = (p) => p.image.subarray(0x400, 0x400 + 0x9D000);
function memory(seed, flash) {                                   // the start-up part of a real layout, the rest anything
  const m = new Uint8Array(0x100000); let x = seed; for (let i = 0; i < m.length; i++) { x = (x * 1103515245 + 12345) >>> 0; m[i] = x >>> 16; }
  m.set(flash.subarray(0, 0x4120)); m.fill(0xFF, 0xB5000, 0xC0000); return m;
}
const same = (a, b, lo, hi) => { for (let i = lo; i < hi; i++) if (a[i] !== b[i]) return false; return true; };
async function whole(what, first, opt) {
  const flash = flashOf(opt?.of || pkg), m = memory(opt?.seed || 7, flash), kb = new Keyboard(m, first, opt), steps = [], up = new SmkUpdater(kb); let writes = 0;
  const step = (k, n) => { if (k === "write") writes = n; else if (steps.at(-1) !== k) steps.push(k); };
  let took = null; const go = async () => { took = (await smkInstall(up, both, step)).product; };
  let got = await code(go); const cut = got;
  if (opt?.cutAt) { await new Promise((r) => setTimeout(r, 500)); got = await code(go); }
  const a = kb.memory(); kb.off();
  if (opt?.cutAt) ck(`${what}: it says so`, cut === "lost" || cut === "stopped", cut);
  ck(`${what}: installed`, got === "none" && steps.at(-1) === "done" && took === (opt?.of || pkg).product, `${got} ${steps} ${kb.exits}`);
  ck(`${what}: the app's place is the package's`, same(a, flash, 0x4000, 0x9D000));
  ck(`${what}: the start-up part as it was`, same(a, m, 0, 0x4000));
  ck(`${what}: calibration, songs, settings, the maker's data, the key as they were`, same(a, m, 0xC0000, 0x100000));
  return writes;
}
const [w] = await Promise.all([whole("from another firmware", "old"), whole("cut off half way, then again", "old", { cutAt: 1500, seed: 11 }), whole("over itself", "new", { seed: 5 }),
  whole("an Elite", "old", { of: elite, seed: 21 }), whole("an Elite, cut off, then again", "old", { of: elite, cutAt: 900, seed: 23 })]);
console.log(`(${w} pieces asked for by the loader)`);
console.log(failed ? "SMK-37 PAGE TEST FAILED" : "smk37 page test passed"); process.exit(failed ? 1 : 0);
