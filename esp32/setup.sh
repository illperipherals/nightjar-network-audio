#!/bin/bash
# Fetches what the ESP32-S3 receiver is built from, at fixed revisions, into esp32/work (ignored by Git).
# ESP-IDF itself (v5.5.1) is installed separately: see README.md.
set -euo pipefail
here=$(cd "$(dirname "$0")" && pwd)
mkdir -p "$here/work"; cd "$here/work"
if [ ! -d link ]; then
    git -c advice.detachedHead=false clone -q --depth 1 --branch Link-5.0b4 --recurse-submodules --shallow-submodules \
        https://github.com/Ableton/link link
    git -C link apply "$here/../patches/link-5.0b4.patch"
    git -C link apply "$here/link-esp32.patch"
fi
if [ ! -d esp-protocols ]; then   # Espressif's port of asio. asio itself comes with Link
    git init -q esp-protocols
    git -C esp-protocols fetch -q --depth 1 https://github.com/espressif/esp-protocols f1806890de68fe1c4d30434d00be1e8514c6ca3d
    git -C esp-protocols -c advice.detachedHead=false checkout -q FETCH_HEAD
fi
echo "Sources are in $here/work"
