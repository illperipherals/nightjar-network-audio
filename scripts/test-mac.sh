#!/bin/bash
# Builds and runs the tests on a Mac. Needs Xcode's command line tools and scripts/setup.sh.
# The peers of these tests stay inside this computer and use a port of their own: they don't meet Live or a Maschine+.
#   scripts/test-mac.sh [playout auto catching loops counts watch board stems names many mute feature recovery safety plugin link]     default: all
. "$(dirname "$0")/common.sh"
OUT=$WORK/mac; rm -rf "$OUT/src"; mkdir -p "$OUT/src" "$OUT/vst" "$OUT/link"; cp -R "$REPO"/plugins/link* "$OUT/src/"
SDK=$(xcrun --show-sdk-path); LINK=$WORK/link
NET=(-DLINK_PLATFORM_MACOSX=1 -Wno-multichar -isystem "$REPO/tests/mac/local-only" -isystem "$LINK/include" -isystem "$LINK/modules/asio-standalone/asio/include")
CXX=(xcrun clang++ -isysroot "$SDK" -O1 -g -Dfdatasync=fsync)   # a Mac has no fdatasync
# Two differences between macOS and Linux: the thread name call, and priority 0, which is normal on Linux and the
# lowest on a Mac. "Test Send" keeps the tests apart from a real Send.
cd "$OUT/src"
for f in linksend/LinkSender.h linksend/LinkSender.cpp linkreceive/LinkReceiver.cpp; do
    sed -i '' 's/pthread_setname_np(pthread_self(), /pthread_setname_np(/;s/"Maschine+ Send"/"Test Send"/;s/sched_param param{};/sched_param param{}; param.sched_priority = 31;/' $f
done

playout() { "${CXX[@]}" -std=c++20 linkreceive/test/playout_test.cpp -o "$OUT/playout"; "$OUT/playout"; }
auto() { "${CXX[@]}" -std=c++20 linkreceive/test/auto_test.cpp -o "$OUT/auto"; "$OUT/auto"; }
catching() { "${CXX[@]}" -std=c++20 linkreceive/test/catch_test.cpp -o "$OUT/catch"; "$OUT/catch"; }
loops() { "${CXX[@]}" -std=c++20 linkreceive/test/loop_test.cpp -o "$OUT/loops"; "$OUT/loops"; }
counts() { "${CXX[@]}" -std=c++20 linkreceive/test/count_test.cpp -o "$OUT/counts"; "$OUT/counts"; }
watch() { "${CXX[@]}" -std=c++20 linkshared/test/watch_test.cpp -o "$OUT/watch"; "$OUT/watch"; }
board() { "${CXX[@]}" -std=c++20 linksend/test/board_test.cpp -o "$OUT/board"; "$OUT/board"; }
mute() {
    "${CXX[@]}" -std=c++20 "${NET[@]}" linkreceive/test/mute_test.cpp linksend/{LinkSender,SoundColor}.cpp linkreceive/LinkReceiver.cpp -o "$OUT/mute"
    "$OUT/mute" 2> "$OUT/mute.log"
}
feature() {
    "${CXX[@]}" -std=c++20 "${NET[@]}" linkreceive/test/feature_test.cpp linksend/{LinkSender,SoundColor}.cpp linkreceive/LinkReceiver.cpp -o "$OUT/feature"
    "$OUT/feature" 2> "$OUT/feature.log"
}
guard() { "${CXX[@]}" -std=c++20 -dynamiclib "$REPO/tests/mac/realtime_guard.cpp" -install_name "$OUT/guard.dylib" -o "$OUT/guard.dylib"; }
# SANITIZE=thread or address: with that checker instead of the guard
safety() {
    if [ -n "${SANITIZE:-}" ]; then
        "${CXX[@]}" -std=c++20 "${NET[@]}" -fsanitize="$SANITIZE" -DWITHOUT_GUARD linkreceive/test/safety_test.cpp linksend/{LinkSender,SoundColor}.cpp linkreceive/LinkReceiver.cpp -o "$OUT/safety_$SANITIZE"
        "$OUT/safety_$SANITIZE" 2> "$OUT/safety_$SANITIZE.log"; return
    fi
    guard
    "${CXX[@]}" -std=c++20 "${NET[@]}" linkreceive/test/safety_test.cpp linksend/{LinkSender,SoundColor}.cpp linkreceive/LinkReceiver.cpp "$OUT/guard.dylib" -o "$OUT/safety"
    "$OUT/safety" 2> "$OUT/safety.log"
}
recovery() {
    "${CXX[@]}" -std=c++20 "${NET[@]}" linkreceive/test/recovery_test.cpp linkreceive/LinkReceiver.cpp -o "$OUT/recovery"
    "$OUT/recovery" 2> "$OUT/recovery.log"
}
stems() { "${CXX[@]}" -std=c++20 linksend/test/stem_test.cpp linksend/{StemRecorder,SoundColor}.cpp -o "$OUT/stems"; "$OUT/stems"; }
names() {
    "${CXX[@]}" -std=c++20 "${NET[@]}" linkreceive/test/name_test.cpp linksend/{LinkSender,SoundColor}.cpp -o "$OUT/names"; "$OUT/names" 2> "$OUT/names.log"
}
many() {
    "${CXX[@]}" -std=c++20 "${NET[@]}" linkreceive/test/many_test.cpp linksend/{LinkSender,SoundColor}.cpp -o "$OUT/many"; "$OUT/many" 2> "$OUT/many.log"
}
plugin() {
    local V=$WORK/vst3sdk N=$WORK/ni/common
    guard
    if [ ! -d "$V" ]; then
        git -c advice.detachedHead=false clone -q --depth 1 --branch $VST3_TAG https://github.com/steinbergmedia/vst3sdk.git "$V"
        git -C "$V" submodule -q update --init --depth 1 base cmake pluginterfaces public.sdk
    fi
    export V OUT SDK
    (cd "$V" && ls base/source/{baseiids,fobject,fstring,fbuffer,fdebug,fstreamer,updatehandler,timer,fdynlib}.cpp \
        base/thread/source/{flock,fcondition}.cpp pluginterfaces/base/{conststringtable,coreiids,funknown,ustring}.cpp \
        public.sdk/source/common/{commoniids,pluginview,memorystream,commonstringconvert}.cpp public.sdk/source/main/pluginfactory.cpp \
        public.sdk/source/vst/{vstinitiids,vstbus,vstparameters,vstcomponent,vstcomponentbase,vstaudioeffect,vstsinglecomponenteffect}.cpp \
        public.sdk/source/vst/hosting/{eventlist,hostclasses,parameterchanges,pluginterfacesupport}.cpp public.sdk/source/vst/utility/stringconvert.cpp) |
        xargs -P 4 -n 1 bash -c 'o=$OUT/vst/$(basename "$1" .cpp).o; [ -f "$o" ] || xcrun clang++ -isysroot "$SDK" -std=c++20 -O1 -DRELEASE=1 -w -I"$V" -c "$V/$1" -o "$o"' _
    "${CXX[@]}" -std=c++20 -w "${NET[@]}" -DRELEASE=1 -I"$V" -I"$N" -DLAB_PLUGIN_VERSION='"0.10.0"' -framework CoreFoundation \
        linkreceive/test/plugin_test{,_send,_receive}.cpp linksend/LinkSender.cpp linksend/{StemRecorder,SoundColor}.cpp linkreceive/LinkReceiver.cpp \
        "$N"/vst/{ParamEffect,ParamTable,State}.cpp "$OUT"/vst/*.o "$OUT/guard.dylib" -o "$OUT/plugin"
    mkdir -p "$OUT/names-from/VST"; cp "$OUT/plugin" "$OUT/names-from/VST/"   # the Send looks for a sound's name beside a folder VST
    "$OUT/names-from/VST/plugin" 2> "$OUT/plugin.log"
}
# Link's own unit tests, with our changes. Two programs: both parts of Link have a test case named "PeerGateways".
link() {
    local catch; catch=$(dirname "$(find "$LINK" -name catch.hpp | head -n 1)")
    printf '#define CATCH_CONFIG_MAIN\n#include <catch.hpp>\n' > "$OUT/link/main.cpp"
    export OUT SDK LINK catch
    (find "$LINK/src/ableton" -name 'tst_*.cpp' -print0; printf '%s\0' "$OUT/link/main.cpp" "$LINK/src/ableton/test/serial_io/SchedulerTree.cpp") |
        xargs -0 -P 4 -n 1 bash -c 'f=$1; xcrun clang++ -isysroot "$SDK" -std=c++17 -O0 -DLINK_PLATFORM_MACOSX=1 -Wno-multichar -I"$LINK/include" -I"$LINK/src" -isystem "$LINK/modules/asio-standalone/asio/include" -isystem "$catch" -c "$f" -o "$OUT/link/$(basename "$(dirname "$f")")_$(basename "$f" .cpp).o"' _
    local part f o
    for part in link_audio others; do
        o=()
        for f in "$OUT"/link/*.o; do
            case $f in
                */link_audio_tst*) [ $part = link_audio ] && o+=("$f") || true ;;
                *_tst_*) [ $part = others ] && o+=("$f") || true ;;
                *) o+=("$f") ;;
            esac
        done
        xcrun clang++ -isysroot "$SDK" "${o[@]}" -o "$OUT/link_$part"; echo "Link, $part:"; "$OUT/link_$part" | tail -n 3
    done
}
[ $# -gt 0 ] || set -- playout auto catching loops counts watch board stems names many mute feature recovery safety plugin link
for t in "$@"; do echo "== $t"; $t; done
echo "All passed"
