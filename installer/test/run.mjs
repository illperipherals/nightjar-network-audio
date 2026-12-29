// SPDX-License-Identifier: Apache-2.0
// The installer on made-up cards, without any of Maschine's files. It needs Node 20 or later and Python 3:
//   node installer/test/run.mjs <maschine-mod-loader>
// The mods must end up exactly as the mod loader's own modtool.py installs them. It leaves out Drop's server and web pages.
import assert from "node:assert/strict";
import { execFileSync } from "node:child_process";
import { createHash } from "node:crypto";
import fs from "node:fs";
import os from "node:os";
import path from "node:path";
import { fileURLToPath } from "node:url";
import { BACKUPS, MOD_IDS, commit, foldersOf, inspect, planInstall, planRemove } from "../core.js";

const loader = path.resolve(process.argv[2] ?? "");
const repo = path.resolve(path.dirname(fileURLToPath(import.meta.url)), "../..");
const temp = fs.mkdtempSync(path.join(os.tmpdir(), "nightjar-installer-"));
process.on("exit", () => fs.rmSync(temp, { recursive: true, force: true }));
const sha = async (data) => createHash("sha256").update(data).digest("hex");
const C = "Maschine Resources/Custom/3.7.3/", B = "Maschine Resources/Built-in/3.7.3/";
const HOST = "stylesheets/Maschine/HW/MaschineMH1071/ExpandYourSoundPage.txt";
const STYLES = "stylesheets/Maschine/HW/MaschineMH1071/MaschineMH1071Styles.txt";
const CONTROLLER = "Scripts/Maschine/MaschineMH1071/MaschineControllerMH1071.lua";
const PAGE = "Scripts/Maschine/MaschineMK3/Pages/ControlPageMK3.lua";

// The page as build.py makes it, with stand-ins for the released plug-ins, which are older than the scripts
const release = path.join(temp, "nightjar-send-receive-9.8.7.zip"), site = path.join(temp, "site");
execFileSync("python3", ["-c", `
import sys, zipfile
top = "nightjar-send-receive-9.8.7/"
with zipfile.ZipFile(sys.argv[1], "w") as z:
    for p in ("NightjarSend", "NightjarReceive"):
        z.writestr(f"{top}{p}.vst3/Contents/x86_64-linux/{p}.so", "ELF 9.8.7 " + p)
        z.writestr(f"{top}{p}.vst3/Contents/Resources/moduleinfo.json", '{ "Version": "9.8.7" }')
    z.writestr(top + "LICENSE.txt", "GPL")
    z.writestr(top + "licences/asio.txt", "ASIO")
`, release]);
execFileSync("python3", [path.join(repo, "installer/build.py"), "9.9.0", release, repo, loader, site]);
const catalog = JSON.parse(fs.readFileSync(path.join(site, "catalog.json"), "utf8"));
// Every script and stylesheet is asked for by its checksum
for (const [file, names] of [["index.html", ["style.css", "app.js"]], ["app.js", ["core.js", "folder.js"]]]) {
    for (const name of names) {
        const digest = createHash("sha256").update(fs.readFileSync(path.join(site, name))).digest("hex").slice(0, 12);
        assert.ok(fs.readFileSync(path.join(site, file), "utf8").includes(`${name}?${digest}"`), `${file} asks for ${name}`);
    }
}
const load = async (file) => new Uint8Array(fs.readFileSync(path.join(site, "data", file.sha256)));

function treeOf(root) {
    const at = (name) => path.join(root, name);
    return {
        read: async (name) => fs.existsSync(at(name)) ? new Uint8Array(fs.readFileSync(at(name))) : null,
        list: async (dir) => fs.existsSync(at(dir)) ? fs.readdirSync(at(dir), { recursive: true, withFileTypes: true })
            .filter((e) => e.isFile()).map((e) => path.relative(root, path.join(e.parentPath, e.name))).sort() : [],
        write: async (name, data) => { fs.mkdirSync(path.dirname(at(name)), { recursive: true }); fs.writeFileSync(at(name), data); },
        remove: async (name) => fs.rmSync(at(name)),
    };
}
let cards = 0;
function card(files = {}, exported = true) {
    const root = path.join(temp, `card${++cards}`), all = { "Maschine Resources/readme.txt": "x", ...files };
    if (exported) all[B + HOST] = "Factory { }\n";
    for (const [name, text] of Object.entries(all)) {
        fs.mkdirSync(path.dirname(path.join(root, name)), { recursive: true });
        fs.writeFileSync(path.join(root, name), text);
    }
    return Object.assign(treeOf(root), { root });
}
function contents(tree, skipBackups = true) {
    const all = {};
    for (const e of fs.readdirSync(tree.root, { recursive: true, withFileTypes: true })) {
        const name = path.relative(tree.root, path.join(e.parentPath, e.name));
        if (e.isFile() && !(skipBackups && name.startsWith(BACKUPS))) all[name] = fs.readFileSync(path.join(e.parentPath, e.name), "latin1");
    }
    return all;
}
const everything = { plugins: true, mods: MOD_IDS };
const install = async (tree, want = everything) => {
    const steps = await planInstall(tree, catalog, load, want);
    return { steps, backup: await commit(tree, steps, { stamp: `test-${Math.random()}` }) };
};
const remove = async (tree, want) => commit(tree, await planRemove(tree, want), { stamp: `test-${Math.random()}` });

// Mod folders as somebody would download them, for modtool.py
const downloads = path.join(temp, "downloads");
for (const id of MOD_IDS) for (const file of catalog.mods[id].files) {
    const to = path.join(downloads, id, file.path);
    fs.mkdirSync(path.dirname(to), { recursive: true });
    fs.copyFileSync(path.join(site, "data", file.sha256), to);
}
const modtool = (tree, command, ...mods) => execFileSync("python3", [path.join(loader, "modtool.py"), command,
    path.join(tree.root, C), ...mods.map((id) => command === "install" ? path.join(downloads, id) : id)]);

const tests = {
    async "an empty card, twice, and a removal"() {
        const tree = card(), before = contents(tree);
        assert.equal((await inspect(tree, catalog, sha)).plugins.state, "new");
        const { backup } = await install(tree);
        assert.equal(backup, null);
        const now = await inspect(tree, catalog, sha);
        assert.deepEqual(now.plugins, { state: "current", installed: "9.8.7" });
        for (const id of MOD_IDS) assert.equal(now.mods[id].state, "current");
        assert.equal(now.mods["nightjar-panel"].installed, "9.9.0");
        assert.equal((await install(tree)).steps.length, 0);

        const other = card();
        modtool(other, "install", ...MOD_IDS);
        const leftOut = catalog.mods["nightjar-drop"].files.filter((f) => f.path === "server.py" || f.path.startsWith("web/"));
        assert.ok(leftOut.length > 5);
        for (const file of leftOut) await other.write(`${C}Scripts/Mods/nightjar-drop/${file.path}`, await load(file));
        const ours = Object.fromEntries(Object.entries(contents(tree)).filter(([name]) => !name.startsWith("VST/")));
        assert.deepEqual(ours, contents(other));

        await remove(tree, { plugins: false, mods: ["nightjar-panel"] });
        modtool(other, "remove", "nightjar-panel");
        assert.deepEqual(Object.fromEntries(Object.entries(contents(tree)).filter(([name]) => !name.startsWith("VST/"))), contents(other));

        await remove(tree, { plugins: true, mods: ["nightjar-mixer", "nightjar-drop"] });
        const left = contents(tree);
        assert.ok(!Object.keys(left).some((name) => /nightjar/i.test(name)));
        assert.equal(left[C + HOST], "Factory { }\n");
        for (const name of Object.keys(before)) assert.equal(left[name], before[name]);
        assert.equal(foldersOf(everything).length, 8);
    },

    async "next to other mods"() {
        const theirs = { [C + "Scripts/Mods/enabled.lua"]: 'return {\n    "a-first",\n    "kosheqi-panels",\n}\n',
            [C + "Scripts/Mods/a-first/mod.lua"]: "first", [C + "Scripts/Mods/kosheqi-panels/mod.lua"]: "last",
            [C + "stylesheets/Maschine/HW/MaschineMH1071/Mods/a-first.txt"]: "A { }", [C + HOST]: "Changed { }\n",
            [C + PAGE]: "someone's PanelPage", "VST/Other.vst3/x.so": "other" };
        const tree = card(theirs);
        const { backup } = await install(tree);
        const after = contents(tree);
        assert.deepEqual(after[C + "Scripts/Mods/enabled.lua"].match(/"[^"]+"/g),
            ['"a-first"', '"nightjar-panel"', '"nightjar-mixer"', '"nightjar-drop"', '"kosheqi-panels"']);
        assert.match(after[C + HOST], /a-first\.txt[^]*nightjar-panel\.txt[^]*nightjar-mixer\.txt[^]*END\n\nChanged \{ \}\n$/);
        for (const name of [C + PAGE, "VST/Other.vst3/x.so", C + "Scripts/Mods/a-first/mod.lua"]) assert.equal(after[name], theirs[name]);
        // The backup is a good ZIP and holds what was replaced
        const listed = execFileSync("python3", ["-c", `
import sys, zipfile
z = zipfile.ZipFile(sys.argv[1]); assert z.testzip() is None
print("\\n".join(z.namelist())); print(z.read("Native Instruments/" + sys.argv[2]).decode(), end="")`,
            path.join(tree.root, backup), C + HOST], { encoding: "utf8" });
        assert.ok(listed.includes("Native Instruments/" + C + "Scripts/Mods/enabled.lua\n") && listed.endsWith("Changed { }\n"));
        await remove(tree, everything);
        assert.deepEqual(contents(tree)[C + "Scripts/Mods/enabled.lua"], theirs[C + "Scripts/Mods/enabled.lua"]);
    },

    async "plug-ins older than the release"() {
        assert.deepEqual([catalog.version, catalog.pluginsVersion, catalog.mods["nightjar-panel"].version], ["9.9.0", "9.8.7", "9.9.0"]);
        const info = "VST/NightjarSend.vst3/Contents/Resources/moduleinfo.json", tree = card();
        await install(tree);
        assert.deepEqual((await inspect(tree, catalog, sha)).plugins, { state: "current", installed: "9.8.7" });
        // The same version with another file is not an old one
        await tree.write("VST/NightjarSend.vst3/Contents/x86_64-linux/NightjarSend.so", new Uint8Array(1));
        assert.equal((await inspect(tree, catalog, sha)).plugins.state, "other");
        await tree.write(info, new TextEncoder().encode('{ "Version": "9.9.0" }'));
        assert.equal((await inspect(tree, catalog, sha)).plugins.state, "newer");
        assert.throws(() => execFileSync("python3", [path.join(repo, "installer/build.py"), "9.8.6", release, repo, loader,
            path.join(temp, "never")], { stdio: "pipe" }), /is newer than 9\.8\.6/);
    },

    async "Nightjar Drop, from this checkout"() {
        const drop = catalog.mods["nightjar-drop"], names = drop.files.map((f) => f.path);
        assert.equal(drop.version, /version = "([\d.]+)"/.exec(fs.readFileSync(path.join(repo, "drop/mod.lua"), "utf8"))[1]);
        for (const name of ["server.py", "web/index.html", "FindPath.lua", "style.txt"]) assert.ok(names.includes(name), name);
        assert.ok(!names.some((name) => name.startsWith("test/")));
        // Alone, on a card with nothing else of Nightjar
        const tree = card(), before = contents(tree);
        await install(tree, { plugins: false, mods: ["nightjar-drop"] });
        const now = await inspect(tree, catalog, sha);
        assert.deepEqual([now.mods["nightjar-drop"].state, now.mods["nightjar-mixer"].state, now.plugins.state], ["current", "new", "new"]);
        // The sounds that people sent stay
        await tree.write("Nightjar Drop/2026-12-29/a.wav", new Uint8Array(4));
        await remove(tree, { plugins: false, mods: ["nightjar-drop"] });
        const left = contents(tree);
        assert.ok("Nightjar Drop/2026-12-29/a.wav" in left && !Object.keys(left).some((name) => name.includes("nightjar-drop")));
        for (const name of Object.keys(before)) assert.equal(left[name], before[name]);
    },

    async "an update"() {
        const tree = card({ "VST/NightjarSend.vst3/Contents/Resources/moduleinfo.json": '{ "Version": "0.6.0" }',
            "VST/NightjarSend.vst3/old.txt": "", [C + "Scripts/Mods/nightjar-mixer/mod.lua"]: 'version = "0.6"',
            [C + "Scripts/Mods/nightjar-mixer/Old.lua"]: "", [C + "Scripts/Mods/enabled.lua"]: 'return {\n    "nightjar-mixer",\n    "b-last",\n}\n' });
        const now = await inspect(tree, catalog, sha);
        assert.deepEqual(now.plugins, { state: "older", installed: "0.6.0" });
        assert.equal(now.mods["nightjar-mixer"].state, "older");
        const { steps } = await install(tree, { plugins: true, mods: ["nightjar-mixer"] });
        const lists = steps.filter((s) => s.path.endsWith("enabled.lua")).map((s) => new TextDecoder().decode(s.data));
        assert.ok(lists.length === 2 && !lists[0].includes("nightjar") && lists[1].indexOf("nightjar-mixer") < lists[1].indexOf("b-last"));
        assert.ok(steps.at(-1).path.endsWith("Controllers.lua"));
        const after = contents(tree);
        assert.ok(!(C + "Scripts/Mods/nightjar-mixer/Old.lua" in after) && !("VST/NightjarSend.vst3/old.txt" in after));
    },

    async "the panel from before the mod loader"() {
        // make_overlay.py itself puts it there, on stand-ins that somebody else has changed too
        const script = fs.readFileSync(path.join(repo, "panel/make_overlay.py"), "utf8");
        const line = (name) => new RegExp(`^${name} = '(.*)\\\\n'$`, "m").exec(script)[1] + "\n";
        const clean = { [C + CONTROLLER]: "function a()\n" + line("REGISTER") + "\n    -- theirs\nend\n",
            [C + PAGE]: "-- theirs\n", [C + STYLES]: line("IMPORT") + "Theirs { }\n" };
        const tree = card(clean);
        execFileSync("python3", [path.join(repo, "panel/make_overlay.py"), path.join(tree.root, B), path.join(tree.root, C)]);
        assert.ok(contents(tree)[C + PAGE].includes("NIGHTJAR"));
        assert.ok((await inspect(tree, catalog, sha)).oldPanel);
        await install(tree);
        const after = contents(tree);
        for (const name of Object.keys(clean)) assert.equal(after[name], clean[name]);

        const odd = card({ ...clean, [C + PAGE]: "NightjarSomething()\n" }), before = contents(odd);
        await assert.rejects(install(odd), /doesn't know/);
        assert.deepEqual(contents(odd), before);
    },

    async "refusals change nothing"() {
        for (const [tree, reason] of [[card({ [C + "Scripts/Maschine/Controllers.lua"]: "theirs" }), /Another mod/], [card({}, false), /EXPORT/]]) {
            const before = contents(tree);
            await assert.rejects(install(tree), reason);
            assert.deepEqual(contents(tree, false), before);
            await install(tree, { plugins: true, mods: [] });       // the plug-ins don't need any of it
        }
    },

    async "a newer loader stays"() {
        const tree = card({ [C + "Scripts/Mods/loader.lua"]: "local API = 7\n" });
        await install(tree);
        assert.equal(contents(tree)[C + "Scripts/Mods/loader.lua"], "local API = 7\n");
    },

    async "a failure puts everything back"() {
        const files = { "VST/NightjarSend.vst3/Contents/x86_64-linux/NightjarSend.so": "old", [C + "Scripts/Mods/enabled.lua"]: 'return {\n    "nightjar-mixer",\n}\n',
            [C + "Scripts/Mods/nightjar-mixer/mod.lua"]: "old" };
        const total = (await planInstall(card(files), catalog, load, everything)).length;
        for (let stop = 1; stop <= total; stop++) for (const lie of [false, true]) {
            const tree = card(files), before = contents(tree), write = tree.write;
            let count = 0;
            tree.write = async (name, data) => {
                if (!name.startsWith(BACKUPS) && ++count === stop) {
                    if (!lie) throw new Error("card full");
                    data = data.slice(1);                            // written wrongly, without an error
                }
                await write(name, data);
            };
            await assert.rejects(install(tree), (error) => error.failed.length === 0);
            assert.deepEqual(contents(tree), before);
        }
    },
};

for (const [name, test] of Object.entries(tests)) { await test(); console.log("ok  " + name); }
