// SPDX-License-Identifier: Apache-2.0
import { drawCloud, watch } from "./cloud.js";
import { glow, listenLive } from "./live.js";

const at = (id) => document.getElementById(id);
at("address").textContent = location.host;
watch((state) => {
  drawCloud(at("cloud"), state.tags, { empty: "The first tag is yours" });
  at("doors").textContent = state.open ? "Send a sound:" : "Uploads are closed";
  at("address").hidden = !state.open;
}, () => { at("doors").textContent = "No connection"; at("address").hidden = true; });
listenLive(({ tags }) => {
  for (const item of at("cloud").children) if (tags.includes(item.dataset.tag)) glow(item);
});
