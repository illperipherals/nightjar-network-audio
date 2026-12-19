#!/bin/bash
# Fetches NI's plug-in examples and Ableton Link at the revisions this project was built with, and patches them.
. "$(dirname "$0")/common.sh"
mkdir -p "$WORK"; cd "$WORK"
if [ ! -d ni ]; then
    git clone -q https://github.com/NativeInstruments/maschine-plus-sdk-examples ni
    git -C ni checkout -q $NI_REV
    git -C ni apply "$REPO/patches/ni-examples.patch"
fi
if [ ! -d link ]; then
    git -c advice.detachedHead=false clone -q --branch $LINK_TAG --recurse-submodules https://github.com/Ableton/link link
    git -C link apply "$REPO/patches/link-5.0b4.patch"
fi
echo "Sources are in $WORK"
