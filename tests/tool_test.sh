#!/bin/bash
# tool_test.sh <simulator build of gk61-tool> <firmware.bin>
T="$1"; F="$2"; bad=0; W=$(mktemp -d)
t(){ local name="$1" rc="$2" want="$3"; shift 3; out=$(env "$@" 2>&1); r=$?; if [ $r = $rc ] && grep -q -- "$want" <<<"$out"; then echo "PASS $name"; else echo "FAIL $name (rc=$r)"; echo "$out"|tail -5; bad=1; fi; }
G="bootloader_intact=1"; M="model=655491117"
t "check only, no contact"        0 "erases=0 writes=0" "$T" check "$F"
t "refuses without permission"    1 "erases=0 writes=0" "$T" flash "$F"
t "full flash works"              0 "mode=app erases=1 .*$M image_ok=1 $G" "$T" flash "$F" --erase-original
t "other model refused untouched" 1 "mode=app erases=0 writes=0" SIM_MODEL=other "$T" flash "$F" --erase-original
t "other model refused in boot"   1 "erases=0 writes=0" SIM_MODE=boot SIM_MODEL=other "$T" flash "$F" --erase-original
t "--recover can't skip model"    1 "erases=0 writes=0" SIM_MODE=boot SIM_MODEL=other "$T" flash "$F" --erase-original --recover
t "blank model needs --recover"   1 "erases=0 writes=0" SIM_MODE=boot SIM_MODEL=blank "$T" flash "$F" --erase-original
t "recovery after failed flash"   0 "$M image_ok=1 $G" SIM_MODE=boot SIM_MODEL=blank "$T" flash "$F" --erase-original --recover
t "unplugged halfway stays boot"  1 "mode=boot .*image_ok=0 $G" SIM_FAIL_AT=50 "$T" flash "$F" --erase-original
t "damaged transfer is caught"    1 "mode=boot .*image_ok=0 $G" SIM_CORRUPT=1 "$T" flash "$F" --erase-original
head -c 17624 /dev/urandom > "$W/junk.bin"; t "random file refused" 1 "erases=0 writes=0" "$T" flash "$W/junk.bin" --erase-original
head -c 60000 /dev/zero > "$W/big.bin"; t "oversized file refused" 1 "erases=0 writes=0" "$T" flash "$W/big.bin" --erase-original
rm -f "$W/junk.bin" "$W/big.bin"; rmdir "$W"; exit $bad
