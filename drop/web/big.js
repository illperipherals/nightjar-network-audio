// SPDX-License-Identifier: Apache-2.0
import { drawCloud, watch } from "./cloud.js";
import { countdown, people } from "./calls.js";
import { glow, listenLive } from "./live.js";

const at = (id) => document.getElementById(id);
at("address").textContent = location.host;
const callNews = countdown((call, left) => {
  at("call").hidden = !call;
  at("cloud").hidden = !!call;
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
  callNews(state.call);
  drawCloud(at("cloud"), state.tags, { empty: "The first tag is yours" });
  if (state.call) return;               // it has its own words there
  at("doors").textContent = state.open ? "Send a sound:" : "Uploads are closed";
  at("address").hidden = !state.open;
}, () => { at("doors").textContent = "No connection"; at("address").hidden = true; });
listenLive(({ tags, call }) => {
  if (!tags) return callNews(call);
  for (const item of at("cloud").children) if (tags.includes(item.dataset.tag)) glow(item);
});
