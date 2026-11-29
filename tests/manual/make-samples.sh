#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
#
# Builds the sample comics used by docs/TEST_PLAN.md.
#
#   tests/manual/make-samples.sh [output-dir] [--big]
#
# Output goes to ./gutter-samples by default. --big also builds a large
# (several hundred MB) archive for the performance checks.
#
# Needs ImageMagick (magick or convert), zip and tar. 7z and rar are
# optional: without them the CB7 and real-RAR samples are skipped.

set -euo pipefail

OUT="gutter-samples"
BIG=0
for arg in "$@"; do
    case "$arg" in
        --big) BIG=1 ;;
        -h|--help) sed -n '3,13p' "$0"; exit 0 ;;
        *) OUT="$arg" ;;
    esac
done

if command -v magick >/dev/null; then
    IM=(magick)
elif command -v convert >/dev/null; then
    IM=(convert)
else
    echo "ImageMagick is required (install imagemagick)." >&2
    exit 1
fi
for tool in zip tar; do
    command -v "$tool" >/dev/null || { echo "$tool is required." >&2; exit 1; }
done

mkdir -p "$OUT"
OUT="$(cd "$OUT" && pwd)"
WORK="$(mktemp -d)"
trap 'rm -rf "$WORK"' EXIT

# page <file> <label> [colour] [WxH] [bit depth]
# Draws a page with a big label so you can tell pages apart at a glance.
page() {
    local file="$1" label="$2" colour="${3:-#f4e9d8}" size="${4:-800x1200}" depth="${5:-8}"
    "${IM[@]}" -size "$size" "xc:$colour" \
        -fill '#222' -gravity center -pointsize 140 -annotate 0 "$label" \
        -bordercolor '#333' -border 12 -depth "$depth" "$file"
}

# fresh <name>: an empty staging folder for one sample
fresh() {
    rm -rf "${WORK:?}/$1"
    mkdir -p "$WORK/$1"
    echo "$WORK/$1"
}

# zipdir <folder> <archive> [entries...]: zip entries (default: all) in the given order
zipdir() {
    local dir="$1" archive="$2"
    shift 2
    rm -f "$archive"
    if [ "$#" -eq 0 ]; then
        (cd "$dir" && zip -qr -X "$archive" .)
    else
        (cd "$dir" && zip -q -X "$archive" "$@")
    fi
}

made() { printf '  %-34s %s\n' "$1" "$2"; }

echo "Building samples in $OUT"

# 01 Basic: 12 pages, unpadded names, stored out of order in the zip.
d=$(fresh basic)
for i in $(seq 1 12); do page "$d/page$i.png" "$i"; done
zipdir "$d" "$OUT/01-basic.cbz" page7.png page12.png page1.png page10.png page2.png \
    page3.png page11.png page4.png page9.png page5.png page8.png page6.png
made 01-basic.cbz "12 pages, must read 1..12 in order"

# 02 Second book, different colour, for switching between books.
d=$(fresh second)
for i in $(seq 1 5); do page "$d/p$i.jpg" "B$i" '#cde4f7'; done
zipdir "$d" "$OUT/02-second-book.cbz"
made 02-second-book.cbz "5 blue pages B1..B5"

# 03 Mixed image formats.
d=$(fresh formats)
page "$d/01.jpg" "JPG"
page "$d/02.png" "PNG"
page "$d/03.gif" "GIF"
page "$d/04.bmp" "BMP"
page "$d/05.webp" "WEBP" || true
page "$d/06.JPEG" "JPEG caps"
if "${IM[@]}" -list format 2>/dev/null | grep -qiE '^ *AVIF.* rw'; then page "$d/07.avif" "AVIF"; fi
if "${IM[@]}" -list format 2>/dev/null | grep -qiE '^ *JXL.* rw'; then page "$d/08.jxl" "JXL"; fi
zipdir "$d" "$OUT/03-image-formats.cbz"
made 03-image-formats.cbz "$(ls "$d" | wc -l) pages, one per image format"

# 04 Junk entries that must be ignored, plus pages in a sub-folder.
d=$(fresh junk)
mkdir -p "$d/Issue 01" "$d/__MACOSX/Issue 01" "$d/extras"
for i in 1 2 3; do page "$d/Issue 01/$i.jpg" "$i"; done
cp "$d/Issue 01/1.jpg" "$d/__MACOSX/Issue 01/._1.jpg"
cp "$d/Issue 01/2.jpg" "$d/__MACOSX/Issue 01/99.jpg"
cp "$d/Issue 01/1.jpg" "$d/Issue 01/.hidden.jpg"
echo '<ComicInfo><Title>Junk test</Title></ComicInfo>' > "$d/ComicInfo.xml"
echo 'not an image' > "$d/Thumbs.db"
echo 'scanned by someone' > "$d/extras/readme.txt"
zipdir "$d" "$OUT/04-junk-files.cbz"
made 04-junk-files.cbz "3 real pages; xml, txt, hidden and __MACOSX ignored"

# 05 Odd page shapes.
d=$(fresh shapes)
page "$d/1.png" "Normal"
page "$d/2.png" "Tall" '#e8f4d8' 800x6000
page "$d/3.png" "Double spread" '#f7d8d8' 2400x1200
page "$d/4.png" "Tiny" '#eeeeee' 60x90
# 16-bit on purpose: it needs ~430 MB to decode, over Qt's default limit.
page "$d/5.png" "Huge" '#f4e9d8' 6000x9000 16
zipdir "$d" "$OUT/05-page-shapes.cbz"
made 05-page-shapes.cbz "normal, tall webtoon, wide spread, tiny, 16-bit 6000x9000"

# 06 Leading zeros and mixed padding.
d=$(fresh padding)
for n in 001 2 03 10 0011 100; do page "$d/$n.jpg" "$((10#$n))"; done
zipdir "$d" "$OUT/06-zero-padding.cbz"
made 06-zero-padding.cbz "must read 1, 2, 3, 10, 11, 100"

# 07 Archive with no images.
d=$(fresh noimages)
echo 'hello' > "$d/readme.txt"
echo '<ComicInfo/>' > "$d/ComicInfo.xml"
zipdir "$d" "$OUT/07-no-images.cbz"
made 07-no-images.cbz "error: contains no images"

# 08 Not an archive at all.
head -c 200000 /dev/urandom > "$OUT/08-garbage.cbz"
made 08-garbage.cbz "random bytes, must show an error"

# 09 Truncated download.
size=$(stat -c %s "$OUT/01-basic.cbz")
head -c $((size / 2)) "$OUT/01-basic.cbz" > "$OUT/09-truncated.cbz"
made 09-truncated.cbz "first half of 01-basic.cbz"

# 10 One broken page in the middle.
d=$(fresh brokenpage)
for i in 1 2 4 5; do page "$d/$i.jpg" "$i"; done
head -c 5000 /dev/urandom > "$d/3.jpg"
zipdir "$d" "$OUT/10-broken-page.cbz"
made 10-broken-page.cbz "page 3 is not a real image"

# 11 Zero-byte file.
: > "$OUT/11-empty-file.cbz"
made 11-empty-file.cbz "0 bytes"

# 12 A ZIP named .cbr (very common in the wild).
cp "$OUT/02-second-book.cbz" "$OUT/12-zip-named-as.cbr"
made 12-zip-named-as.cbr "ZIP data with a .cbr name, must open"

# 13 Real RAR, if rar is installed.
if command -v rar >/dev/null; then
    d=$(fresh rar)
    for i in $(seq 1 6); do page "$d/$i.jpg" "R$i" '#e4d8f7'; done
    rm -f "$OUT/13-real-rar.cbr"
    (cd "$d" && rar a -idq "$OUT/13-real-rar.cbr" ./*.jpg)
    made 13-real-rar.cbr "6 purple pages R1..R6"
else
    made "13-real-rar.cbr" "SKIPPED (install rar, or use a real CBR you own)"
fi

# 14 CB7, if 7z is installed.
SEVENZ=""
for c in 7z 7zz 7za; do command -v "$c" >/dev/null && { SEVENZ="$c"; break; }; done
if [ -n "$SEVENZ" ]; then
    d=$(fresh sevenz)
    for i in $(seq 1 4); do page "$d/$i.png" "7z $i" '#d8f7ef'; done
    rm -f "$OUT/14-sample.cb7"
    (cd "$d" && "$SEVENZ" a -bd -bso0 "$OUT/14-sample.cb7" ./*.png)
    made 14-sample.cb7 "4 pages"
else
    made "14-sample.cb7" "SKIPPED (install 7zip or p7zip)"
fi

# 15 CBT (tar).
d=$(fresh tar)
for i in $(seq 1 4); do page "$d/$i.png" "tar $i" '#f7f0d8'; done
(cd "$d" && tar -cf "$OUT/15-sample.cbt" ./*.png)
made 15-sample.cbt "4 pages"

# 16 Unicode and spaces in the file name and in entry names.
d=$(fresh unicode)
page "$d/página 1 — 漫画.png" "1"
page "$d/página 2 — 漫画.png" "2"
zipdir "$d" "$OUT/16 Ünïcödé 漫画 & spaces.cbz"
made "16 Ünïcödé 漫画 & spaces.cbz" "2 pages, odd names everywhere"

# 17 Password-protected ZIP.
d=$(fresh password)
for i in 1 2; do page "$d/$i.jpg" "$i"; done
rm -f "$OUT/17-password.cbz"
(cd "$d" && zip -q -X -P secret "$OUT/17-password.cbz" ./*.jpg)
made 17-password.cbz "encrypted, password 'secret'"

# 18 Single page.
d=$(fresh single)
page "$d/only.jpg" "Only page"
zipdir "$d" "$OUT/18-single-page.cbz"
made 18-single-page.cbz "1 page"

# 19 Not a comic extension, for drag-and-drop rejection.
echo 'just text' > "$OUT/19-not-a-comic.txt"
made 19-not-a-comic.txt "drop must be refused"

# 20 Unreadable file.
cp "$OUT/18-single-page.cbz" "$OUT/20-no-permission.cbz"
chmod 000 "$OUT/20-no-permission.cbz"
made 20-no-permission.cbz "chmod 000, must show an error"

# 21 Big book (optional).
if [ "$BIG" -eq 1 ]; then
    d=$(fresh big)
    echo "  building 21-big.cbz (300 noisy 2000x3000 pages, takes a few minutes)..."
    "${IM[@]}" -size 2000x3000 xc:gray +noise Random -quality 92 "$WORK/noise.jpg"
    for i in $(seq 1 300); do
        "${IM[@]}" "$WORK/noise.jpg" -fill white -stroke black -strokewidth 6 \
            -gravity center -pointsize 400 -annotate 0 "$i" -quality 92 "$d/$(printf '%03d' "$i").jpg"
    done
    zipdir "$d" "$OUT/21-big.cbz"
    made 21-big.cbz "300 pages, $(du -h "$OUT/21-big.cbz" | cut -f1)"
fi

echo "Done."
