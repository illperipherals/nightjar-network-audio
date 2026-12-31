// SPDX-License-Identifier: Apache-2.0
import { drawCloud, watch } from "./cloud.js";
import { countdown, people } from "./calls.js";
import { glow, listenLive } from "./live.js";
import { drawQr } from "./qr.js";

const at = (id) => document.getElementById(id);
let joining = false, open = false;

// The address for the phones: the performer's own name if there is a certificate for it, or a number, because some phones can't
// find maschine-plus.local. A number that this screen came by is known to work, so it goes before the one the server tells
function showAddress(state) {
  const port = location.port ? `:${location.port}` : "", byNumber = /^[\d.]+$/.test(location.hostname) && !location.hostname.startsWith("127.");
  const host = (state.secure_name || !byNumber && state.address || location.hostname) + port;
  at("address").textContent = host;
  at("scan-text").textContent = joining ? "Scan to join" : "Scan to send";
  at("scan").hidden = !(joining || open) || !drawQr(at("code"), `http${state.secure_name ? "s" : ""}://${host}`);
}
let last = { secure_name: "", address: "" };
showAddress(last);
const callNews = countdown((call, left) => {
  at("call").hidden = !call;
  at("cloud").hidden = !!call;
  if (joining !== !!(call && left > 0)) {
    joining = !joining;
    if (call) open = false;             // until the next news: at the moment itself and after it nobody can join
    showAddress(last);
  }
  const now = call && left <= 0 && left > -call.seconds;
  document.body.classList.toggle("now", !!now);
  if (!call) return;
  at("doors").textContent = "Join in on your phone:";
  at("address").hidden = false;
  at("call-text").textContent = call.text;
  at("call-count").textContent = left > 0 ? Math.ceil(left) : now ? "NOW!" : "";
  at("call-note").textContent = left > 0 ? call.joined ? people(call.joined) : "Join in on your phone" : now ? "" : "Mixing the crowd…";
});
watch((state) => {
  last = state;
  open = (state.open || !!state.chop) && !state.call;
  callNews(state.call);
  showAddress(state);
  drawCloud(at("cloud"), state.tags, { empty: "The first tag is yours" });
  if (state.call) return;               // it has its own words there
  at("doors").textContent = state.chop ? "Chop the beat on your phone:" : state.open ? "Send a sound:" : "Uploads are closed";
  at("address").hidden = !open;
}, () => { at("doors").textContent = "No connection"; at("address").hidden = at("scan").hidden = true; });
listenLive(({ tags, call }) => {
  if (!tags) return callNews(call);
  for (const item of at("cloud").children) if (tags.includes(item.dataset.tag)) glow(item);
});
