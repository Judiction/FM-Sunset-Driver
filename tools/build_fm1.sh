#!/bin/sh
# FM1 Sunset Driver - build the FM-1 firmware (.fwsc) inside WSL (Ubuntu), with JieLi's Linux toolchain.
# Run from Windows with build_fm1.bat, or in WSL:  sh "/mnt/c/.../FM1 SUNSET DRIVER/tools/build_fm1.sh"
# It makes a release package (identity FM-1_991 + the version in src/sd_core.h, e.g. 0.2 = FM-1_991000200).
#
# Everything is built in the Linux file system (~/sunset): fm1-base is cloned fresh there at the pinned commit (the
# Windows checkout has CRLF line endings, which break its scripts), the toolchain and the SDK's three files are
# fetched by fm1-base's own setup_toolchain.sh, each checked against the SHA-256 or commit in its toolchain.lock,
# and our sources are copied in. The package lands in "FM1 SUNSET DRIVER/firmware/".
set -eu
FM1BASE_COMMIT=e635cda7a27e30d6d20876a5ae2eefac511e4705
HERE="$(cd "$(dirname "$0")/.." && pwd)"
W="$HOME/sunset"

echo "== tools (apt): git, curl, xz, python3"
need=""
for p in git curl xz-utils ca-certificates python3 libfribidi0; do
    dpkg -s "$p" >/dev/null 2>&1 || need="$need $p"
done
if [ -n "$need" ]; then
    if [ "$(id -u)" = 0 ]; then apt-get update -qq && apt-get install -y -qq $need; else sudo apt-get update -qq && sudo apt-get install -y -qq $need; fi
fi

echo "== fm1-base at $FM1BASE_COMMIT"
mkdir -p "$W/vendor"
if [ ! -d "$W/vendor/fm1-base/.git" ]; then
    git clone -q https://github.com/charlesvestal/fm1-base "$W/vendor/fm1-base"
fi
git -C "$W/vendor/fm1-base" fetch -q origin
git -C "$W/vendor/fm1-base" checkout -q "$FM1BASE_COMMIT"
git -C "$W/vendor/fm1-base" submodule update -q --init --recursive

echo "== toolchain (pinned, hash-checked): JieLi's, the AC79 SDK's three files, Python with Pillow"
(cd "$W/vendor/fm1-base" && sh tools/setup_toolchain.sh --only jieli,ac79-sdk,uv,python)

echo "== our sources"
rm -rf "$W/src" "$W/platform" "$W/app" "$W/docs"
mkdir -p "$W/docs"
cp -r "$HERE/src" "$W/src"
cp -r "$HERE/app" "$W/app"
cp "$HERE/docs/card.png" "$W/docs/card.png"     # the release's screenshot (fm1.toml: screenshot)
rm -rf "$W/app/build"
# (the words file from fm1-base's own template, with Linux line endings)
cp "$W/vendor/fm1-base/template/words.tsv" "$W/app/words.tsv"
# Windows line endings out of our text files
find "$W/src" "$W/app" -type f \( -name '*.c' -o -name '*.h' -o -name '*.toml' -o -name '*.py' \) -exec sed -i 's/\r$//' {} +

echo "== build"
cd "$W/vendor/fm1-base"
PY=.venv/bin/python
[ -x "$PY" ] || PY=python3
VER=$(sed -n 's/^#define SD_VERSION "V\([^"]*\)".*/\1/p' "$W/src/sd_core.h")      # the version on the start screen
"$PY" tools/build.py "$W/app" --release "$VER" "$@"

echo "== the package"
mkdir -p "$HERE/firmware"
ls -l "$W/app/build/"
for f in "$W/app/build/"*.fwsc; do
    cp "$f" "$HERE/firmware/"
done
[ -f "$W/app/build/firmware.json" ] && cp "$W/app/build/firmware.json" "$HERE/firmware/"
echo "Done: $(ls "$HERE/firmware/"*.fwsc)"
