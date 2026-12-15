#!/bin/bash
# identity.sh OLD NEW GAME FRAMES EVERY: non-gameplay screens (intro, title, menus) must be pixel-identical between two builds
OLD=$1; NEW=$2; G=$3; N=$4; E=$5
for b in old new; do rm -rf /tmp/id_$b; mkdir -p /tmp/id_$b; done
BIN_OLD=$OLD BIN_NEW=$NEW
SA_SAV=roms/$G.gba.sav SA_WS=93 SA_WSY=40 $OLD roms/$G.gba $N /tmp/id_old $E > /dev/null 2>&1
SA_SAV=roms/$G.gba.sav SA_WS=93 SA_WSY=40 $NEW roms/$G.gba $N /tmp/id_new $E > /dev/null 2>&1
same=0; diff=0; for f in /tmp/id_old/*.ppm; do if cmp -s $f /tmp/id_new/$(basename $f); then same=$((same+1)); else diff=$((diff+1)); echo "  differs: $(basename $f)"; fi; done
echo "$G: $same identical, $diff different"
