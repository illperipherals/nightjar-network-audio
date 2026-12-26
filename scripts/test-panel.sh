#!/bin/bash
# Runs the panel's script against stand-ins for Maschine. With an export of Maschine's own resources
# (Settings > SYSTEM > ADVANCED > Custom Resources > EXPORT) it also checks the overlay made from it:
#   scripts/test-panel.sh [<Built-in/version>]
. "$(dirname "$0")/common.sh"
cd "$REPO/panel"
lua test/dry.lua NightjarPanelPage.lua
lua test/mixer.lua mixer/NightjarMixerPage.lua
lua test/sendgroup.lua mixer/SendGroup.lua
if [ $# -gt 0 ]; then
    out=$(mktemp -d)
    python3 make_overlay.py "$1" "$out"
    lua test/load.lua "$1" "$out"
    lua test/poll.lua "$1" "$out"
    lua test/coexist.lua "$1" "$out"
    rm -r "$out"
fi
