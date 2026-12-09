#!/usr/bin/env bash
# Cut a release: the built rom goes to a GitHub release.
#
# The itch.io page holds no files. It links to
#   https://github.com/<repo>/releases/latest
# which always resolves to the newest published release, so the page never
# needs editing when a build ships.
#
# Built locally, never on a hosted runner: the build needs mame/altbeast.zip,
# MAME for the sound capture and art that is not in git.
#
#   tools/release.sh ROM                 # dry run: prints what would happen
#   tools/release.sh ROM --go            # GitHub DRAFT release
#   tools/release.sh ROM --go --public   # published at once
#   --compat ROM   also stage the 4 MiB linear build that boots directly into the game
#
#   --commit REV   the commit the rom was built from (default HEAD); the build
#                  number is its commit count, the same scheme as Backrooms
#
# Auth: gh reads the login already stored on this machine.
set -euo pipefail
cd "$(dirname "$0")/.."

REPO=${REPO:-mholzinger/sega16-2-32x}
GAME=${GAME:-altbeast}

ROM= COMPAT= GO=0 DRAFT=--draft COMMIT=HEAD
while [ $# -gt 0 ]; do
    case "$1" in
        --go) GO=1 ;;
        --public) DRAFT= ;;
        --commit) COMMIT=$2; shift ;;
        --compat) COMPAT=$2; shift ;;
        -*) echo "release: unknown option $1" >&2; exit 2 ;;
        *) ROM=$1 ;;
    esac
    shift
done
[ -n "$ROM" ] && [ -f "$ROM" ] || { echo "usage: tools/release.sh ROM [--compat ROM] [--go] [--public] [--commit REV]" >&2; exit 2; }

run() { if [ "$GO" = 1 ]; then "$@"; else printf '  would run:'; printf ' %q' "$@"; echo; fi; }

echo "[1/3] Identify the build"
SHA=$(git rev-parse --short "$COMMIT")
BUILD=$(git rev-list --count "$COMMIT")
TAG=build-$BUILD
echo "      commit $SHA -> $TAG"
check_rom() {
    local image=$1 stamp
    stamp=$(python3 tools/build_id.py show "$image")
    python3 tools/rom_header.py check "$image"
    echo "      $stamp"
    case "$stamp" in *PRESSURE*) echo "release: $image is a PRESSURE build; refusing." >&2; exit 1 ;; esac
    case "$stamp" in *"$SHA"*) ;; *) echo "release: $image does not name commit $SHA (pass --commit)." >&2; exit 1 ;; esac
}
console_id() { dd if="$1" bs=1 skip=256 count=16 2>/dev/null; }
check_rom "$ROM"
if [ -n "$COMPAT" ]; then
    check_rom "$COMPAT"
    if [ "$(wc -c < "$COMPAT")" -ne 4194304 ] ||
       [ "$(console_id "$COMPAT")" != 'SEGA 32X        ' ]; then
        echo "release: $COMPAT must be a 4 MiB image with the standard 32X header." >&2
        exit 1
    fi
fi

echo "[2/3] Stage the asset and notes"
OUT=build/release/$TAG
mkdir -p "$OUT"
ASSET=$OUT/$GAME-32x-$TAG.32x
cp "$ROM" "$ASSET"
ROM_SHA=$(shasum -a 256 "$ASSET" | cut -d' ' -f1)
NOTES=$OUT/notes.md
MAIN_DESCRIPTION='is the cartridge image. Load it from a flash cartridge, on a MiSTer, or in ares.'
if [ "$(console_id "$ROM")" = 'SEGA SSF        ' ]; then
    MAIN_DESCRIPTION='requires SSF2 cartridge bank switching. It can also run on MiSTer or in ares.'
fi
cat > "$NOTES" <<EOF
$GAME for the Sega 32X, $TAG.

\`$(basename "$ASSET")\` $MAIN_DESCRIPTION

SHA-256 \`$ROM_SHA\`
Built from commit $SHA.
EOF
ASSETS=("$ASSET")
if [ -n "$COMPAT" ]; then
    COMPAT_ASSET=$OUT/$GAME-32x-$TAG-compat.32x
    cp "$COMPAT" "$COMPAT_ASSET"
    COMPAT_SHA=$(shasum -a 256 "$COMPAT_ASSET" | cut -d' ' -f1)
    ASSETS+=("$COMPAT_ASSET")
    cat >> "$NOTES" <<EOF

\`$(basename "$COMPAT_ASSET")\` is the 4 MiB cartridge image for linear-ROM flashcarts. It boots directly into the game.

SHA-256 \`$COMPAT_SHA\`
EOF
    echo "      $COMPAT_ASSET"
fi
echo "      $ASSET"
sed 's/^/      /' "$NOTES"

echo "[3/3] GitHub release ${DRAFT:+(draft) }on $REPO"
if gh release view "$TAG" -R "$REPO" >/dev/null 2>&1; then
    echo "      $TAG already exists on GitHub; leaving it alone."
else
    run gh release create "$TAG" "${ASSETS[@]}" -R "$REPO" $DRAFT \
        --target main --title "$GAME $TAG" --notes-file "$NOTES"
fi

[ "$GO" = 1 ] || echo "Dry run. Nothing was uploaded. Add --go to do it."
