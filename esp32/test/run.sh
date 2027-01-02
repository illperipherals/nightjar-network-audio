#!/bin/bash
# Runs the receiver on an emulated ESP32-S3 against a real Link Audio sender on this computer, and checks what
# its DAC would get. Linux, as root (it makes a network interface), after building as in README.md.
# TYPE holds lines to type on its console, each after a wait: TYPE="10 play 2".
# run.sh <qemu-system-xtensa> [seconds] [sample rate]
set -euo pipefail
here=$(cd "$(dirname "$0")" && pwd); work=$here/../work; build=$work/build-qemu
qemu=$1; seconds=${2:-40}; rate=${3:-48000}
(cd "$build" && python3 -m esptool --chip esp32s3 merge_bin --fill-flash-size 8MB -o flash.bin @flash_args >/dev/null)
ip link del njtap 2>/dev/null || true
ip tuntap add dev njtap mode tap
ip addr add 10.77.0.1/24 dev njtap
ip link set njtap up
trap 'kill $(jobs -p) 2>/dev/null || true; ip link del njtap 2>/dev/null || true' EXIT
python3 "$here/check.py" "$seconds" "$work/heard.wav" & check=$!
"$work/sender" "$seconds" "$rate" & 
timeout "$((seconds + 2))" "$qemu" -M esp32s3 -m 8M -nographic -no-reboot \
    -global driver=ssi_psram,property=is_octal,value=true \
    -drive file="$build/flash.bin",if=mtd,format=raw \
    -nic tap,model=open_eth,ifname=njtap,script=no,downscript=no \
    ${QEMU_MORE:-} < <(while read -r wait line && [ -n "$wait" ]; do sleep "$wait"; printf '%s\r' "$line"; done <<<"${TYPE:-}"; sleep "$seconds") >"$work/console.log" 2>&1 || true
wait $check
