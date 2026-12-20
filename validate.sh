#!/usr/bin/env bash
# ------------------------------------------------------------------------------
# KRONOSFALL validation gate.
# Builds both configurations (the game must run in Release; Debug-only proves
# nothing), runs unit tests, and runs the bot with the fixed seed. Exits
# non-zero if the build or tests are not playable.
#   usage: ./validate.sh [seconds] [seed] [headless]
#   headless=1 runs without window/GPU (same mode as CI)
# ------------------------------------------------------------------------------
set -euo pipefail
SECS="${1:-100}"
SEED="${2:-20260821}"
EXTRA=""
if [ "${3:-}" = "1" ]; then EXTRA="--headless"; fi
CMAKE="$(command -v cmake || true)"
if [ -z "$CMAKE" ]; then
  CMAKE="/c/Program Files (x86)/Microsoft Visual Studio/2022/BuildTools/Common7/IDE/CommonExtensions/Microsoft/CMake/CMake/bin/cmake.exe"
fi
ROOT="$(cd "$(dirname "$0")" && pwd)"
FAIL=0

for CFG in Debug Release; do
  echo "== build $CFG =="
  if ! "$CMAKE" --build "$ROOT/build" --config "$CFG" --target darknet darknet_tests > "$ROOT/build_${CFG}.log" 2>&1; then
    grep -E "error C|error LNK|error:" "$ROOT/build_${CFG}.log" | head -30 || tail -30 "$ROOT/build_${CFG}.log"
    echo "FAILED: $CFG build failed"
    exit 1
  fi
  grep -E "darknet.vcxproj ->|darknet_tests.vcxproj ->" "$ROOT/build_${CFG}.log" || true
  if [ ! -f "$ROOT/build/$CFG/darknet.exe" ]; then
    echo "FAILED: $CFG did not produce executable"
    exit 1
  fi
done

echo "== unit tests (Release) =="
"$ROOT/build/Release/darknet_tests.exe"

echo "== playable test (Release, ${SECS}s, seed $SEED) $EXTRA =="
set +e
( cd "$ROOT/build/Release" && ./darknet.exe --autotest --test-seconds="$SECS" --seed="$SEED" $EXTRA > validate.log 2>&1 )
CODE=$?
set -e
grep -E "VALIDATION|PHASES:|POSTFX|WORLDLIT|FINAL BOSS" "$ROOT/build/Release/validate.log" | head -20 || true
if [ "$CODE" -ne 0 ] || [ "$(grep -c 'VALIDATION: PASSED' "$ROOT/build/Release/validate.log" || true)" -lt 1 ]; then
  echo "REJECTED (exit $CODE) - reasons above"
  FAIL=1
else
  echo "APPROVED"
fi
exit $FAIL
