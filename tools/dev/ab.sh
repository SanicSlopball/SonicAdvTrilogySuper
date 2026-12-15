#!/bin/bash
# ab.sh GAME ZONE ACT : OLD (env, previous build) vs ./sa3headless frames of one Time Attack run; prints identical/different counts
g=$1; z=$2; a=$3; export SA_ROMS=${SA_ROMS:-roms}
python3 tools/dev/zone_run.py ${OLD:-./sa3headless_old} $g $z $a /tmp/ab_o_$g$z$a 1800 150 450 >/dev/null
python3 tools/dev/zone_run.py ./sa3headless $g $z $a /tmp/ab_n_$g$z$a 1800 150 450 >/dev/null
s=0; d=0; for f in /tmp/ab_o_$g$z$a/*.ppm; do if cmp -s $f /tmp/ab_n_$g$z$a/$(basename $f); then s=$((s+1)); else d=$((d+1)); fi; done
echo "$g z$z a$a: $s identical, $d different"
