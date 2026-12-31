#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
# SPDX-License-Identifier: GPL-2.0-or-later
#
# Short presses of a gamepad and of keys, clicks of a mouse and the volume at the
# start, on a PC through the badge's own code. Needs managed_components (a
# badge build fetches them), for the headers.
#   tools/host/input/run.sh
set -euo pipefail
here=$(cd "$(dirname "$0")" && pwd)
root=$(cd "$here/../../.." && pwd)
kit=$root/port-kit
managed=$root/managed_components
port=$root/components/nblood/port
out=$(mktemp -d)
trap 'rm -rf "$out"' EXIT
check=(-O1 -g -Wall -fsanitize=address,undefined -Wno-sign-compare -Wno-unused-function)
gcc -std=gnu2x "${check[@]}" -I "$kit/test/stubs" -I "$managed/badgeteam__hid-host/include" \
    -I "$managed/badgeteam__badge-bsp" -iquote "$managed/espressif__usb_host_hid/include" \
    -I "$kit/components/tpk_badge_hid/include" -I "$kit/components/tpk_badge_hid/src" -I "$port" \
    -ffunction-sections -c -o "$out/badge.o" "$here/badge.c"
g++ -std=gnu++14 "${check[@]}" -I "$here/engine" -I "$port" -c -o "$out/game.o" "$here/game.cpp"
g++ -fsanitize=address,undefined -Wl,--gc-sections -o "$out/presses" "$out/badge.o" "$out/game.o"
"$out/presses"
sed -n '/^static bl_event_t waiting;/,/^int32_t handleevents(void)/p' "$port/bl_layer.cpp" | sed '$d' > "$out/keys.inc"
g++ -std=gnu++14 "${check[@]}" -I "$port" -I "$out" -o "$out/keys" "$here/keys.cpp"
"$out/keys"
gcc -std=gnu17 "${check[@]}" -I "$kit/test/stubs" -I "$kit/components/tpk_audio/include" -I "$port" \
    -DVOLUME_FILE="\"$out/volume.txt\"" -o "$out/volume" "$here/volume.c"
"$out/volume"
