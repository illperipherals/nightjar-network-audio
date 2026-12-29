#!/bin/bash
# SPDX-License-Identifier: Apache-2.0
# Nightjar Drop's tests: the server, the page of the guests, and Maschine's page against the real server
set -e
drop=$(cd "$(dirname "$0")/.." && pwd)
python3 -B "$drop/test/server_test.py"
node "$drop/test/sound.mjs"
scratch=$(mktemp -d)
trap 'kill $(cat "$scratch/state/pid" 2>/dev/null) 2>/dev/null || true; rm -rf "$scratch"' EXIT
cp -r "$drop" "$scratch/nightjar-drop"
python3 -B "$drop/test/tone.py" "$scratch/tone.wav"
lua=$(command -v lua5.4 || command -v lua)
"$lua" "$drop/test/page.lua" "$drop" "$scratch"
