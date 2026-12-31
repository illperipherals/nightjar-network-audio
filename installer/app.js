// SPDX-License-Identifier: Apache-2.0
// The page: picks the folder, shows what is on the card, and runs the plans of core.js.
import { MOD_IDS, commit, foldersOf, inspect, planInstall, planRemove, zip } from "./core.js";
import { handleTree, pickedTree } from "./folder.js";

const $ = (id) => document.getElementById(id);
const TOP = "Native Instruments";
const PARTS = [
    { id: "plugins", name: "Nightjar Send and Receive", image: "plugin.png", alt: "Nightjar Send on the Maschine+",
      text: "The panels and the mixer need them." },
    { id: "nightjar-panel", name: "Front panels", image: "panel.png", alt: "The front panel of Nightjar Send",
      text: "Opens with the PANEL button." },
    { id: "nightjar-mixer", name: "Network mixer", image: "mixer.png", alt: "The network mixer with eight strips",
      text: "All on one page. Opens with SHIFT + MIXER." },
    // Only installed when somebody ticks it
    { id: "nightjar-drop", name: "Nightjar Drop", image: "drop.png", alt: "The list of sounds that people sent", test: true,
      text: "Sounds from phones to your pads. SHIFT + SAMPLE. ",
      guide: "https://github.com/illperipherals/nightjar-network-audio/blob/main/docs/DROP.md" },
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
        older: [`Update${known} to ${offered}`, "due"],
        newer: [`Newer on the card:${known}`, ""],
        other: ["Files differ from this version", "due"],
        off: ["Switched off", "due"],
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
        if (part.guide) text.append(Object.assign(document.createElement("a"), { href: part.guide, target: "_blank", textContent: "Guide" }));
        body.append(label);
        if (part.test) body.append(Object.assign(document.createElement("span"), { className: "badge", textContent: "Pre-release" }));
        body.append(state);
        if (writable && stateOf(part.id).state !== "new") body.append(removeButton(part));
        body.append(text);
        row.append(box, body, Object.assign(document.createElement("img"), { src: `images/${part.image}`, alt: part.alt }));
        return row;
    }));
    const notes = [];
    if (card.entryTaken) notes.push("Another mod on this card blocks everything but the plug-ins (it uses Controllers.lua without the mod loader).");
    else if (!card.exported) notes.push("For everything but the plug-ins, press EXPORT on the Maschine+ (Settings > SYSTEM > ADVANCED > Custom Resources), then choose the folder again.");
    if (card.oldPanel) notes.push("Installing the front panels replaces the old ones. Other mods' changes stay.");
    if (card.otherMods.length) notes.push(`Other mods stay as they are: ${card.otherMods.join(", ")}.`);
    $("notes").replaceChildren(...notes.map((text) => Object.assign(document.createElement("p"), { className: "notice", textContent: text })));
    ready();
}

function removeButton(part) {
    const button = Object.assign(document.createElement("button"), { textContent: "Remove" });
    let sure = false;
    button.addEventListener("click", () => {
        if (!sure) {
            sure = true;
            button.textContent = part.id === "plugins" ? "Remove? Take them out of your projects first" : "Really remove?";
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
    $("go").textContent = writable ? "Install" : "Make the ZIP";
}

async function look() {
    card = await inspect(tree, catalog, sha256);
    chosen.clear();
    const usual = PARTS.filter((part) => !part.test), fresh = usual.every(({ id }) => stateOf(id).state === "new");
    for (const { id, test } of PARTS) {
        const due = test ? ["older", "other"] : ["older", "other", "off", fresh && "new"];
        if (!blocked(id) && due.includes(stateOf(id).state)) chosen.add(id);
    }
    draw();
    $("choose").hidden = false;
}

async function connect(newTree, canWrite, looksRight) {
    tree = newTree;
    writable = canWrite;
    say("result", "");
    $("after").hidden = true;
    await look();
    if (looksRight) say("card", canWrite ? "Connected." : "Folder read.", "good");
    else say("card", "Is this the SD card? Your computer has a folder with the same name.", "bad");
}

function run(steps) {
    $("progress").hidden = false;
    $("progress").value = 0;
    const stamp = new Date().toISOString().slice(0, 19).replace("T", " ").replaceAll(":", "-");
    return commit(tree, steps, { stamp, progress: (done, total) => { $("progress").value = done / total; } });
}

function finish(text, backup, { plugins, mods }, removed = false) {
    say("result", text + (backup ? ` Backup: ${TOP}/${backup}` : ""), "good");
    const steps = writable ? [] : ["Unzip, and copy the contents of Native Instruments into the same folder on the card. On a Mac choose Merge. Replace would delete your other files."];
    steps.push("Eject the card, then press DISCONNECT on the Maschine+.");
    const where = "In Settings > SYSTEM > ADVANCED, switch on ", vst = "Custom VSTs and press RESCAN", custom = "Custom Resources and press RELOAD";
    if (plugins || mods.length) steps.push(where + [plugins && vst, mods.length && custom].filter(Boolean).join(", then ") + ".");
    const drop = mods.includes("nightjar-drop");
    if (!removed && (plugins || mods.length > drop)) steps.push("Add Nightjar Send after a sound's instrument, or Nightjar Receive to an empty sound.");
    if (!removed && drop) steps.push("For Nightjar Drop, save your project, press SHIFT + SAMPLE, then CROWD and START. The address for the phones is on the screen.");
    $("next").replaceChildren(...steps.map((step) => Object.assign(document.createElement("li"), { textContent: step })));
    $("after").hidden = false;
    $("after").scrollIntoView({ block: "nearest" });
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
    const steps = await planInstall(tree, catalog, load, want);
    if (!steps.length) { finish("Already up to date.", null, want); return; }
    if (writable) {
        const backup = await run(steps);
        await look();
        finish("Installed.", backup, want);
    } else {
        // A file can come twice; the last one counts. A ZIP can't delete old files, and nothing uses those.
        const last = new Map(steps.map(({ path, data }) => [`${TOP}/${path}`, data]));
        download(zip([...last].filter(([, data]) => data)), `nightjar-card-${catalog.version}.zip`);
        finish("Your ZIP is ready. Use it for this card only.", null, want);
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
    say("liveResult", "Installed. Restart Live, then choose Nightjar as a Control Surface in its MIDI settings, with input and output on None.", "good");
}));

if (typeof showDirectoryPicker !== "function") {
    for (const id of ["direct", "pick", "liveDirect"]) $(id).hidden = true;
    for (const id of ["indirect", "pickRead", "liveIndirect"]) $(id).hidden = false;
}
await working("card", async () => {
    const answer = await fetch("catalog.json", { cache: "no-cache" });
    if (!answer.ok) throw new Error("The list of files could not be loaded. Reload the page.");
    catalog = await answer.json();
    $("version").textContent = catalog.version;
    const link = (href, text) => Object.assign(document.createElement("a"), { href, textContent: text });
    $("legal").append("Source: ",
        link(`https://github.com/illperipherals/nightjar-network-audio/tree/${catalog.commit}`, `Nightjar ${catalog.version}`), ", ",
        link(`https://github.com/illperipherals/nightjar-network-audio/tree/${catalog.mods["nightjar-drop"].commit}/drop`, `Drop ${catalog.mods["nightjar-drop"].version}`), " and ",
        link(`https://github.com/illperipherals/maschine-mod-loader/tree/${catalog.loaderCommit}`, "the mod loader"), ".");
});
