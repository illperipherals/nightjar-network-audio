// SPDX-License-Identifier: Apache-2.0
// The page: picks the folder, shows what is on the card, and runs the plans of core.js.
import { MOD_IDS, commit, foldersOf, inspect, planInstall, planRemove, zip } from "./core.js";
import { handleTree, pickedTree } from "./folder.js";

const $ = (id) => document.getElementById(id);
const TOP = "Native Instruments";
const PARTS = [
    { id: "plugins", name: "Nightjar Send and Receive", image: "plugin.png", alt: "Nightjar Send on the Maschine+",
      text: "The two plug-ins. Everything else needs them." },
    { id: "nightjar-panel", name: "Front panels", image: "panel.png", alt: "The front panel of Nightjar Send",
      text: "Screens of their own for both plug-ins, opened with the PANEL button." },
    { id: "nightjar-mixer", name: "Network mixer", image: "mixer.png", alt: "The network mixer with eight strips",
      text: "Every Send and Receive of the project on one page. SHIFT + MIXER opens it." },
];

let catalog, tree = null, writable = false, card = null;
const chosen = new Set();

const sha256 = async (data) =>
    [...new Uint8Array(await crypto.subtle.digest("SHA-256", data))].map((b) => b.toString(16).padStart(2, "0")).join("");

const loaded = new Map();
async function load(file) {
    if (!loaded.has(file.sha256)) {
        const answer = await fetch(`data/${file.sha256}`);
        if (!answer.ok) throw new Error(`Download failed (${answer.status}). Check your connection and try again.`);
        const data = new Uint8Array(await answer.arrayBuffer());
        if (await sha256(data) !== file.sha256) throw new Error("A download was damaged. Reload the page and try again.");
        loaded.set(file.sha256, data);
    }
    return loaded.get(file.sha256);
}

function say(id, text, kind = "") {
    $(id).textContent = text;
    $(id).className = `notice ${kind}`;
    $(id).hidden = !text;
}

function explain(error) {
    if (error.failed?.length) {
        return `${error.message}. These files could not be put back: ${error.failed.join(", ")}. `
            + (error.backup ? `They are in the backup, ${TOP}/${error.backup}.` : "Delete them on the card.");
    }
    const undone = error.failed ? " Everything is back to how it was." : "";
    if (error.name === "NotAllowedError" || error.cause?.name === "NotAllowedError") return `The browser didn't allow this page to change the folder.${undone}`;
    if (error.cause?.name === "QuotaExceededError") return `The card is full.${undone}`;
    return error.message + undone;
}

let busy = false;
async function working(output, job) {
    if (busy) return;
    busy = true;
    window.onbeforeunload = (event) => event.preventDefault();
    for (const button of document.querySelectorAll("button, input")) button.inert = true;
    try { await job(); } catch (error) {
        if (error.name !== "AbortError") { console.error(error); say(output, explain(error), "bad"); }
    } finally {
        busy = false;
        window.onbeforeunload = null;
        $("progress").hidden = true;
        for (const button of document.querySelectorAll("button, input")) button.inert = false;
    }
}

const stateOf = (id) => id === "plugins" ? card.plugins : card.mods[id];
const blocked = (id) => id === "plugins" ? "" : card.entryTaken ? "Another mod is in the way" : card.exported ? "" : "Press EXPORT on the Maschine+ first";

function describe(id) {
    const { state, installed } = stateOf(id), known = installed ? ` ${installed}` : "";
    const offered = id === "plugins" ? catalog.pluginsVersion : catalog.mods[id].version;
    return {
        new: ["Not on the card", ""],
        current: ["Up to date", "good"],
        older: [`On the card:${known}. This is ${offered}`, "due"],
        newer: [`On the card:${known}, newer than this page`, ""],
        other: [`On the card:${known || " unknown version"}, with other files`, "due"],
        off: ["On the card, but switched off", "due"],
    }[state];
}

function draw() {
    $("parts").replaceChildren(...PARTS.map((part) => {
        const row = document.createElement("div"), box = document.createElement("input"), body = document.createElement("div");
        row.className = "part";
        Object.assign(box, { type: "checkbox", id: `part-${part.id}`, checked: chosen.has(part.id), disabled: !!blocked(part.id) });
        box.addEventListener("change", () => { box.checked ? chosen.add(part.id) : chosen.delete(part.id); ready(); });
        const label = Object.assign(document.createElement("label"), { htmlFor: box.id, textContent: part.name });
        const text = Object.assign(document.createElement("p"), { textContent: part.text });
        const [words, kind] = blocked(part.id) ? [blocked(part.id), "due"] : describe(part.id);
        const state = Object.assign(document.createElement("span"), { className: `state ${kind}`, textContent: words });
        body.append(label, text, state);
        if (writable && stateOf(part.id).state !== "new") body.append(removeButton(part));
        row.append(box, body, Object.assign(document.createElement("img"), { src: `images/${part.image}`, alt: part.alt }));
        return row;
    }));
    const notes = [];
    if (card.entryTaken) notes.push("A mod on this card uses Maschine's start script (Controllers.lua) without the shared mod loader. The front panels and the mixer can't run beside it. The plug-ins can.");
    else if (!card.exported) notes.push("The front panels and the mixer need Maschine's own files on the card. On the Maschine+, press EXPORT in Settings > SYSTEM > ADVANCED > Custom Resources, then choose the folder again.");
    if (card.oldPanel) notes.push("An older version of the front panels is on this card. Installing them here replaces it, and leaves other people's changes in the same files alone.");
    if (card.otherMods.length) notes.push(`Other mods on this card stay as they are: ${card.otherMods.join(", ")}.`);
    $("notes").replaceChildren(...notes.map((text) => Object.assign(document.createElement("p"), { className: "notice", textContent: text })));
    ready();
}

function removeButton(part) {
    const button = Object.assign(document.createElement("button"), { textContent: "Remove" });
    let sure = false;
    button.addEventListener("click", () => {
        if (!sure) {
            sure = true;
            button.textContent = part.id === "plugins" ? "Remove now? Take them out of your projects first" : "Remove now?";
            return;
        }
        working("result", async () => {
            const want = { plugins: part.id === "plugins", mods: part.id === "plugins" ? [] : [part.id] };
            const backup = await run(await planRemove(tree, want));
            for (const folder of foldersOf(want)) await tree.prune(folder).catch(() => {});
            await look();
            finish(`Removed: ${part.name}.`, backup, want, true);
        });
    });
    return button;
}

function ready() {
    $("go").disabled = !chosen.size;
    $("go").textContent = writable ? "Install on the card" : "Make the ZIP";
}

async function look() {
    card = await inspect(tree, catalog, sha256);
    chosen.clear();
    const fresh = PARTS.every(({ id }) => stateOf(id).state === "new");
    for (const { id } of PARTS) if (!blocked(id) && (fresh || ["older", "other", "off"].includes(stateOf(id).state))) chosen.add(id);
    draw();
    $("choose").hidden = false;
}

async function connect(newTree, canWrite, looksRight) {
    tree = newTree;
    writable = canWrite;
    say("result", "");
    $("after").hidden = true;
    await look();
    if (looksRight) say("card", canWrite ? "Connected." : "Folder read. Nothing on it will be changed.", "good");
    else say("card", "This folder has no Maschine Resources or VST in it. Is it the one on the SD card? The Mac or PC has a folder of the same name.", "bad");
}

function run(steps) {
    $("progress").hidden = false;
    $("progress").value = 0;
    const stamp = new Date().toISOString().slice(0, 19).replace("T", " ").replaceAll(":", "-");
    return commit(tree, steps, { stamp, progress: (done, total) => { $("progress").value = done / total; } });
}

function finish(text, backup, { plugins, mods }, removed = false) {
    say("result", text + (backup ? ` The files from before are in ${TOP}/${backup}.` : ""), "good");
    const steps = writable ? [] : ["Unzip the download. Copy what is inside its folder Native Instruments into the same folders on the card. On a Mac choose Merge, never Replace: that would delete your other files."];
    steps.push("Eject the drive on this computer first. Then press DISCONNECT on the Maschine+.");
    if (plugins) steps.push("In Settings > SYSTEM > ADVANCED > VST, switch Custom VSTs on and press RESCAN.");
    if (mods.length) steps.push("In Settings > SYSTEM > ADVANCED > Custom Resources, switch it on and press RELOAD.");
    if (!removed) steps.push(plugins ? "Add Nightjar Send after the instrument of a sound, or Nightjar Receive to an empty sound." : "Select a sound with a Nightjar plug-in.");
    if (!removed && mods.includes("nightjar-panel")) steps.push("Press PANEL (button 4 above the displays) on the plug-in's page for its front panel.");
    if (!removed && mods.includes("nightjar-mixer")) steps.push("Press SHIFT + MIXER for the network mixer.");
    $("next").replaceChildren(...steps.map((step) => Object.assign(document.createElement("li"), { textContent: step })));
    $("after").hidden = false;
}

function download(data, name) {
    const link = Object.assign(document.createElement("a"), { href: URL.createObjectURL(new Blob([data], { type: "application/zip" })), download: name });
    link.click();
    setTimeout(() => URL.revokeObjectURL(link.href), 60000);
}

const child = (folder, name) => folder.getDirectoryHandle(name).catch(() => null);

$("pick").addEventListener("click", () => working("card", async () => {
    let folder = await showDirectoryPicker({ id: "nightjar-card", mode: "readwrite" });
    if (folder.name !== TOP) folder = await child(folder, TOP);
    if (!folder) throw new Error(`Pick the folder ${TOP} on the card.`);
    await connect(handleTree(folder), true, await child(folder, "Maschine Resources") || await child(folder, "VST"));
}));

$("pickRead").addEventListener("click", () => $("files").click());
$("files").addEventListener("change", () => working("card", async () => {
    const files = [...$("files").files];
    $("files").value = "";
    if (!files.length) return;
    if (!files[0].webkitRelativePath.split("/").includes(TOP)) throw new Error(`Pick the folder ${TOP} on the card.`);
    await connect(pickedTree(files, TOP), false, files.some((f) => /\/(Maschine Resources|VST)\//.test(f.webkitRelativePath)));
}));

$("go").addEventListener("click", () => working("result", async () => {
    say("result", "Working. Keep the card connected.");
    $("after").hidden = true;
    const want = { plugins: chosen.has("plugins"), mods: MOD_IDS.filter((id) => chosen.has(id)) };
    const names = PARTS.filter(({ id }) => chosen.has(id)).map(({ name }) => name).join(", ");
    const steps = await planInstall(tree, catalog, load, want);
    if (!steps.length) { finish("Everything was already there. Nothing was changed.", null, want); return; }
    if (writable) {
        const backup = await run(steps);
        await look();
        finish(`Installed ${names} (${catalog.version}), and checked every file.`, backup, want);
    } else {
        // A file can come twice; the last one counts. A ZIP can't delete old files, and nothing uses those.
        const last = new Map(steps.map(({ path, data }) => [`${TOP}/${path}`, data]));
        download(zip([...last].filter(([, data]) => data)), `nightjar-card-${catalog.version}.zip`);
        finish("Your ZIP is ready. It fits this card only, because it holds the list of its mods.", null, want);
    }
}));

$("live").addEventListener("click", () => working("liveResult", async () => {
    const folder = await showDirectoryPicker({ id: "nightjar-live", mode: "readwrite", startIn: "music" });
    if (folder.name !== "User Library" && !await child(folder, "Remote Scripts")) throw new Error("Pick Live's folder User Library.");
    const library = handleTree(folder);
    for (const file of catalog.live) {
        const data = await load(file);
        await library.write(file.path, data);
        if (await sha256(await library.read(file.path)) !== file.sha256) throw new Error("The script was not written correctly. Try again.");
    }
    say("liveResult", "Installed. Quit Live and open it again, then choose Nightjar under Control Surface in Live's settings for MIDI. Leave its input and output on None. On the Maschine+, open the mixer for a few seconds.", "good");
}));

if (typeof showDirectoryPicker !== "function") {
    for (const id of ["direct", "liveDirect"]) $(id).hidden = true;
    for (const id of ["indirect", "liveIndirect"]) $(id).hidden = false;
}
await working("card", async () => {
    const answer = await fetch("catalog.json", { cache: "no-cache" });
    if (!answer.ok) throw new Error("The list of files could not be loaded. Reload the page.");
    catalog = await answer.json();
    $("version").textContent = catalog.version;
    const link = (href, text) => Object.assign(document.createElement("a"), { href, textContent: text });
    $("legal").append("The source of exactly these files: ",
        link(`https://github.com/illperipherals/nightjar-network-audio/tree/${catalog.commit}`, `Nightjar ${catalog.version}`), " and ",
        link(`https://github.com/illperipherals/maschine-mod-loader/tree/${catalog.loaderCommit}`, "the mod loader"), ".");
});
