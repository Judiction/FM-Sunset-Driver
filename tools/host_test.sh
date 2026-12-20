#!/bin/sh
# FM1 Sunset Driver - the FM-1 port (app.c) on fm1-base's host simulator, in WSL after build_fm1.sh: runs
# app/tests/smoke.txt and copies its screenshots and recording to build/host_test/.
set -eu
HERE="$(cd "$(dirname "$0")/.." && pwd)"
W="$HOME/sunset"
command -v cc >/dev/null 2>&1 || { apt-get update -qq && apt-get install -y -qq build-essential; }
# the current sources (not only what the last build_fm1.sh copied), as build_fm1.sh lays them out
rm -rf "$W/src" && cp -r "$HERE/src" "$W/src"
mkdir -p "$W/app"
for f in "$HERE/app/"*.c "$HERE/app/"*.h "$HERE/app/"*.toml "$HERE/app/"*.py; do cp "$f" "$W/app/"; done
cp -r "$HERE/app/tests" "$W/app/"
find "$W/src" "$W/app" -maxdepth 1 \( -name "*.c" -o -name "*.h" -o -name "*.toml" -o -name "*.py" \) -exec sed -i "s/\r$//" {} +
sed -i 's/\r$//' "$W/app/tests/"*.txt
cd "$W/vendor/fm1-base"
.venv/bin/python tools/build.py "$W/app" --host 2>&1 | tail -5
OUT="$W/host_out"
rm -rf "$OUT" && mkdir -p "$OUT"
"$W/app/build/host/sunset_driver_host" "$W/app/tests/smoke.txt" "$OUT"
mkdir -p "$HERE/build/host_test"
cp "$OUT"/* "$HERE/build/host_test/" 2>/dev/null || true
ls -l "$HERE/build/host_test/"
