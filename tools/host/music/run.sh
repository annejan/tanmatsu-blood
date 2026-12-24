#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
# SPDX-License-Identifier: GPL-2.0-or-later
#
# Tests port/bl_music.c on a PC: a whole track against ffmpeg's decoder, a
# loop over a track's end and over read errors with AddressSanitizer, and starts and stops from
# two threads with ThreadSanitizer. About a minute.
#   tools/host/music/run.sh <folder with blood02.ogg to blood09.ogg> <work folder>
set -euo pipefail
here=$(cd "$(dirname "$0")" && pwd)
port=$here/../../../components/nblood/port
data=$(cd "$1" && pwd)
mkdir -p "$2"
work=$(cd "$2" && pwd)
cd "$work"
rm -f plain asan tsan
ln -sfn "$data" "$work/blood"
build() { gcc -std=gnu17 -g -O1 -Wall -Wextra -I"$here" -I"$port" "$@" "$here/musictest.c" "$port/bl_music.c" -lm -lpthread; }
build -O2 -o plain &
build -fsanitize=address,undefined -fno-sanitize=shift,signed-integer-overflow -o asan &
build -fsanitize=thread -o tsan &
wait
[ -x plain ] && [ -x asan ] && [ -x tsan ]
./plain whole blood09.ogg ours.raw > whole.txt 2>&1 &
ffmpeg -v error -y -i "$data/blood09.ogg" -f s16le theirs.raw &
./asan loop blood09.ogg > loop.txt 2>&1 || echo "loop: FAILED" &
./asan loop blood09.ogg 9 > errors.txt 2>&1 || echo "read errors: FAILED" &
./tsan storm 20 > storm.txt 2>&1 || echo "storm: FAILED" &
wait
tail -n 1 loop.txt errors.txt storm.txt
grep -c 'WARNING: ThreadSanitizer' storm.txt || true
python3 - <<'P'
import array
a, b = (array.array('h', open(n, 'rb').read()) for n in ('ours.raw', 'theirs.raw'))
n = min(len(a), len(b))
worst = max(abs(x - y) for x, y in zip(a[:n], b[:n]))
print(f'whole track: {len(a) // 2} and {len(b) // 2} frames, the largest difference is {worst}')
P
