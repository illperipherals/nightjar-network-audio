#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Builds the web installer as a folder that any web server can serve:

    python3 installer/build.py <version> <nightjar-send-receive-X.Y.Z.zip> <source> <maschine-mod-loader> <new folder>

<version> is the one of the release. The plug-ins come from its download, and can be older: a release that changes only scripts
has the plug-ins of the one before it. The front panels, the mixer and the script for Live are taken from <source>, a
checkout of this repository at the tag of the same release, so that they always fit the plug-ins. Needs Python 3 only.

Nightjar Drop is a pre-release with a version of its own. It comes from the checkout that this script is in, not from <source>.

Nothing of Native Instruments goes into the result: the panel's stylesheet is made with stand-ins for Maschine's files.
"""
import hashlib
import json
import re
import shutil
import subprocess
import sys
import tempfile
import zipfile
from pathlib import Path

if len(sys.argv) != 6 or not re.fullmatch(r"\d+\.\d+\.\d+", sys.argv[1]):
    sys.exit(__doc__)
version = sys.argv[1]
download, source, loader, out = map(Path, sys.argv[2:])
here = Path(__file__).resolve().parent
found = re.fullmatch(r"nightjar-send-receive-(\d+\.\d+\.\d+)\.zip", download.name)
if not found:
    sys.exit(f"{download.name}: expected nightjar-send-receive-X.Y.Z.zip")
if [int(n) for n in found[1].split(".")] > [int(n) for n in version.split(".")]:
    sys.exit(f"{download.name} is newer than {version}")
if out.exists():
    sys.exit(f"{out} exists already")
plugins_version, top = found[1], f"nightjar-send-receive-{found[1]}/"


def git(folder, *args):
    done = subprocess.run(["git", "-C", folder, *args], capture_output=True, text=True)
    return done.stdout.strip() if done.returncode == 0 else ""


out.mkdir(parents=True)
# The page names its scripts and styles with a checksum, so that no cache on the way mixes an old one with a new page
asked = {}
for name in ("core.js", "folder.js", "style.css", "app.js", "index.html"):      # each after the ones it names
    text = (here / name).read_text(encoding="utf-8")
    for other, digest in asked.items():
        text = re.sub(rf'"((?:\./)?{re.escape(other)})"', rf'"\1?{digest}"', text)
    (out / name).write_text(text, encoding="utf-8")
    asked[name] = hashlib.sha256(text.encode()).hexdigest()[:12]
for name, path in {"mixer.png": "docs/images/mixer.png",
                   "panel.png": "docs/images/send-panel.png", "plugin.png": "docs/images/send-plugin-page.png"}.items():
    (out / "images").mkdir(exist_ok=True)
    shutil.copy(source / path, out / "images" / name)
shutil.copy(here.parent / "docs/images/drop-page.png", out / "images/drop.png")
shutil.copy(here.parent / "drop/web/bird.png", out / "images/bird.png")
shutil.copy(here.parent / "panel/nightjar-logo-flat.png", out / "images/nightjar-logo.png")
(out / "data").mkdir()
(out / "licences").mkdir()


def add(path, data):
    """Files are served under their checksum: a page never gets an old one from a cache."""
    digest = hashlib.sha256(data).hexdigest()
    (out / "data" / digest).write_bytes(data)
    return {"path": path, "sha256": digest, "size": len(data)}


def add_mod(folder, also=r"(?!)"):
    """The files that modtool.py copies, and those whose names match also."""
    lua = (folder / "mod.lua").read_text(encoding="utf-8")
    if re.search(r'\bid\s*=\s*"([^"]*)"', lua)[1] != folder.name:
        sys.exit(f"{folder}: mod.lua has another id")
    names = sorted(p.relative_to(folder).as_posix() for p in folder.rglob("*") if p.is_file())
    names = [n for n in names if n.endswith(".lua") and n != "preview.lua" or n == "style.txt" or re.fullmatch(r"pictures/.*\.png", n)
             or re.fullmatch(also, n)]
    have = set(names)
    for name in names:
        if name.endswith(".lua"):
            for wanted in re.findall(rf'require "Scripts/Mods/{folder.name}/(\w+)"', (folder / name).read_text(encoding="utf-8")):
                if wanted + ".lua" not in have:
                    sys.exit(f"{folder / name} needs {wanted}.lua")
    style = (folder / "style.txt").read_text(encoding="utf-8")
    for wanted in re.findall(rf'url\("Maschine/HW/MH1071/Mods/{folder.name}/([^"]+)"\)', style):
        if "pictures/" + wanted not in have:
            sys.exit(f"{folder}/style.txt needs {wanted}")
    return {"version": re.search(r'\bversion\s*=\s*"([^"]*)"', lua)[1],
            "files": [add(name, (folder / name).read_bytes()) for name in names]}


# The plug-ins and their licences
plugins = []
with zipfile.ZipFile(download) as archive:
    for name in sorted(archive.namelist()):
        relative = name.removeprefix(top)
        if re.fullmatch(r"Nightjar(Send|Receive)\.vst3/Contents/.*[^/]", relative):
            plugins.append(add("VST/" + relative, archive.read(name)))
        elif re.fullmatch(r"licences/[\w-]+\.(txt|md)", relative):
            (out / "licences" / f"{Path(relative).stem}.txt").write_bytes(archive.read(name))
        elif relative == "LICENSE.txt":
            (out / "licences/plug-ins-gpl-2.txt").write_bytes(archive.read(name))
    for name in ("NightjarSend", "NightjarReceive"):
        for file in (f"{name}.vst3/Contents/x86_64-linux/{name}.so", f"{name}.vst3/Contents/Resources/moduleinfo.json"):
            if plugins_version.encode() not in archive.read(top + file):
                sys.exit(f"{file} is not version {plugins_version}")
shutil.copy(source / "panel/LICENSE", out / "licences/panels-mixer-loader-apache-2.txt")

with tempfile.TemporaryDirectory() as scratch:
    scratch = Path(scratch)
    # make_overlay.py wants to change three of Maschine's files. Only Nightjar's own files are kept, so these lines, which
    # it looks for, are enough.
    script = (source / "panel/make_overlay.py").read_text(encoding="utf-8")
    register = re.search(r"^REGISTER = '(.*)\\n'$", script, re.M)[1]
    style = re.search(r"^IMPORT = '(.*)\\n'$", script, re.M)[1]
    for name, text in {"Scripts/Maschine/MaschineMH1071/MaschineControllerMH1071.lua": register,
                       "Scripts/Maschine/MaschineMK3/Pages/ControlPageMK3.lua": "",
                       "stylesheets/Maschine/HW/MaschineMH1071/MaschineMH1071Styles.txt": style}.items():
        path = scratch / "Built-in" / name
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(text + "\n", encoding="utf-8")
    panel = scratch / "nightjar-panel"
    subprocess.run([sys.executable, loader / "mods/nightjar-panel/build.py", source.resolve(), scratch / "Built-in", panel],
                   check=True, stdout=subprocess.DEVNULL)
    lua = (panel / "mod.lua").read_text(encoding="utf-8")
    lua, count = re.subn(r'\bversion = "[^"]*"', f'version = "{version}"', lua)
    if count != 1:
        sys.exit("nightjar-panel/mod.lua: expected one version")
    (panel / "mod.lua").write_text(lua, encoding="utf-8")
    shutil.copytree(source / "panel/mixer", scratch / "nightjar-mixer", ignore=shutil.ignore_patterns("*.py", "preview.*"))
    mods = {folder.name: add_mod(folder) for folder in (panel, scratch / "nightjar-mixer")}
    drop = scratch / "nightjar-drop"
    shutil.copytree(here.parent / "drop", drop, ignore=shutil.ignore_patterns("test", "__pycache__"))
    mods[drop.name] = add_mod(drop, r"server\.py|web/[\w-]+\.(html|js|css|png)") | {"commit": git(here, "rev-parse", "HEAD")}

catalog = {
    "version": version,
    "pluginsVersion": plugins_version,
    "commit": git(source, "rev-parse", "HEAD"),
    "loaderCommit": git(loader, "rev-parse", "HEAD"),
    "plugins": plugins,
    "mods": mods,
    "loader": [add(name, (loader / "loader" / name).read_bytes())
               for name in ("Scripts/Mods/loader.lua", "Scripts/Maschine/Controllers.lua")],
    "live": [add("Remote Scripts/Nightjar/__init__.py", (source / "live/Nightjar/__init__.py").read_bytes())],
}
(out / "catalog.json").write_text(json.dumps(catalog, indent=1) + "\n", encoding="utf-8")
(out / ".nojekyll").touch()
print(f"built {out}: Nightjar {version} with plug-ins {plugins_version}, {sum(1 for _ in (out / 'data').iterdir())} files")
