// SPDX-License-Identifier: Apache-2.0
// The tag cloud and what the server knows, for the page of the guests and the one for the big screen

// How big a tag is, from 0 to 1, by how often it was used. By the root, so that one favourite doesn't flatten the rest
export function weigh(count, most) {
  return most <= 1 ? 0.35 : Math.sqrt(Math.max(0, count - 1) / (most - 1));
}

// Draws the tags into an element and keeps those that stay, so that they grow in place. onTag makes them buttons
export function drawCloud(element, tags, { onTag, chosen = [], empty = "" } = {}) {
  const most = Math.max(0, ...tags.map((entry) => entry.count));
  const old = new Map([...element.children].map((child) => [child.dataset.tag, child]));
  let place = element.firstChild;
  for (const { tag, count } of tags) {
    let item = old.get(tag);
    old.delete(tag);
    if (!item) {
      item = document.createElement(onTag ? "button" : "span");
      item.dataset.tag = tag;
      item.textContent = tag;
      if (onTag) {
        item.type = "button";
        item.addEventListener("click", () => onTag(tag));
      }
    }
    item.style.setProperty("--weight", weigh(count, most).toFixed(3));
    if (count) item.title = count === 1 ? "1 sound" : `${count} sounds`;
    if (onTag) item.setAttribute("aria-pressed", String(chosen.includes(tag)));
    if (item === place) place = place.nextSibling;
    else element.insertBefore(item, place);
  }
  for (const child of old.values()) child.remove();
  if (!tags.length && empty) {
    const note = document.createElement("p");
    note.className = "soft";
    note.dataset.tag = "";
    note.textContent = empty;
    element.append(note);
  }
}

// Asks the server for news again and again, less often while it doesn't answer or nobody looks
export function watch(onState, onLost) {
  let failures = 0;
  async function look() {
    if (!document.hidden) {
      try {
        const answer = await fetch("api/state", { cache: "no-cache", signal: AbortSignal.timeout?.(8000) });
        if (!answer.ok) throw new Error(String(answer.status));
        onState(await answer.json());
        failures = 0;
      } catch {
        failures += 1;
        if (failures > 1) onLost();
      }
    }
    // Not all phones at the same moment
    setTimeout(look, Math.min(20000, 3000 * (1 + failures)) * (0.85 + 0.3 * Math.random()));
  }
  look();
  return look;
}
