#!/usr/bin/env bash
# Saves pages of a comic as image files, numbered the way Gutter numbers them.
#
#   extract-page.sh <book> <page>... [-o output-folder]
#
# Pages count from 1, as in Gutter's page counter. Works with CBZ, CBR, CB7
# and CBT files (anything bsdtar can read), and with PDFs via pdftoppm.
# Images go to the current folder unless -o is given, named
# "<book>-p<page>.<ext>".
#
# Examples:
#   extract-page.sh ~/Comics/Saga-001.cbz 12
#   extract-page.sh ~/Comics/Saga-001.cbz 3 7 12 -o ~/gutter-pages

set -euo pipefail

usage() { sed -n '3,14p' "$0" | sed 's/^# \{0,1\}//'; exit "${1:-0}"; }

out="."
book=""
pages=()
while [ "$#" -gt 0 ]; do
    case "$1" in
        -h|--help) usage ;;
        -o) out="${2:?-o needs a folder}"; shift 2 ;;
        *)
            if [ -z "$book" ]; then book="$1"
            elif [[ "$1" =~ ^[0-9]+$ ]] && [ "$1" -ge 1 ]; then pages+=("$1")
            else echo "Not a page number: $1" >&2; exit 1
            fi
            shift ;;
    esac
done
[ -n "$book" ] && [ "${#pages[@]}" -gt 0 ] || usage 1
[ -f "$book" ] || { echo "No such file: $book" >&2; exit 1; }
mkdir -p "$out"
name="$(basename "${book%.*}")"

if [ "$(head -c 4 "$book")" = "%PDF" ]; then
    command -v pdftoppm >/dev/null || { echo "pdftoppm is needed for PDFs (install poppler)." >&2; exit 1; }
    for n in "${pages[@]}"; do
        pdftoppm -f "$n" -l "$n" -r 150 -png -singlefile "$book" "$out/$name-p$n"
        echo "Saved $out/$name-p$n.png"
    done
    exit 0
fi

command -v bsdtar >/dev/null || { echo "bsdtar is needed (install libarchive)." >&2; exit 1; }
# Page images in natural order (page2 before page10), skipping hidden and
# macOS metadata files, as Gutter does.
mapfile -t images < <(bsdtar -tf "$book" \
    | grep -iE '\.(jpe?g|png|webp|gif|bmp|avif|jxl)$' \
    | grep -vE '(^|/)(\.|__MACOSX/)' \
    | sort -V)
[ "${#images[@]}" -gt 0 ] || { echo "No page images found in $book" >&2; exit 1; }

for n in "${pages[@]}"; do
    if [ "$n" -gt "${#images[@]}" ]; then
        echo "Page $n is past the end: the book has ${#images[@]} pages." >&2
        continue
    fi
    entry="${images[$((n - 1))]}"
    ext="${entry##*.}"
    bsdtar -xOf "$book" "$entry" > "$out/$name-p$n.${ext,,}"
    echo "Saved $out/$name-p$n.${ext,,}  (from $entry)"
done
