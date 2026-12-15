#!/bin/bash
# mapdump.sh GAME ZONE ACT : dump the background maps of a stage (after 700 frames of play) to /tmp/maps/GAME_zZaA_bgN.ppm
g=$1; z=$2; a=$3
SA_BGDUMP=/tmp/maps/${g}_z${z}a${a} python3 $(dirname "$0")/zone_run.py ${HL:-./sa3headless} $g $z $a /tmp/maps/run_${g}_${z}_${a} 700 700 450 > /dev/null
