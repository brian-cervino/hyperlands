// SPDX-License-Identifier: GPL-3.0-only
// What the SMK-37 page (smk37.html) may install on, and how: the SMK-37 Pro and the SMK-37 Elite by their exact names, each
// with the package made for it, and nothing else. The FM-1, the MKE-P37 and every other instrument that answers is refused
// before anything is sent to it but the question who it is. The update itself is fm1ota.js, the same as the FM-1's. Tests: test_smk37.mjs
import { Updater, Link, handshake, fail } from "./fm1ota.js";
import { productOf, logicalImage } from "./fm1pkg.js";

export const SMK_MODELS = ["SMK-37 Pro", "SMK-37 Elite"];
const modelOf = (product) => SMK_MODELS.find((m) => product.startsWith(m + "_") && /^9\d\d$/.test(product.slice(m.length + 1)));
export const SMK_AREA = 0x9D000;           // the memory image a package for it holds: 0 .. the end of the app's place

const rd = (a, o, n) => { let v = 0; for (let i = n - 1; i >= 0; i--) v = v * 256 + a[o + i]; return v; };
const crc = (a) => { let c = 0; for (const b of a) { c ^= b << 8; for (let i = 0; i < 8; i++) c = (c & 0x8000 ? (c << 1) ^ 0x1021 : c << 1) & 0xFFFF; } return c; };
const plain = (a) => { const o = Uint8Array.from(a); let k = 0xFFFF; for (let i = 0; i < o.length; i++) { o[i] ^= k & 0xFF; k = ((k << 1) ^ (k & 0x8000 ? 0x1021 : 0)) & 0xFFFF; } return o; };

// the package: made for this keyboard, whole, and the one this page was made with. -> { product, model, image }
export function smkPackage(raw, product = null) {
  if (raw.length < 0x1000) throw fail("badpkg", "too short for a package");
  const name = productOf(raw);
  if (!modelOf(name) || (product && name !== product)) throw fail("badpkg", `the file is for ${name || "nothing known"}`);
  const image = logicalImage(raw), h = plain(image.subarray(0, 0x40)), n = rd(h, 8, 2);
  if (crc(h.subarray(2)) !== rd(h, 0, 2) || n !== 2) throw fail("badpkg", "its list of parts is damaged");
  for (let i = 0; i < n; i++) {
    const e = plain(image.subarray(0x40 + i * 0x50, 0x90 + i * 0x50)), typ = rd(e, 0, 2), off = rd(e, 8, 4), size = rd(e, 12, 4);
    if (off + size > image.length || crc(image.subarray(off, off + size)) !== rd(e, 4, 2)) throw fail("badpkg", "a part of it is damaged");
    if (typ !== (i ? 100 : 0) || (!i && size !== SMK_AREA)) throw fail("badpkg", "it is not laid out for the SMK-37");
  }
  return { product: name, model: modelOf(name), image };
}

export class SmkUpdater extends Updater {
  constructor(access, log) { super(access, log); this.names = /smk|mke|starry|melodee|fm-1|felucca|retro|hyperlands|choral|ota|composite|sinco|usb-midi|m-vave/i; }
  // everything that answers the question who it is: [identity]
  async all() {
    const ids = [], outs = [...this.access.outputs.values()], used = new Set();
    for (const input of this.access.inputs.values()) {
      if (input.state === "disconnected" || !this.names.test(input.name || "")) continue;
      const output = outs.find((o) => o.name === input.name && o.state !== "disconnected" && !used.has(o));
      if (!output) continue;
      used.add(output);
      try { await input.open(); await output.open(); } catch { continue; }
      const link = new Link(input, output), id = await handshake(link, 2);
      link.close();
      if (id) ids.push(id);
    }
    return ids;
  }
}

// what is connected -> { state: "none" | "many" | "wrong" | "loader" | "app", id, model }
export function smkJudge(ids) {
  if (!ids.length) return { state: "none", id: null, model: null };
  const model = (i) => SMK_MODELS.find((m) => i.model === m || i.model === "ota-" + m), wrong = ids.find((i) => !model(i));
  if (wrong) return { state: "wrong", id: wrong, model: null };
  if (ids.length > 1) return { state: "many", id: ids[0], model: null };
  return { state: ids[0].model.startsWith("ota-") ? "loader" : "app", id: ids[0], model: model(ids[0]) };
}

// the install, or the rest of one that was cut off. It looks again itself: what the page showed before does not count, and
// of the packages (pkgs) it takes the one made for the keyboard that answers. -> { product, model }
export async function smkInstall(up, pkgs, step) {
  for (const p of pkgs) if (!modelOf(p.product) || modelOf(p.product) !== p.model) throw fail("badpkg", p.product);
  const { state, id, model } = smkJudge(await up.all());
  if (state === "none") throw fail("notfound", "no SMK-37 answers");
  if (state === "wrong") throw fail("model", `this is ${id.text}`, id.model.replace(/^ota-/, ""));
  if (state === "many") throw fail("many", "more than one is connected");
  const pkg = pkgs.find((p) => p.model === model);
  if (!pkg) throw fail("model", `this is ${id.text}, and there is no file for it here`, model);
  if (state === "loader") {
    if (!await up.resume(pkg.image, step, pkg.product)) throw fail("stopped", "the update stopped again");
  } else await up.install(pkg.image, pkg.product, step);
  return { product: pkg.product, model };
}
