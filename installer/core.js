// SPDX-License-Identifier: Apache-2.0
// What the installer changes on the card. Nothing here touches the page or the browser's file access: it works on a
// "tree" with read(path) and list(folder), so the tests can run it on a made-up card.
//
// An install or removal is first planned completely, as an ordered list of { path, data }, where data null deletes the
// file. commit() then backs up, writes and checks, and puts everything back if a step fails.
//
// The mod part does the same as modtool.py of github.com/illperipherals/maschine-mod-loader; test/run.mjs compares them.

export const VERSION_DIR = "3.7.3";
export const BACKUPS = "Nightjar Backups/";
const RESOURCES = "Maschine Resources/";
const CUSTOM = `${RESOURCES}Custom/${VERSION_DIR}/`;
const BUILTIN = `${RESOURCES}Built-in/${VERSION_DIR}/`;
const HW = "Maschine/HW/MaschineMH1071/";
const ENTRY = "Scripts/Maschine/Controllers.lua";
const MODS = "Scripts/Mods/";
const STYLES = `stylesheets/${HW}Mods/`;
const PICTURES = "pictures/Maschine/HW/MH1071/Mods/";
const HOST = `stylesheets/${HW}ExpandYourSoundPage.txt`;
const BEGIN = "// MODS BEGIN (written by modtool.py)", END = "// MODS END";

export const PLUGINS = ["NightjarSend", "NightjarReceive"];
export const MOD_IDS = ["nightjar-panel", "nightjar-mixer", "nightjar-drop"];
// This mod guesses which instrument it sees, so it has to be asked last: new mods go before it.
const STAYS_LAST = "kosheqi-panels";

const encoder = new TextEncoder(), decoder = new TextDecoder("utf-8", { ignoreBOM: true });
const bytes = (text) => encoder.encode(text);
export const same = (a, b) => a === b || (!!a && !!b && a.length === b.length && a.every((x, i) => x === b[i]));

async function text(tree, path) {
    const data = await tree.read(path);
    return data && decoder.decode(data);
}

// ---------------------------------------------------------------------------------------------------------------------
// The mod loader's files

const readEnabled = async (tree) =>
    [...((await text(tree, CUSTOM + MODS + "enabled.lua")) ?? "").matchAll(/"([^"]+)"/g)].map((m) => m[1]);
const enabledFile = (ids) => bytes("return {" + ids.map((id) => `\n    "${id}",`).join("") + "\n}\n");

function strip(css) {
    if (!css.includes(BEGIN)) return css;
    if (!css.includes(END)) throw new Error(`${HOST}: the end of the mods' part is missing. Nothing was changed.`);
    return css.slice(0, css.indexOf(BEGIN)) + css.slice(css.indexOf(END) + END.length).replace(/^[\r\n]+/, "");
}

/** Where a file of a mod folder goes on the card. */
function modPath(id, file) {
    if (file === "style.txt") return `${CUSTOM}${STYLES}${id}.txt`;
    if (file.startsWith("pictures/")) return `${CUSTOM}${PICTURES}${id}/${file.slice(9)}`;
    return `${CUSTOM}${MODS}${id}/${file}`;
}

async function modFilesOnCard(tree, id) {
    const found = [...await tree.list(`${CUSTOM}${MODS}${id}/`), ...await tree.list(`${CUSTOM}${PICTURES}${id}/`)];
    if (await tree.read(`${CUSTOM}${STYLES}${id}.txt`)) found.push(`${CUSTOM}${STYLES}${id}.txt`);
    return found;
}

/** The stylesheet that imports those of all mods; null data removes nothing, undefined means no step is needed. */
async function hostFile(tree, ids, stylesAfter) {
    const custom = await text(tree, CUSTOM + HOST);
    const styled = [];
    for (const id of ids) if (await stylesAfter(id)) styled.push(id);
    if (!styled.length) return custom?.includes(BEGIN) ? bytes(strip(custom)) : undefined;
    const base = custom ?? await text(tree, BUILTIN + HOST);
    if (base === null) throw new Error(NO_EXPORT);
    const imports = styled.map((id) => `@import url("${HW}Mods/${id}.txt");`);
    return bytes([BEGIN, ...imports, END, "", ""].join("\n") + strip(base));
}
export const NO_EXPORT = "Maschine's own files are missing on the card. Press EXPORT on the Maschine+ first.";

// ---------------------------------------------------------------------------------------------------------------------
// The panel as it was installed before the mod loader, by panel/make_overlay.py: changes in three files of Maschine.
// They have to go, or both panels run. Changes by others in the same files stay.

const CUTS = {
    "Scripts/Maschine/MaschineMH1071/MaschineControllerMH1071.lua":
        /\n    -- Nightjar's PANEL page, on a page id .*?\n    end\n/gs,
    "Scripts/Maschine/MaschineMK3/Pages/ControlPageMK3.lua":
        /\n-- NIGHTJAR PANELS BEGIN .*?-- NIGHTJAR PANELS END\n/gs,
    [`stylesheets/${HW}MaschineMH1071Styles.txt`]:
        /@import url\("Maschine\/HW\/MaschineMH1071\/NightjarPanelPage\.txt"\);\n/g,
};

async function removeOldPanel(tree) {
    const steps = [];
    for (const [name, cut] of Object.entries(CUTS)) {
        const before = await text(tree, CUSTOM + name);
        if (!before?.includes("Nightjar")) continue;
        const after = before.replace(cut, "");
        if ((before.match(cut) ?? []).length > 1 || after.includes("Nightjar")) {
            throw new Error(`${name} has changes for Nightjar that this page doesn't know. Nothing was changed.`);
        }
        steps.push({ path: CUSTOM + name, data: bytes(after) });
    }
    return steps;
}

// ---------------------------------------------------------------------------------------------------------------------
// What is on the card

const compare = (a, b) => {
    const [x, y] = [a, b].map((v) => v.split(".").map(Number));
    for (let i = 0; i < 3; i++) if ((x[i] ?? 0) !== (y[i] ?? 0)) return (x[i] ?? 0) - (y[i] ?? 0);
    return 0;
};

/** state: new, current, older, newer or other (same version, different files). digest(data) gives a SHA-256 in hex. */
async function stateOf(tree, wanted, version, installed, digest) {
    let there = 0, equal = 0;
    for (const { path, sha256 } of wanted) {
        const data = await tree.read(path);
        if (data) there++;
        if (data && await digest(data) === sha256) equal++;
    }
    if (!there) return { state: "new" };
    if (equal === wanted.length) return { state: "current", installed };
    const order = installed ? compare(installed, version) : 0;
    return { state: order < 0 ? "older" : order > 0 ? "newer" : "other", installed };
}

export async function inspect(tree, catalog, digest) {
    const result = { plugins: null, mods: {} };
    const info = await text(tree, `VST/${PLUGINS[0]}.vst3/Contents/Resources/moduleinfo.json`)
        ?? await text(tree, `VST/${PLUGINS[1]}.vst3/Contents/Resources/moduleinfo.json`);
    result.plugins = await stateOf(tree, catalog.plugins, catalog.pluginsVersion, info?.match(/"Version":\s*"([\d.]+)"/)?.[1], digest);

    const ids = await readEnabled(tree);
    for (const id of MOD_IDS) {
        const wanted = catalog.mods[id].files.map((f) => ({ path: modPath(id, f.path), sha256: f.sha256 }));
        const lua = await text(tree, modPath(id, "mod.lua"));
        const found = await stateOf(tree, wanted, catalog.mods[id].version, lua?.match(/\bversion\s*=\s*"([\d.]+)"/)?.[1], digest);
        // Files without an entry in the list don't run
        if (found.state !== "new" && !ids.includes(id)) found.state = "off";
        result.mods[id] = found;
    }
    const entry = await text(tree, CUSTOM + ENTRY);
    result.entryTaken = !!entry && !entry.includes("Scripts/Mods/loader");
    result.oldPanel = false;
    for (const name of Object.keys(CUTS)) result.oldPanel ||= !!(await text(tree, CUSTOM + name))?.includes("Nightjar");
    result.exported = !!(await tree.read(CUSTOM + HOST) ?? await tree.read(BUILTIN + HOST));
    result.otherMods = ids.filter((id) => !MOD_IDS.includes(id));
    return result;
}

// ---------------------------------------------------------------------------------------------------------------------
// Plans. load(file) gives the checked bytes of a file of the catalog.

async function planPlugins(tree, catalog, load) {
    const steps = [], wanted = new Set(catalog.plugins.map((f) => f.path));
    for (const name of PLUGINS) {
        for (const path of await tree.list(`VST/${name}.vst3/`)) if (!wanted.has(path)) steps.push({ path, data: null });
    }
    // The plug-ins themselves last
    const files = [...catalog.plugins].sort((a, b) => a.path.endsWith(".so") - b.path.endsWith(".so"));
    for (const file of files) steps.push({ path: file.path, data: await load(file) });
    return steps;
}

const api = (lua) => Number(lua?.match(/^local API = (\d+)/m)?.[1] ?? 0);

async function planMods(tree, catalog, load, add, remove = []) {
    const entry = await text(tree, CUSTOM + ENTRY);
    if (add.length && entry && !entry.includes("Scripts/Mods/loader")) {
        throw new Error("Another mod that doesn't use the mod loader has taken Controllers.lua on this card. Nothing was changed.");
    }
    const ids = await readEnabled(tree);
    const steps = [], styles = new Map();
    // Off while their files change
    const busy = [...add, ...remove];
    if (ids.some((id) => busy.includes(id))) {
        steps.push({ path: `${CUSTOM}${MODS}enabled.lua`, data: enabledFile(ids.filter((id) => !busy.includes(id))) });
    }
    if (add.includes("nightjar-panel")) steps.push(...await removeOldPanel(tree));

    for (const id of add) {
        const files = catalog.mods[id].files, wanted = new Set(files.map((f) => modPath(id, f.path)));
        for (const path of await modFilesOnCard(tree, id)) if (!wanted.has(path)) steps.push({ path, data: null });
        for (const file of files) steps.push({ path: modPath(id, file.path), data: await load(file) });
        styles.set(id, files.some((f) => f.path === "style.txt"));
    }

    let after = ids.filter((id) => !remove.includes(id));       // an update keeps its place in the order
    const fresh = add.filter((id) => !after.includes(id));
    const last = after.indexOf(STAYS_LAST);
    after.splice(last < 0 ? after.length : last, 0, ...fresh);

    const host = await hostFile(tree, after, async (id) => styles.get(id) ?? !!await tree.read(`${CUSTOM}${STYLES}${id}.txt`));
    if (host) steps.push({ path: CUSTOM + HOST, data: host });
    for (const id of remove) for (const path of await modFilesOnCard(tree, id)) steps.push({ path, data: null });
    if (add.length) {
        const [loader, controllers] = [MODS + "loader.lua", ENTRY].map((p) => catalog.loader.find((f) => f.path === p));
        const [ours, theirs] = [await load(loader), await text(tree, CUSTOM + loader.path)];
        // A loader made for later mods knows today's too
        if (api(theirs) <= api(decoder.decode(ours))) steps.push({ path: CUSTOM + loader.path, data: ours });
        steps.push({ path: `${CUSTOM}${MODS}enabled.lua`, data: enabledFile(after) });
        // Last, because this is the file that starts everything
        steps.push({ path: CUSTOM + ENTRY, data: await load(controllers) });
    }
    return steps;
}

/** Leaves out what the card already has. A file may come twice: off first, on again at the end. */
async function onlyChanges(tree, steps) {
    const now = new Map(), changes = [];
    for (const step of steps) {
        const before = now.has(step.path) ? now.get(step.path) : await tree.read(step.path);
        now.set(step.path, step.data);
        if (!same(before, step.data)) changes.push(step);
    }
    // Only switched off and on again
    const list = `${CUSTOM}${MODS}enabled.lua`;
    if (changes.length && changes.every((s) => s.path === list) && same(await tree.read(list), now.get(list))) return [];
    return changes;
}

export async function planInstall(tree, catalog, load, { plugins, mods }) {
    const steps = plugins ? await planPlugins(tree, catalog, load) : [];
    if (mods.length) steps.push(...await planMods(tree, catalog, load, mods));
    return onlyChanges(tree, steps);
}

export async function planRemove(tree, { plugins, mods }) {
    const steps = mods.length ? await planMods(tree, null, null, [], mods) : [];
    if (plugins) for (const name of PLUGINS) {
        for (const path of await tree.list(`VST/${name}.vst3/`)) steps.push({ path, data: null });
    }
    return onlyChanges(tree, steps);
}

/** Folders that may be empty after a removal. */
export const foldersOf = ({ plugins, mods }) => [
    ...(plugins ? PLUGINS.map((name) => `VST/${name}.vst3`) : []),
    ...mods.flatMap((id) => [`${CUSTOM}${MODS}${id}`, `${CUSTOM}${PICTURES}${id}`]),
];

// ---------------------------------------------------------------------------------------------------------------------

/** Needs a tree with write(path, data) and remove(path) as well. Returns the path of the backup, or null. */
export async function commit(tree, steps, { stamp, progress = () => {} }) {
    const before = new Map();
    for (const { path } of steps) if (!before.has(path)) before.set(path, await tree.read(path));
    const saved = [...before].filter(([, data]) => data);
    let backup = null;
    if (saved.length) {
        backup = `${BACKUPS}${stamp}.zip`;
        await put(tree, backup, zip(saved.map(([path, data]) => [`Native Instruments/${path}`, data])));
    }
    const touched = [];
    try {
        for (const [index, { path, data }] of steps.entries()) {
            if (!touched.includes(path)) touched.push(path);
            await put(tree, path, data);
            progress(index + 1, steps.length);
        }
    } catch (error) {
        const failed = [];
        for (const path of touched.reverse()) {
            try { await put(tree, path, before.get(path)); } catch { failed.push(path); }
        }
        throw Object.assign(new Error(error.message, { cause: error }), { failed, backup });
    }
    return backup;
}

async function put(tree, path, data) {
    if (!data) { if (await tree.read(path)) await tree.remove(path); return; }
    await tree.write(path, data);
    if (!same(await tree.read(path), data)) throw new Error(`${path} was not written correctly`);
}

// ---------------------------------------------------------------------------------------------------------------------
// ZIP, without compression

const TABLE = Uint32Array.from({ length: 256 }, (_, n) => {
    for (let i = 0; i < 8; i++) n = n & 1 ? (n >>> 1) ^ 0xEDB88320 : n >>> 1;
    return n;
});
function crc32(data) {
    let crc = ~0;
    for (const byte of data) crc = TABLE[(crc ^ byte) & 255] ^ (crc >>> 8);
    return ~crc >>> 0;
}

export function zip(files) {
    const parts = [], central = [];
    let offset = 0;
    for (const [path, data] of files) {
        const name = bytes(path), entry = new DataView(new ArrayBuffer(46));
        entry.setUint32(0, 0x02014B50, true);
        entry.setUint16(4, 20, true);
        entry.setUint16(6, 20, true);
        entry.setUint16(8, 0x0800, true);           // names are UTF-8
        entry.setUint16(14, 0x21, true);            // 1 January 1980
        entry.setUint32(16, crc32(data), true);
        entry.setUint32(20, data.length, true);
        entry.setUint32(24, data.length, true);
        entry.setUint16(28, name.length, true);
        entry.setUint32(42, offset, true);
        const local = new Uint8Array(30);
        new DataView(local.buffer).setUint32(0, 0x04034B50, true);
        local.set(new Uint8Array(entry.buffer, 6, 26), 4);
        parts.push(local, name, data);
        central.push(new Uint8Array(entry.buffer), name);
        offset += 30 + name.length + data.length;
    }
    const size = central.reduce((sum, part) => sum + part.length, 0), end = new DataView(new ArrayBuffer(22));
    end.setUint32(0, 0x06054B50, true);
    end.setUint16(8, files.length, true);
    end.setUint16(10, files.length, true);
    end.setUint32(12, size, true);
    end.setUint32(16, offset, true);
    const out = new Uint8Array(offset + size + 22);
    let at = 0;
    for (const part of [...parts, ...central, new Uint8Array(end.buffer)]) { out.set(part, at); at += part.length; }
    return out;
}
