# Building

The build runs in a Docker container with NI's Maschine+ SDK, on macOS, Linux or Windows with a Unix shell. It was done on a Mac with Apple silicon and Colima.

## You need

- Docker, Git and several GB of space
- NI's Maschine+ SDK installer 2.4.0 for your computer's processor. NI's examples explain where to get it
- For the Mac tests: Xcode's command line tools. For the panel: Python 3 with Pillow, `rsvg-convert`, the font Avenir Next, and Lua

## Build the plug-ins

1. Fetch the sources. They go to `work/`, or to the folder in `MPLUS_WORK`. Docker's virtual machine must be able to see that folder:

   ```bash
   scripts/setup.sh
   ```

   It leaves sources that are there already as they are. After a change to `patches/`, use a new `MPLUS_WORK` folder, or the build goes on with the old patch.

2. Copy the SDK installer to `work/ni/docker/`, then make the Docker image once:

   ```bash
   docker build -t maschine-plus-sdk work/ni/docker
   ```

3. Build. This also runs the VST3 validator, which should pass 47 of 47 tests for each plug-in:

   ```bash
   scripts/build.sh
   ```

The plug-ins are then in `dist/`. Install them as the [user guide](USER-GUIDE.md) says. Never replace a plug-in while a project uses it: Maschine runs it from the card and can crash.

| Component | Revision |
|---|---|
| NI's examples | `37877fba11a9b642ad07c415364d42f88e3e7d39` |
| Ableton Link | `Link-5.0b4`, a beta |
| VST3 SDK | `v3.8.1_build_84` |

## Test on a Mac

```bash
scripts/test-mac.sh
```

Runs the playout simulation, the counts, the status logic, the recovery, a check that the audio code never allocates or locks, both plug-ins over real Link peers, both as a plug-in host sees them, and Link's own unit tests with our patch. The peers stay inside the Mac on a port of their own.

`SANITIZE=thread scripts/test-mac.sh safety` runs the safety test under the thread checker, `SANITIZE=address` under the memory checker.

`tests/mac/stress_close.cpp` closes many peers at Link's rescan. It isn't part of the script.

## Make the panels

The panel is a Custom Resources overlay for **one** version of Maschine.

1. On the Maschine+, go to Settings > SYSTEM > ADVANCED > Custom Resources, switch it on and press EXPORT.
2. Copy `Native Instruments/Maschine Resources/Built-in/3.7.3` from the SD card to your computer.
3. Only if you changed the design, draw the pictures again: `python3 panel/design.py`
4. Make and check the overlay:

   ```bash
   scripts/test-panel.sh Built-in/3.7.3
   ```

   ```bash
   python3 panel/make_overlay.py Built-in/3.7.3 Custom/3.7.3
   ```

5. Copy `Custom/3.7.3` to `Native Instruments/Maschine Resources/Custom/` on the card. If you already have a Custom folder, pass a copy of it to `make_overlay.py`, so that your changes stay. **Copy the files into the folders on the card, don't replace the folders:** the Finder deletes what else is in them.
6. **Save your project**, then press RELOAD. A script error during loading can crash Maschine.

Other panels in the same Custom folder keep working. If an installer for other instruments runs later and the PANEL button of Nightjar is gone, copy the Custom folder from the card, run `make_overlay.py` on it again, and copy it back.

## Nightjar Drop

There is nothing to build: `drop/` holds a Lua page for the Maschine+, a server in Python and the web pages it serves. The tests need Linux, Python 3, Node.js and Lua 5.4. On a Mac the server doesn't start, because it sets a priority that only Linux has:

```bash
drop/test/run.sh
```

The version number is in three files, and they must agree: `mod.lua`, `NightjarDropPage.lua` and `server.py`. [Its guide](DROP.md#install) says how to put it on the card.

`drop/test/preview.py` and `panel/mixer/preview.py` draw the guides' pictures of the pages from the real Lua code and stylesheets. Run them after a change to a page. They need Lua 5.4, Pillow and the font Inter.

## The web installer

`installer/` is a page that puts the plug-ins, the front panels, the network mixer and [Nightjar Drop](DROP.md) on the SD card from Chrome or Edge, and the script for Live in the User Library. Other browsers get a ZIP to copy over. Here the panels run as a mod of the [mod loader](https://github.com/illperipherals/maschine-mod-loader), so they change none of the three files above. An older panel made with `make_overlay.py` is taken out first.

It is built for one release, from the plug-ins in its download and a checkout of its tag. Nightjar Drop is a pre-release, so it comes from the checkout that has `build.py` instead. A release that changes only scripts has the plug-ins of an earlier one, as 0.8.1 had:

```bash
git worktree add ../nightjar-0.10.0 v0.10.0
git clone https://github.com/illperipherals/maschine-mod-loader ../maschine-mod-loader
git -C ../maschine-mod-loader checkout "$(cat installer/loader-commit.txt)"
python3 installer/build.py 0.10.0 nightjar-send-receive-0.10.0.zip ../nightjar-0.10.0 ../maschine-mod-loader site
```

**Try it on your computer:** `python3 -m http.server --directory site 8000`, then open `http://localhost:8000` in Chrome.

**Test it:** `node installer/test/run.mjs ../maschine-mod-loader` compares what it writes with the loader's `modtool.py`, on made-up cards. `node installer/test/browser.cjs site` runs the page in Chromium and needs Playwright.

**Publish it:** after each release, run the workflow "Publish the installer" with its tag. Until then the page goes on installing the release before it. To publish a newer Nightjar Drop, run it on `main` again with the same tag. Nothing is published without that. (In a fork, first choose GitHub Actions as the source under Settings > Pages.) For a later version of the loader, change `installer/loader-commit.txt`.
