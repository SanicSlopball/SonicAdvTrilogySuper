#!/bin/bash
# rowsweep.sh GAME Z A [ENV...] : camera-range sweep (SA_ROWSWEEP) of one act: map rows / columns only the wide view can show, plus map dumps
# (/tmp/rsw/map_*). Look at those rows in the map: art is fine, junk past the art needs a clamp or fit mode. TAG=<suffix> for variants.
mkdir -p /tmp/rsw
g=$1; z=$2; a=$3; shift 3; tag=${g}_z${z}a${a}${TAG}
t0=$(env "$@" python3 tools/dev/zone_run.py ./sa3headless $g $z $a /tmp/rsw/x_$tag 1 100000 450)
env "$@" SA_ROWSWEEP=$((t0+900)) SA_BGDUMP=/tmp/rsw/map_$tag python3 tools/dev/zone_run.py ./sa3headless $g $z $a /tmp/rsw/r_$tag 902 100000 450 >/dev/null
grep rowsweep /tmp/rsw/r_$tag/stderr.txt | sed "s/^/$tag /"
