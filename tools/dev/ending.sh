#!/bin/bash
# ending.sh CASE OUT FRAMES : start one ending through the game's own routine and dump frames (every $EV, from $DF).
# CASE: sa1n sa1x (Congratulations / Extra), sa2n sa2x (final / extra; stage forced to XX / True Area 53), sa3n sa3t spn spt (normal with Tails /
# true). The task running the stage's background routine at frame 3300 continues at the ending routine (SA_ENDING); SA1/SA2 go through a
# small stub (stub.py) that does TasksDestroyAll + queue resets + the Create call, like the games' own stage-clear code. EXTRA="SA_CHEATS=8" etc.
D=$(dirname "$0"); c=$1; out=$2; fr=$3; R=${SA_ROMS:-roms}; HL=${HL:-./sa3headless}
mkdir -p $out; rm -f $out/*
E="SA_WSACT=1 SA_WS=${WS:-93} SA_WSY=${WSY:-40} SA_DUMPFROM=${DF:-3200}"
case $c in
 sa1n|sa1x) rom=sa1; cr=$([ $c = sa1n ] && echo 08065884 || echo 080670F8); lv=$([ $c = sa1n ] && echo C || echo D)
    STUB=$(python3 $D/stub.py 087FFF00 08001954 $cr 0 3002384:300211c,30045f8:3002324 3004c30 3001f90)
    E="$E SA_STUB=$STUB SA_ENDING=3300:087FFF00:$lv" ;;
 sa2n|sa2x) rom=sa2; lv=$([ $c = sa2n ] && echo 1C || echo 1E); st=$([ $c = sa2n ] && echo 1C || echo 1D)
    STUB=$(python3 $D/stub.py 08FFFF00 080029D0 0808E8B0 0 3002ae4:300287c,3004d5c:3002a84 3005390 30026f0)
    E="$E SA_POKE=30055B4:$st:1 SA_POKEF=1200 SA_POKEN=280 SA_STUB=$STUB SA_ENDING=3300:08FFFF00:$lv" ;;
 sa3n|sa3t|spn|spt) rom=${c%?}; fn=$([ $rom = sa3 ] && echo 08055378 || echo 08055374); lv=$([ ${c: -1} = n ] && echo 47 || echo 48)
    E="$E SA_POKE=30008AE:2:2,30008A9:0:1 SA_POKEF=2400 SA_POKEN=145 SA_ENDING=3300:$fn:$lv"
    [ ${c: -1} = n ] && E="$E SA_POKE2=30015EA:1:1 SA_POKE2F=3299 SA_POKE2N=1" ;;
 *) echo "unknown case $c"; exit 1 ;;
esac
env $E $EXTRA SA_SAV=$R/$rom.gba.sav $HL $R/$rom.gba $fr $out ${EV:-300} - "$(python3 $D/inputs.py $rom)" > $out/out 2> $out/err
echo "$c exit=$? $(tail -1 $out/out)"
