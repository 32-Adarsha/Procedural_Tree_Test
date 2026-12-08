#!/usr/bin/env bash
# Creates a clean zip of the project to send to someone else: every committed
# file plus the Dear ImGui sources, without build output, test data or .git.
#
# Usage: ./make_zip.sh [--small] [output.zip]   (default: ../Procedural_Tree_Test.zip)
#   --small   leave out the 33 MB demo GIF so the zip fits email limits (~2 MB)
set -euo pipefail
cd "$(dirname "$0")"

NAME=Procedural_Tree_Test
SMALL=0
OUT=../$NAME.zip
for arg in "$@"; do
  case "$arg" in
    --small) SMALL=1 ;;
    *) OUT=$arg ;;
  esac
done

[[ -d .git ]] || { echo "Run this from the git checkout of the project." >&2; exit 1; }
if [[ -n "$(git status --porcelain --untracked-files=no)" ]]; then
  echo "Warning: uncommitted changes are NOT included (the zip contains the last commit)." >&2
fi

STAGE=$(mktemp -d)
trap 'rm -rf "$STAGE"' EXIT
git archive --format=tar --prefix="$NAME/" HEAD | tar -x -C "$STAGE"
if [[ -f vendor/imgui/imgui.cpp ]]; then
  mkdir -p "$STAGE/$NAME/vendor/imgui"
  rsync -a --exclude .git vendor/imgui/ "$STAGE/$NAME/vendor/imgui/"
else
  echo "Note: vendor/imgui is missing; the recipient's ./setup.sh will download it." >&2
fi

# Internal development notes (implementation plans) are not part of the hand-off.
rm -rf "$STAGE/$NAME/docs/superpowers"
rmdir "$STAGE/$NAME/docs" 2>/dev/null || true

if [[ $SMALL -eq 1 ]]; then
  rm -f "$STAGE/$NAME/assets/Procedural_Tree.gif"
fi

mkdir -p "$(dirname "$OUT")"
OUT_ABS="$(cd "$(dirname "$OUT")" && pwd)/$(basename "$OUT")"
rm -f "$OUT_ABS"
(cd "$STAGE" && zip -qr "$OUT_ABS" "$NAME")
echo "Created $OUT_ABS ($(du -h "$OUT_ABS" | cut -f1))"
