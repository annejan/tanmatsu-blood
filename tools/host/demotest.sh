#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
# SPDX-License-Identifier: GPL-2.0-or-later
#
# Plays the game's four demos on a PC with upstream's code and with the
# files that patches.cmake changed, and compares every 8-bit picture. Needs
# a badge build (the changed files come from it), SDL 2, and the game's data
# with BLOOD000.DEM to BLOOD003.DEM. With PURGE=1 the resource cache is told
# that memory is full at every second request.
#   tools/host/demotest.sh <work folder> <game data> [width height]
# Give a work folder on disk, such as build/host: it takes 300 MB, and /tmp
# is in RAM.
#
# On 2026-12-24: 11,708 of 12,000 pictures the same at 320x200. The others
# differ in a few pixels of voxels far away (DISTRECIPSIZ).
# The same number on 2026-12-31, for 0.1.1.

set -euo pipefail
here=$(cd "$(dirname "$0")" && pwd)
root=$(cd "$here/../.." && pwd)
work=$1 data=$(cd "$2" && pwd) width=${3:-320} height=${4:-200}
mkdir -p "$work"
cd "$work"
flags=(NOONE_EXTENSIONS=0 USE_OPENGL=0 POLYMER=0 HAVE_GTK2=0 STARTUP_WINDOW=0 USE_LIBVPX=0 LTO=0 PRETTY_OUTPUT=0)
for t in ref new; do
    rm -rf "$t"
    mkdir "$t"
    git -C "$root/components/nblood/NBlood" archive HEAD | tar x -C "$t"
done
python3 "$here/prepare.py"
for t in ref new; do
    make -C "$t" -j"${JOBS:-2}" blood "${flags[@]}" > "$t.log" 2>&1
done
for t in ref new; do
    rm -rf "run-$t"
    mkdir "run-$t"
    (
        cd "run-$t"
        ln -s "$data"/* .
        printf '[Setup]\nForceSetup = 0\n[Screen Setup]\nScreenBPP = 8\nScreenHeight = %d\nScreenMode = 0\nScreenWidth = %d\nMaxFPS = 0\n' \
            "$height" "$width" > test.cfg
        HOME=$PWD PROF_FRAMES=12000 SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy \
            timeout 300 "../$t/nblood" -usecwd -cfg test.cfg -quick -nosetup > out.log 2>&1
    )
done
echo "Pictures that differ: $(diff run-ref/crc.txt run-new/crc.txt | grep -c '^<' || true) of $(wc -l < run-ref/crc.txt)"
