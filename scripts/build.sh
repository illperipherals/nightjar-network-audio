#!/bin/bash
# Builds both plug-ins for the Maschine+ and runs the VST3 validator. The result goes to dist/.
# Needs scripts/setup.sh first, and the Docker image of NI's examples (docs/BUILDING.md).
. "$(dirname "$0")/common.sh"
for p in linksend linkreceive linkshared; do
    rm -rf "$WORK/ni/plugins/$p"; cp -R "$REPO/plugins/$p" "$WORK/ni/plugins/$p"
done
docker run --rm -v "$WORK/ni":/src -v "$WORK/link":/opt/link:ro "$IMAGE" 2>&1 | tee "$WORK/build.log"
mkdir -p "$REPO/dist"
for p in NightjarSend NightjarReceive; do
    rm -rf "$REPO/dist/$p.vst3"; cp -R "$WORK/ni/build/docker/VST3/Release/$p.vst3" "$REPO/dist/"
done
echo "Built: $REPO/dist"
