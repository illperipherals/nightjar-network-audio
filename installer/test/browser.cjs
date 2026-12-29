// SPDX-License-Identifier: Apache-2.0
// The page itself in Chromium, on a made-up card in the browser's own private storage. Needs Playwright:
//   node installer/test/browser.cjs <built installer> [<folder for screenshots>]
const assert = require("node:assert/strict");
const fs = require("node:fs"), http = require("node:http"), path = require("node:path");
const { chromium } = require("playwright");
const site = path.resolve(process.argv[2]), shots = process.argv[3];
const TYPES = { ".html": "text/html", ".js": "text/javascript", ".css": "text/css", ".png": "image/png", ".json": "application/json" };

// Runs in the page, before its own script. The picker gives a folder that the test filled.
function fakeCard({ name, files, direct }) {
    if (!direct) { delete window.showDirectoryPicker; return; }
    window.showDirectoryPicker = async () => {
        const root = await navigator.storage.getDirectory(), top = await root.getDirectoryHandle(name, { create: true });
        if (!window.filled) for (const [file, text] of Object.entries(files)) {
            let dir = top;
            const parts = file.split("/"), last = parts.pop();
            for (const part of parts) dir = await dir.getDirectoryHandle(part, { create: true });
            const out = await (await dir.getFileHandle(last, { create: true })).createWritable();
            await out.write(text);
            await out.close();
        }
        window.filled = true;
        return top;
    };
    window.cardFiles = async () => {
        const found = [];
        const walk = async (dir, at) => { for await (const [n, h] of dir.entries()) h.kind === "directory" ? await walk(h, `${at}${n}/`) : found.push(at + n); };
        await walk(await (await navigator.storage.getDirectory()).getDirectoryHandle(name), "");
        return found.sort();
    };
}
const HOST = "Maschine Resources/Built-in/3.7.3/stylesheets/Maschine/HW/MaschineMH1071/ExpandYourSoundPage.txt";

(async () => {
    const server = http.createServer((request, answer) => {
        const file = path.join(site, request.url.split("?")[0].replace(/\/$/, "/index.html"));
        if (!fs.existsSync(file)) { answer.writeHead(404).end(); return; }
        answer.writeHead(200, { "content-type": TYPES[path.extname(file)] ?? "application/octet-stream" }).end(fs.readFileSync(file));
    }).listen(0, "127.0.0.1");
    await new Promise((done) => server.on("listening", done));
    const url = `http://127.0.0.1:${server.address().port}/`, browser = await chromium.launch();
    const open = async (setup, viewport = { width: 1100, height: 900 }) => {
        const page = await (await browser.newContext({ viewport, deviceScaleFactor: shots ? 2 : 1, acceptDownloads: true })).newPage();
        page.problems = [];
        page.on("pageerror", (e) => page.problems.push(e.message));
        page.on("console", (m) => m.type() === "error" && page.problems.push(m.text()));
        await page.addInitScript(fakeCard, { name: "Native Instruments", files: {}, direct: true, ...setup });
        await page.goto(url);
        await page.locator("#version", { hasText: /\d/ }).waitFor();
        return page;
    };
    const shot = (page, name, options) => shots && page.screenshot({ path: path.join(shots, `${name}.png`), fullPage: true, ...options });

    let page = await open({ files: { [HOST]: "Factory { }\n", "VST/Other.vst3/x.so": "x" } });
    await shot(page, "start");
    await page.click("#pick");
    await page.locator("#card", { hasText: "Connected" }).waitFor();
    assert.equal(await page.locator(".part input:checked").count(), 3);
    assert.ok(!await page.locator("#part-nightjar-drop").isChecked());      // a pre-release is a choice
    await shot(page, "choose");
    await page.click("#go");
    await page.locator("#result", { hasText: "Installed." }).waitFor();
    assert.equal(await page.locator(".state.good").count(), 3);
    await shot(page, "installed");
    let files = await page.evaluate(() => cardFiles());
    assert.ok(!files.some((f) => f.includes("nightjar-drop")));
    assert.equal(await page.locator(".part input:checked").count(), 0);
    await page.check("#part-nightjar-drop");
    await page.click("#go");
    await page.locator("#next", { hasText: "SHIFT + SAMPLE" }).waitFor();
    assert.equal(await page.locator(".state.good").count(), 4);
    await shot(page, "installed-drop");
    files = await page.evaluate(() => cardFiles());
    assert.ok(files.includes("Maschine Resources/Custom/3.7.3/Scripts/Mods/nightjar-drop/server.py"));
    assert.ok(files.includes("VST/NightjarSend.vst3/Contents/x86_64-linux/NightjarSend.so") && files.includes("Maschine Resources/Custom/3.7.3/Scripts/Mods/nightjar-mixer/mod.lua"));
    for (const name of ["Front panels", "Network mixer", "Nightjar Drop", "Nightjar Send and Receive"]) {
        const row = page.locator(".part", { hasText: name }).filter({ has: page.locator("label", { hasText: name }) });
        await row.locator("button").click();
        await row.locator("button").click();
        await page.locator("#result", { hasText: `Removed: ${name}` }).waitFor();
    }
    files = (await page.evaluate(() => cardFiles())).filter((f) => !f.startsWith("Nightjar Backups/"));
    assert.ok(files.includes("VST/Other.vst3/x.so") && !files.some((f) => /nightjar/i.test(f)), files.join("\n"));
    assert.deepEqual(page.problems, []);
    console.log("ok  install and remove");

    page = await open({ files: { "VST/Other.vst3/x.so": "x" } });
    await page.click("#pick");
    await page.locator("#notes", { hasText: "EXPORT" }).waitFor();
    assert.equal(await page.locator(".part input:checked").count(), 1);
    assert.equal(await page.locator(".part input:disabled").count(), 3);
    console.log("ok  a card without an export");

    page = await open({ name: "Music" });
    await page.click("#pick");
    await page.locator("#card.bad", { hasText: "Pick the folder" }).waitFor();
    console.log("ok  the wrong folder");

    page = await open({ name: "User Library" });
    await page.click("#live");
    await page.locator("#liveResult.good").waitFor();
    assert.deepEqual(await page.evaluate(() => cardFiles()), ["Remote Scripts/Nightjar/__init__.py"]);
    console.log("ok  the script for Live");

    page = await open({ direct: false }, { width: 390, height: 844 });
    const card = fs.mkdtempSync(path.join(require("node:os").tmpdir(), "card-")), top = path.join(card, "Native Instruments");
    fs.mkdirSync(path.dirname(path.join(top, HOST)), { recursive: true });
    fs.writeFileSync(path.join(top, HOST), "Factory { }\n");
    await page.setInputFiles("#files", top);
    await page.locator("#card", { hasText: "Folder read" }).waitFor();
    const [saved] = await Promise.all([page.waitForEvent("download"), page.click("#go")]);
    const listed = require("node:child_process").execFileSync("python3", ["-c",
        "import sys, zipfile; z = zipfile.ZipFile(sys.argv[1]); assert z.testzip() is None; print('\\n'.join(z.namelist()))", await saved.path()], { encoding: "utf8" });
    assert.ok(listed.includes("Native Instruments/Maschine Resources/Custom/3.7.3/Scripts/Maschine/Controllers.lua"));
    fs.rmSync(card, { recursive: true });
    await page.locator("#after").waitFor();
    assert.ok(await page.evaluate(() => document.documentElement.scrollWidth <= innerWidth));
    await shot(page, "phone");
    assert.deepEqual(page.problems, []);
    console.log("ok  a ZIP, in a browser that can't write");

    await browser.close();
    server.close();
})().catch((error) => { console.error(error); process.exit(1); });
