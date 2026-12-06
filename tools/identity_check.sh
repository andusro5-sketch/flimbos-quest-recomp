#!/bin/bash
# Recompiler identity check: runs scripted situations (shop, level completion on every level, timer running out,
# the ending, game over + high-score entry) twice -- pure 6502 emulation and recompiled C -- and compares the whole
# 64K RAM afterwards. Every line must say "0 diff".
#   usage: tools/identity_check.sh path/to/flimbo-headless path/to/flimbo_tape.bin [jobs]
# With MODE=cov it instead collects coverage (.cov) and executed-code images (.img) for tools/recomp.py.
H=${1:?flimbo-headless}; T=${2:?flimbo_tape.bin}; J=${3:-2}; D=${OUT:-identity_out}; mkdir -p "$D"
CODES=(03 05 05 06 06 06 06)   # letters needed per level ($7401+level)
list() {
  for lv in 0 1 2 3 4 5 6; do
    for s in 1 2; do echo "shop_${lv}_$s|5000|-level $lv -p 5:7994=0$lv -p 300:02AB=09 -p 310:0015=01 -r $((s*11+lv))"; done
    echo "done_${lv}|6000|-level $lv -p 5:7994=0$lv -p 300:276F=${CODES[$lv]} -p 310:0015=01 -r $((lv+3))"
    echo "time_${lv}|3000|-level $lv -p 5:7994=0$lv -p 300:0025=00 -p 300:0024=03 -r $((lv+5))"
  done
  for s in 1 2 3; do echo "ending_$s|9000|-level 6 -p 5:7994=06 -p 300:276F=06 -p 310:0015=01 -r $((s+40))"; done
  for s in 4 5 6; do echo "hiscore_$s|6000|-p 1500:02AF=00 -p 1500:02A8=0$s -r $s"; done
  echo "random_long|20000|-r 21"
}
run() {
  IFS='|' read n f a <<< "$1"
  if [ "$MODE" = cov ]; then "$H" "$T" $f $a -noport -cov "$D/$n.cov" -cimg "$D/$n.img" > "$D/$n.log" 2>&1
  else "$H" "$T" $f $a -noport -dumpram "$D/$n.ref" >/dev/null 2>&1; "$H" "$T" $f $a -dumpram "$D/$n.rc" > "$D/$n.rlog" 2>&1
       echo "$n: $(cmp -l "$D/$n.ref" "$D/$n.rc" | wc -l) diff, $(grep -o '[0-9.]*% of' "$D/$n.rlog") native"; fi
}
export -f run; export H T D MODE
list | xargs -P "$J" -I{} bash -c 'run "{}"' | sort
