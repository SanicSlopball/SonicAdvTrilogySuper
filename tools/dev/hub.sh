#!/bin/bash
# hub.sh GAME(sa3|sp) ZONE OUT [frames] [every] : SA3 Game Start, entering hub ZONE (gStageData.currentLevel/zone poked at load; LV=<level> for
# another act, e.g. 8/9 bonus stages). HL=<headless>, SA_ROMS=<dir>.
D=$(dirname "$0"); R=${SA_ROMS:-roms}; g=$1; z=$2; out=$3; fr=${4:-5600}; ev=${5:-160}
l=$(printf %x ${LV:-$(( (z-1)*10+2 ))}); zz=$(printf %x $((z-1)))
mkdir -p $out; rm -f $out/*
SA_POKE=30008AE:$l:2,30008A9:$zz:1 SA_POKEF=2400 SA_POKEN=145 SA_SAV=$R/$g.gba.sav SA_WS=93 SA_WSY=40 SA_DUMPFROM=${DF:-3000} ${HL:-./sa3headless} $R/$g.gba $fr $out $ev - "$(python3 $D/inputs.py $g)" >/dev/null 2>$out/err
