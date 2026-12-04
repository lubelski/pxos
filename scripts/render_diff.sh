#!/bin/sh
# Render the host tests' screens at a base commit and in the working tree
# (uncommitted changes included), and report which PNGs are new, gone or
# changed, with each changed one's pixel count, bounding box and a diff
# image (scripts/compare_renders.py). For reviewing a layout or font change:
# "every pixel that moves", without a second worktree.
#
# Usage: render_diff.sh [--family NAME]... [--glob PATTERN]... [--out DIR] BASE-REF
#   --family NAME   render and compare only this font's test_ui pass
#                   (classic, thin, compact or block; the probes' screens
#                   count as classic); repeat for more. Default: all four.
#   --glob PATTERN  compare only renders whose path matches, relative to the
#                   screens folder: 'ui-mono-memo*', 'thin/ui-gray4-*'.
#                   Repeat for more. Everything is still rendered.
#   --out DIR       where the report goes, relative to the repository
#                   (default dist/render-diff). It is
#                   emptied first. scripts/package.sh (and so build.sh)
#                   empties dist/, so copy what you want to keep.
# DIR gets report.txt and before/, after/ and diff/ holding only the files
# that differ, so its images can be attached to a pull request. The base is
# unpacked with git archive into .pio/render-diff/, built and rendered there,
# and removed after. Never talks to a device.
set -eu
cd "$(dirname "$0")/.."
ROOT=$(pwd)

FAMILIES=""
GLOBS=""
OUT=dist/render-diff
usage() { sed -n 's/^# \{0,1\}//; 8,22p' "$0" >&2; exit 2; }
while [ $# -gt 0 ]; do
  case "$1" in
    --family)
      case "${2:-}" in
        classic|thin|compact|block) FAMILIES="$FAMILIES $2" ;;
        *) echo "render_diff.sh: --family takes classic, thin, compact or block" >&2; exit 2 ;;
      esac
      shift 2 ;;
    --glob) [ $# -ge 2 ] || usage; GLOBS="$GLOBS
$2"; shift 2 ;;
    --out) [ $# -ge 2 ] || usage; OUT=$2; shift 2 ;;
    -h|--help) usage ;;
    -*) echo "render_diff.sh: unknown option $1" >&2; exit 2 ;;
    *) break ;;
  esac
done
[ $# -eq 1 ] || usage
BASE=$1
COMMIT=$(git rev-parse --verify --quiet "$BASE^{commit}") || {
  echo "render_diff.sh: $BASE is not a commit" >&2
  exit 2
}

WORK=$ROOT/.pio/render-diff
rm -rf "$WORK"
mkdir -p "$WORK/base"
trap 'rm -rf "$WORK"' EXIT
trap 'exit 130' INT TERM
FAMILY_ARGS=""
for f in $FAMILIES; do FAMILY_ARGS="$FAMILY_ARGS --family $f"; done

# render NAME DIR: run DIR's host tests into $WORK/NAME, quietly unless they
# fail. A base from before host_test.sh had --renders runs all its tests.
render() {
  name=$1 dir=$2
  if grep -q -- '--renders' "$dir/scripts/host_test.sh"; then
    # shellcheck disable=SC2086
    set -- --renders $FAMILY_ARGS
  else
    echo "  ($name's host_test.sh has no --renders: running all its tests)"
    set --
  fi
  start=$(date +%s)
  if ! "$dir/scripts/host_test.sh" "$@" "$WORK/$name" > "$WORK/$name.log" 2>&1; then
    tail -n 40 "$WORK/$name.log" >&2
    echo "render_diff.sh: the host tests failed at $name" >&2
    exit 1
  fi
  echo "  $name: $(find "$WORK/$name" -name '*.png' | wc -l | tr -d ' ') renders in $(( $(date +%s) - start )) s"
}

echo "rendering $BASE ($(git rev-parse --short "$COMMIT")) and the working tree"
git archive "$COMMIT" | tar -x -C "$WORK/base"
render before "$WORK/base"
rm -rf "$WORK/base"
render after "$ROOT"

# With --family, leave out the other fonts' renders, which a base without
# --renders draws anyway. Classic's are the ones at the top.
if [ -n "$FAMILIES" ]; then
  for side in before after; do
    case " $FAMILIES " in *" classic "*) ;; *) find "$WORK/$side" -maxdepth 1 -name '*.png' -delete ;; esac
    for f in thin compact block; do
      case " $FAMILIES " in *" $f "*) ;; *) rm -rf "${WORK:?}/$side/$f" ;; esac
    done
  done
fi

set --
set -f
OLDIFS=$IFS
IFS='
'
for g in $GLOBS; do set -- "$@" --glob "$g"; done
IFS=$OLDIFS
set +f
python3 -I "$ROOT/scripts/compare_renders.py" "$WORK/before" "$WORK/after" "$OUT" "$@"
echo "report, renders and diff images: $OUT/"
