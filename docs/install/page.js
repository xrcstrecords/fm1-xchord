// SPDX-License-Identifier: GPL-3.0-only
// FM1-xchord's install page: the standalone firmware over WebMIDI with fm1-dock's fm1install.js (Felucca's update).
import { catalog, loadPackage, installOn } from "./fm1install.js";

const $ = (id) => document.getElementById(id);
const SAY = {
  nomidi: "This browser cannot reach the FM-1: open the page in Chrome or Edge on a computer.",
  denied: "MIDI (SysEx) was not allowed. Allow MIDI in the site settings (the address bar) and press again.",
  notfound: "FM-1 not found. Plug it in with a USB data cable, close other apps that use MIDI, and press again.",
  foreign: "The FM-1 is in the update mode of another firmware: finish that update with its own installer first.",
  stopped: "Stopped. Replug the USB cable and press Install again: the FM-1 stays in update mode until it is finished.",
  lost: "The USB connection was lost. Replug it and press Install again: the FM-1 stays in update mode until it is finished.",
  noloader: "The FM-1 in update mode was not found. Replug the USB cable and press Install again.",
  noreturn: "The FM-1 did not come back. Switch it off and on.",
  mismatch: "Written, but the FM-1 reports another firmware: ",
  badpkg: "The file on this page failed its check, nothing was written. Reload the page. ",
  badreq: "The FM-1 asked for something outside the package; nothing more was sent. ",
  start: "Starting the update", verify: "The FM-1 checks the package", loader: "Switching to update mode",
  write: "Writing: do not unplug the FM-1", reboot: "Restarting",
};
const fresh = (e) => ({ ...e, file: `${e.file}?v=${(e.sha256 || "").slice(0, 12)}` });
const explain = (e) => (SAY[e.code] ? SAY[e.code] + (e.code === "mismatch" ? e.detail || "" :
  ["badpkg", "badreq"].includes(e.code) ? e.message : "") : `Error: ${e.message}`);
const fail = (code) => Object.assign(new Error(code), { code });
async function midiAccess() {
  if (!navigator.requestMIDIAccess) throw fail("nomidi");
  try { return await navigator.requestMIDIAccess({ sysex: true }); } catch (_) { throw fail("denied"); }
}

catalog().then((cat) => {
  const entry = cat.firmwares.xchord;
  const btn = $("btn"), bar = $("bar"), status = $("status");
  const say = (t) => { status.textContent = t; };
  btn.textContent = `Install ${entry.name} ${entry.version}`;
  btn.disabled = !navigator.requestMIDIAccess;
  if (!navigator.requestMIDIAccess) say(SAY.nomidi);
  let pkg = null, busy = false;
  btn.addEventListener("click", async () => {
    if (busy) return;
    busy = true; btn.disabled = true;
    try {
      pkg ||= await loadPackage(fresh(entry));
      const midi = await midiAccess();
      say("Looking for the FM-1 …");
      const reads = Math.ceil(pkg.image.length / 512);
      const step = (k, n) => {
        if (k === "verify") { bar.hidden = false; bar.value = Math.min(10, n / 8); }
        if (k === "write") { bar.hidden = false; bar.value = 10 + Math.min(89, (89 * n) / reads); }
        if (k === "done") { bar.value = 100; return; }
        if (SAY[k]) say(SAY[k] + (k === "write" ? ` (${Math.round(bar.value)} %)` : ""));
      };
      const got = await installOn(midi, pkg, `${entry.name} ${entry.version}`, async (q) => confirm(q), step);
      say(got === null ? "Cancelled: nothing was written." : `Done: the FM-1 runs ${entry.name} ${entry.version} (${got}).`);
    } catch (e) { say(explain(e)); console.error(e); }
    busy = false; btn.disabled = false;
  });
}).catch((e) => { $("status").textContent = `Could not load the package list (${e.message}).`; });
