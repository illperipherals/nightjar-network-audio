// SPDX-License-Identifier: Apache-2.0
// The recordings of this phone. They stay in the browser's own storage by themselves, so none is lost when sending fails or
// the page is closed. The browser may clear that some day, and the page is only there at the show: "Save" makes a file of one
const MOST = 30;

let opened = null;
function open() {
  return (opened ??= new Promise((done, fail) => {
    const request = indexedDB.open("nightjar-drop", 1);
    request.onupgradeneeded = () => request.result.createObjectStore("sounds", { keyPath: "id", autoIncrement: true });
    request.onsuccess = () => done(request.result);
    request.onerror = () => fail(request.error);
  }));
}

// One step in the storage. Without storage, as in some private windows, the answer is undefined and nothing breaks
async function ask(mode, work) {
  try {
    const store = (await open()).transaction("sounds", mode).objectStore("sounds");
    return await new Promise((done, fail) => {
      const request = work(store);
      request.onsuccess = () => done(request.result);
      request.onerror = () => fail(request.error);
      store.transaction.onabort = () => fail(store.transaction.error);        // the storage is full
    });
  } catch { return undefined; }
}

// { name, seconds, time, wav }, wav as an ArrayBuffer: older iPhones can't store a Blob
export const all = async () => (await ask("readonly", (store) => store.getAll()) ?? []).reverse();
export const remove = (id) => ask("readwrite", (store) => store.delete(id));
export async function keep(sound) {
  const id = await ask("readwrite", (store) => store.add(sound));
  for (const old of (await all()).slice(MOST)) await remove(old.id);
  return id;
}
export async function rename(id, name) {
  const sound = await ask("readonly", (store) => store.get(id));
  if (sound) await ask("readwrite", (store) => store.put({ ...sound, name }));
}

// As a file on the phone. iPhones put it into Files from the share sheet; elsewhere it is a download
export async function save({ name, wav }) {
  const title = (name || "My sound").replace(/[^\p{L}\p{N} _-]+/gu, "").trim() || "My sound";
  const file = new File([wav], `${title}.wav`, { type: "audio/wav" });
  const apple = /iPhone|iPad|iPod/.test(navigator.userAgent) || navigator.platform === "MacIntel" && navigator.maxTouchPoints > 1;
  if (apple && navigator.canShare?.({ files: [file] })) {
    try { await navigator.share({ files: [file] }); } catch { /* closed again */ }
    return;
  }
  const link = document.createElement("a");
  link.href = URL.createObjectURL(file);
  link.download = file.name;
  link.click();
  setTimeout(() => URL.revokeObjectURL(link.href), 60000);
}
