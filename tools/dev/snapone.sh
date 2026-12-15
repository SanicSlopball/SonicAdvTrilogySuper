#!/bin/bash
g=$1; z=$2; a=$3
SA_SNAPLOG=1 python3 $(dirname "$0")/zone_run.py ${HL:-./sa3headless} $g $z $a /tmp/snap/${g}_${z}_${a} 1800 1800 450 > /dev/null 2>&1
echo "$g z$z a$a: $(grep snapsum /tmp/snap/${g}_${z}_${a}/stderr.txt | tail -1 | cut -d' ' -f3-) | $(grep '^\[snap\]' /tmp/snap/${g}_${z}_${a}/stderr.txt | head -2 | tr '\n' ' ')"
