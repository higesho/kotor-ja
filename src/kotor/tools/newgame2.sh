#!/bin/sh
# start (pseudo or given TLK env) -> quick character -> skip the opening movie only -> Trask dialog. Run from tools/.
W="python win.py"
$W wclick 400 293; sleep 5          # New Game
$W wclick 180 280; sleep 1
$W wclick 400 487; sleep 4
$W wclick 535 185; sleep 3
$W wclick 555 222; sleep 3
$W wclick 262 486; sleep 3
$W wclick 555 253; sleep 3
$W wclick 270 486; sleep 3
$W wclick 555 284; sleep 8          # Play
for i in 1 2 3 4 5 6 7 8 9 10 11 12 13 14 15; do
  if $W shot mv 2>/dev/null | grep -q "(640, 480)"; then $W vk 0x1b; echo movie-skipped; break; fi
  sleep 2
done
