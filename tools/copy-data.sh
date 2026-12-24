#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
# SPDX-License-Identifier: GPL-2.0-or-later
#
# Copies the game's files, and only those, to a folder: the "blood" folder
# of an SD card in a card reader.
#   tools/copy-data.sh [--movies] [--music] <folder with BLOOD.RFF> <card>/blood
#
# The Steam release has them in Blood/DOS/C/BLOOD. The base game with Cryptic
# Passage and the demos is 72 MB, the logos are 5 MB, --movies adds 77 MB and
# --music 32 MB.

set -euo pipefail

movies=0 music=0
while [[ "${1:-}" == --* ]]; do
    case "$1" in
        --movies) movies=1 ;;
        --music) music=1 ;;
        *) echo "Unknown option: $1" >&2; exit 2 ;;
    esac
    shift
done
if [ $# -ne 2 ]; then
    sed -n '6,12s/^# \{0,1\}//p' "$0"
    exit 2
fi
from=$1 to=$2

shopt -s nocaseglob nullglob
base=("$from"/{BLOOD,SOUNDS,GUI}.RFF "$from"/BLOOD.INI "$from"/TILES0??.ART "$from"/{SURFACE,VOXEL}.DAT)
if [ "$(find "$from" -maxdepth 1 -iname blood.rff | wc -l)" -ne 1 ]; then
    echo "No BLOOD.RFF in $from" >&2
    exit 1
fi
more=("$from"/CRYPTIC.INI "$from"/CP*.MAP "$from"/CPART??.AR_ "$from"/BLOOD00?.DEM "$from"/{LOGO,GTI}.SMK)
[ $movies = 1 ] && more+=("$from"/CRYPTIC.{SMK,WAV})
[ $music = 1 ] && more+=("$from"/blood0?.ogg)

mkdir -p "$to"
for f in "${base[@]}" "${more[@]}"; do
    # Brace names have no wildcard: nullglob leaves them when missing.
    real=$(find "$from" -maxdepth 1 -iname "$(basename "$f")" | head -1)
    if [ -z "$real" ]; then
        echo "Not there: $(basename "$f")"
        continue
    fi
    cp -u "$real" "$to/"
done
if [ $movies = 1 ]; then
    for f in "$from"/movie/cs*.smk "$from"/movie/cs*822m.wav; do
        mkdir -p "$to/movie"
        cp -u "$f" "$to/movie/"
    done
fi
sync
du -sh "$to"
