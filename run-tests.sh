#!/usr/bin/env bash
# run-tests.sh    run the Blargg DMG test ROMs headless and print a pass/fail table
set -uo pipefail
cd "$(dirname "$0")"

BIN=build/gbemu
[ -x "$BIN" ] || BIN=build/Release/gbemu
if [ ! -x "$BIN" ]; then echo "Emulator not built. Run ./build.sh first."; exit 1; fi

R=roms/gb-test-roms-master
pass=0; total=0

run() { # name  rom  maxframes
    total=$((total + 1))
    if "$BIN" --test "$3" "$R/$2" >/dev/null 2>&1; then
        printf "  \033[32mPASS\033[0m  %s\n" "$1"; pass=$((pass + 1))
    else
        printf "  \033[31mFAIL\033[0m  %s\n" "$1"
    fi
}

echo "Running Blargg DMG test suite..."
run "cpu_instrs   (CPU instructions)"      "cpu_instrs/cpu_instrs.gb"       7000
run "instr_timing (instruction timing)"    "instr_timing/instr_timing.gb"   2000
run "mem_timing   (memory access timing)"  "mem_timing/mem_timing.gb"       3000
run "mem_timing-2 (memory timing, strict)" "mem_timing-2/mem_timing.gb"     4000
run "dmg_sound    (audio, 12 sub-tests)"   "dmg_sound/dmg_sound.gb"         8000
run "oam_bug      (OAM corruption bug)"    "oam_bug/oam_bug.gb"             250000
run "halt_bug     (HALT instruction bug)"  "halt_bug.gb"                    3000

echo
echo "Passed $pass / $total suites."
[ "$pass" -eq "$total" ]
