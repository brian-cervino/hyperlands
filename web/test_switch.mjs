// SPDX-License-Identifier: GPL-3.0-only
// the install page over another firmware (web/index_pkg.html keepOther, clearOther), with a stand-in FM-1: what is saved
// first, when it asks, and that it never clears music its file does not hold.   node web/test_switch.mjs
import { readFileSync } from "node:fs";
const html = readFileSync(new URL("./index_pkg.html", import.meta.url), "utf8");
const a = html.indexOf("const whose = "), b = html.indexOf('$("go").addEventListener("click"', a), code = html.slice(a, b);
let failed = 0; const ck = (what, ok) => { console.log(`install page: ${what.padEnd(84)} ${ok ? "ok" : "FAIL"}`); if (!ok) failed++; };
async function run({ before, after, id = null, answers = [true, true], music = 1 }) {
  const seen = { files: [], asked: [], cleared: 0 }; let which = before;
  const dep = {
    findFm1: async () => which && { info: which, link: { close() {}, request: async ([cmd, args]) => { if (cmd === 67 && args[0] === 5) seen.cleared++; return [5, 0, 0]; } } },
    t: (k) => k, put: (s) => s, today: () => "2026-12-27", meta: { product: "FM-1_900" }, progress() {}, log() {}, what: () => "", BACKUP_CMD: { PUT: 67 },
    ask: async (title, text, yes, no, again) => { seen.asked.push(title.slice(0, -1)); again?.(); return answers.shift(); },
    saveFile: (d, n) => seen.files.push(n.split("-backup")[0]),
    captureAll: async () => ({ songs: Array(music), sounds: [] }), captureBackup: async () => ({ format: "felucca-backup" }),
  };
  const up = { find: async () => id && { id: { text: id, version: +id.slice(5) }, link: { close() {} } } };
  const f = new Function(...Object.keys(dep), code + "; return { keepOther, clearOther };")(...Object.values(dep));
  seen.go = await f.keepOther({}, up); if (seen.go) { which = after; await f.clearOther({}); }
  return seen;
}
const fw = (name, mark, more = {}) => ({ mine: false, backup: true, version: "1", own: { mark, name, other: false }, ...more });
const ours = (other) => ({ mine: true, backup: true, version: "1", own: { mark: "NEW", name: "New", other } });
let s = await run({ before: fw("Hyperlands", "OWS"), after: ours(true) });
ck("over Hyperlands: its music to a file (again on a press), asked, then cleared on a yes", s.go && s.files.join() === "Hyperlands,Hyperlands,Hyperlands" && s.asked.join() === "otherSaved,otherRoom" && s.cleared === 1);
s = await run({ before: fw("Hyperlands", "OWS"), after: ours(true), answers: [true, false] });
ck("no to clearing: it stays", s.go && s.cleared === 0);
s = await run({ before: fw("Hyperlands", "OWS"), after: ours(true), answers: [false] });
ck("no to installing: nothing installed, nothing cleared", !s.go && s.cleared === 0);
s = await run({ before: fw("Hyperlands", "OWS", { own: { mark: "OWS", name: "Hyperlands", other: true } }), after: ours(true) });
ck("a third firmware's music there too: the page never offers to clear it", s.go && s.asked.join() === "otherSaved" && s.cleared === 0);
s = await run({ before: fw("", ""), after: ours(true) });
ck("over Felucca: a full backup file first, asked, nothing cleared by the page", s.go && s.files[0] === "Felucca" && s.asked.join() === "otherSaved" && s.cleared === 0);
s = await run({ before: fw("", "", { backup: false }), after: ours(true) });
ck("an unknown firmware that can't back up: asked as a stranger, no file, nothing cleared", s.go && !s.files.length && s.asked.join() === "stranger" && s.cleared === 0);
s = await run({ before: fw("Hyperlands", "OWS", { backup: false }), after: ours(true) });
ck("a version that can't back up: it says so, no file, nothing cleared", s.go && !s.files.length && s.asked.join() === "otherCant" && s.cleared === 0);
s = await run({ before: ours(false), after: ours(false) });
ck("an update of itself: no question", s.go && !s.asked.length && !s.files.length && s.cleared === 0);
s = await run({ before: fw("Hyperlands", "OWS"), after: ours(true), music: 0 });
ck("nothing saved on it: no question", s.go && !s.asked.length && s.cleared === 0);
s = await run({ before: null, after: ours(false) });
ck("no FM-1 answers (update mode): the installer goes on", s.go && !s.asked.length);
s = await run({ before: null, after: ours(false), id: "FM-1_015" });
ck("M-VAVE's own firmware: no question", s.go && !s.asked.length);
s = await run({ before: null, after: ours(false), id: "FM-1_920", answers: [false] });
ck("another maker's firmware: asked first, and a no installs nothing", !s.go && s.asked.join() === "stranger");
// ---- the backup button (Dec 28): all the music of whatever is on it, in that firmware's own file, or a plain no
const a2 = html.indexOf('$("save").addEventListener("click"'), save = html.slice(a2, html.indexOf('$("load").addEventListener', a2));
const a3 = html.indexOf("async function open("), open = html.slice(a3, html.indexOf("\n}\n", a3) + 3);
async function press(info, id = null, texts = { cantSave: "x" }) {
  const seen = { files: [], said: "", kind: "", from: null }; let click;
  const dep = {
    findFm1: async () => info && { info, link: { close() {}, request: async () => [] } }, midi: async () => ({}), looking: false, look() {}, busy() {}, seen: async () => {}, writing: false,
    $: () => ({ addEventListener: (_, f) => { click = f; } }), t: (k) => k, put: (s) => s, today: () => "2026-12-28", meta: {}, progress() {}, log() {}, what: () => "", BACKUP_CMD: {},
    say: (k, arg = "", kind = "") => { seen.said = k; seen.kind = kind; }, bad: (k) => { seen.said = k; seen.kind = "bad"; }, failWith: (e) => { seen.said = String(e); }, ask: async () => true,
    TEXT: { en: texts }, lang: "en", Updater: function () { this.find = async () => id && { id: { text: id }, link: { close() {} } }; },
    saveFile: (d, n) => seen.files.push(JSON.parse(d).format + " " + n.split("-backup")[0]),
    captureAll: async (_r, _v, _p, from) => ({ format: "own", from, songs: [1], sounds: [] }), captureBackup: async () => ({ format: "felucca-backup", objects: [] }),
  };
  new Function(...Object.keys(dep), open + code + save)(...Object.values(dep)); await click(); return seen;
}
s = await press(ours(false)); ck("backup button: our own music", s.files.join() === "own New" && s.said === "saved");
s = await press(fw("Hyperlands", "OWS")); ck("backup button over Hyperlands: its file, its name", s.files.join() === "own Hyperlands" && s.said === "saved");
s = await press(fw("", "")); ck("backup button over Felucca: its whole backup, projects too, under its name", s.files.join() === "felucca-backup Felucca" && s.said === "saved");
s = await press(fw("", "", { backup: false })); ck("backup button over a version that can't back up: says so, no file", !s.files.length && s.said === "oldFw");
s = await press(null, "FM-1_920"); ck("backup button over another maker's firmware: says it can't, no file", !s.files.length && s.said === "cantSave");
s = await press(null, "FM-1_920", {}); ck(".. a style without those words: as before", !s.files.length && s.said === "notfound");
s = await press(null); ck("backup button, no FM-1: not found", !s.files.length && s.said === "notfound");
console.log(failed ? "INSTALL PAGE TEST FAILED" : "install page test passed"); process.exit(failed ? 1 : 0);
