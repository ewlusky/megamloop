#!/bin/sh
# Checks FMLOOP's thirty Mega Drive sounds against the games they were taken from: the games' VGM rips (the chip's
# register writes as the games made them) are fetched from the Internet Archive's "VGM_Genesis-Mega Drive" collection
# (vgmrips.net's packs; not kept in this repository), then check.py compares.
#     sh tools/vgm_check/run.sh [WORKDIR]          (from fmloop/; needs curl, unzip, python3)
set -e
HERE=$(cd "$(dirname "$0")" && pwd)
W=${1:-${TMPDIR:-/tmp}/vgm_check}
mkdir -p "$W/zip" "$W/raw"
for g in 'Batman (Genesis)' 'Batman - Revenge of the Joker (Genesis)' \
         'Castlevania - Bloodlines (Castlevania - The New Generation, Vampire Killer)' 'Gunstar Heroes' \
         'Mega Man - The Wily Wars' 'Phantasy Star IV' 'Revenge of Shinobi' 'Ristar - The Shooting Star' 'Rockman X3' \
         'Shinobi III' 'Sonic the Hedgehog 2' 'Sparkster' 'Streets of Rage 2 (Bare Knuckle II)' \
         'Thunder Force IV (Lightening Force)'; do
    z="$W/zip/$g.zip"
    [ -f "$z" ] || curl -fsSL -o "$z" "https://archive.org/download/vgm_genesis-mega-drive/$(printf '%s' "$g.zip" |
        sed 's/ /%20/g; s/(/%28/g; s/)/%29/g; s/,/%2C/g')"
    [ -d "$W/raw/$g" ] || unzip -q -o "$z" -d "$W/raw/$g"
done
python3 "$HERE/check.py" "$W/raw"
