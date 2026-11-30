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
# Needs ImageMagick (magick or convert, with PDF write support), zip and tar. 7z and rar are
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
# A previous run left this file unwritable; remove it first so re-runs work.
rm -f "$OUT/20-no-permission.cbz"
cp "$OUT/18-single-page.cbz" "$OUT/20-no-permission.cbz"
chmod 000 "$OUT/20-no-permission.cbz"
made 20-no-permission.cbz "chmod 000, must show an error"

# ---- Step 2: more formats and reading modes ----

# 22 Spreads: cover, pairs, a double-page spread in the middle, odd page out.
d=$(fresh spreads)
for i in 1 2 3 4; do page "$d/$i.png" "$i"; done
page "$d/5.png" "5 (double)" '#f7d8d8' 1600x1200
for i in 6 7 8; do page "$d/$i.png" "$i"; done
zipdir "$d" "$OUT/22-spreads.cbz"
made 22-spreads.cbz "two-page: 1 | 2-3 | 4 | 5 alone | 6-7 | 8"

# 23 Manga: ComicInfo.xml says right to left, so it should open that way.
d=$(fresh manga)
for i in $(seq 1 7); do page "$d/$i.png" "M$i" '#f7e4f0'; done
echo '<?xml version="1.0"?><ComicInfo><Series>Manga test</Series><Manga>YesAndRightToLeft</Manga></ComicInfo>' > "$d/ComicInfo.xml"
zipdir "$d" "$OUT/23-manga-rtl.cbz"
made 23-manga-rtl.cbz "opens right to left; M1 on the right in spreads"

# 24 PDF made from page images, with one landscape page.
d=$(fresh pdf)
for i in 1 2 3; do page "$d/$i.png" "PDF $i" '#e0ecf7'; done
page "$d/4.png" "PDF 4 wide" '#e0ecf7' 1600x1000
page "$d/5.png" "PDF 5" '#e0ecf7'
if "${IM[@]}" "$d"/[1-5].png "$OUT/24-sample.pdf" 2>/dev/null; then
    made 24-sample.pdf "5 pages, page 4 landscape"
else
    made 24-sample.pdf "SKIPPED (ImageMagick's policy.xml blocks writing PDF)"
fi

# epub <folder> <output> [rtl]: zip a folder as an EPUB (mimetype first, stored).
epub() {
    local dir="$1" out="$2"
    rm -f "$out"
    (cd "$dir" && zip -q -X -0 "$out" mimetype && zip -q -X -r "$out" META-INF OEBPS)
}

# epubskeleton <folder> <spine attribute> <manifest items> <spine items>
epubskeleton() {
    local d="$1"
    mkdir -p "$d/META-INF" "$d/OEBPS/images" "$d/OEBPS/text"
    printf 'application/epub+zip' > "$d/mimetype"
    cat > "$d/META-INF/container.xml" <<'XML'
<?xml version="1.0"?>
<container version="1.0" xmlns="urn:oasis:names:tc:opendocument:xmlns:container">
  <rootfiles><rootfile full-path="OEBPS/content.opf" media-type="application/oebps-package+xml"/></rootfiles>
</container>
XML
    cat > "$d/OEBPS/content.opf" <<XML
<?xml version="1.0"?>
<package xmlns="http://www.idpf.org/2007/opf" version="3.0">
  <metadata xmlns:dc="http://purl.org/dc/elements/1.1/"><dc:title>Sample</dc:title></metadata>
  <manifest>$3</manifest>
  <spine $2>$4</spine>
</package>
XML
}

# 25 Comic EPUB: one image per page, in spine order (not file-name order).
d=$(fresh epub)
mkdir -p "$d/OEBPS/images"
manifest=""; spine=""
for i in 1 2 3 4; do
    n=$((5 - i)) # file names run backwards, so name order would be wrong
    page "$d/OEBPS/images/p$n.png" "EPUB $i" '#e4f7d8'
    manifest+="<item id=\"i$i\" href=\"images/p$n.png\" media-type=\"image/png\"/><item id=\"t$i\" href=\"text/$i.xhtml\" media-type=\"application/xhtml+xml\"/>"
    spine+="<itemref idref=\"t$i\"/>"
done
epubskeleton "$d" "" "$manifest" "$spine"
for i in 1 2 3 4; do
    n=$((5 - i))
    printf '<?xml version="1.0"?><html xmlns="http://www.w3.org/1999/xhtml"><body><img src="../images/p%s.png" alt=""/></body></html>' "$n" > "$d/OEBPS/text/$i.xhtml"
done
epub "$d" "$OUT/25-comic.epub"
made 25-comic.epub "4 pages EPUB 1..4"

# 26 Text EPUB (a novel): must be refused with a clear message.
d=$(fresh novel)
epubskeleton "$d" "" '<item id="c1" href="text/c1.xhtml" media-type="application/xhtml+xml"/>' '<itemref idref="c1"/>'
printf '<?xml version="1.0"?><html xmlns="http://www.w3.org/1999/xhtml"><body><p>It was a dark and stormy night.</p></body></html>' > "$d/OEBPS/text/c1.xhtml"
epub "$d" "$OUT/26-novel.epub"
made 26-novel.epub "error: a text book, not a comic"

# 27 DRM EPUB: an encrypted page image; must be refused.
d=$(fresh drm)
cp -r "$WORK/epub/." "$d/"
cat > "$d/META-INF/encryption.xml" <<'XML'
<encryption xmlns="urn:oasis:names:tc:opendocument:xmlns:container" xmlns:enc="http://www.w3.org/2001/04/xmlenc#">
  <enc:EncryptedData><enc:CipherData><enc:CipherReference URI="OEBPS/images/p1.png"/></enc:CipherData></enc:EncryptedData>
</encryption>
XML
epub "$d" "$OUT/27-drm.epub"
made 27-drm.epub "error: protected by DRM"

# 28 Damaged PDF.
printf '%%PDF-1.7\nthis is not really a pdf\n' > "$OUT/28-damaged.pdf"
made 28-damaged.pdf "error: damaged PDF"

# ---- Step 3: library ----

# 29 A small library: series in sub-folders, some with ComicInfo.xml and
# some named only by file name, an annual, nested folders and a stray file.
L="$OUT/29-library"
rm -rf "$L"
mkdir -p "$L/Saga" "$L/Paper Girls/2016" "$L/One-shots"
comicinfo() { # comicinfo <dir> <series> <number> <title>
    printf '<?xml version="1.0"?><ComicInfo><Series>%s</Series><Number>%s</Number><Title>%s</Title><Writer>Sample Writer</Writer></ComicInfo>' \
        "$2" "$3" "$4" > "$1/ComicInfo.xml"
}
for n in 1 2 3 10; do
    d=$(fresh "saga$n")
    for p in 1 2 3; do page "$d/$p.png" "Saga $n" '#d8e4f7'; done
    comicinfo "$d" "Saga" "$n" "Chapter $n"
    zipdir "$d" "$L/Saga/issue-$n.cbz" # names say nothing; ComicInfo does
done
d=$(fresh sagaannual)
for p in 1 2; do page "$d/$p.png" "Saga Annual" '#f7e4d8'; done
comicinfo "$d" "Saga" "Annual 1" "The Annual"
zipdir "$d" "$L/Saga/annual.cbz"
for n in 001 002 003; do
    d=$(fresh "pg$n")
    for p in 1 2 3 4; do page "$d/$p.png" "PG $((10#$n))" '#f7d8ef'; done
    zipdir "$d" "$L/Paper Girls/2016/Paper Girls $n (2016) (Digital).cbz"
done
# The newest Saga issue sits in another folder, to check that a series
# gathers its issues from different folders.
mkdir -p "$L/New this week"
d=$(fresh saga11)
for p in 1 2 3; do page "$d/$p.png" "Saga 11" '#d8e4f7'; done
comicinfo "$d" "Saga" "11" "Chapter 11"
zipdir "$d" "$L/New this week/Saga 011.cbz"
d=$(fresh maus)
for p in 1 2; do page "$d/$p.png" "Maus" '#eeeeee'; done
zipdir "$d" "$L/One-shots/Maus.cbz"
cp "$OUT/24-sample.pdf" "$L/One-shots/" 2>/dev/null || true
cp "$OUT/25-comic.epub" "$L/One-shots/"
cp "$OUT/23-manga-rtl.cbz" "$L/One-shots/"
cp "$OUT/10-broken-page.cbz" "$L/One-shots/"
cp "$OUT/08-garbage.cbz" "$L/One-shots/"
echo 'not a comic' > "$L/One-shots/readme.txt"
made 29-library/ "folder for the library: $(find "$L" -type f ! -name '*.txt' | wc -l) books"

# panels <file> <gutter> <border> <panel>...: draws a 800x1200 page of
# panels, each given as "x,y,w,h,label,fill". The label is the panel's
# number in reading order, so you can check the order at a glance.
panels() {
    local file="$1" gutter="$2" border="$3"
    shift 3
    local args=(-size 800x1200 "xc:$gutter" -strokewidth 6 -pointsize 110)
    local spec x y w h label fill
    for spec in "$@"; do
        IFS=, read -r x y w h label fill <<<"$spec"
        args+=(-fill "$fill" -stroke "$border" -draw "rectangle $x,$y $((x + w)),$((y + h))")
        args+=(-fill '#222' -stroke none -annotate "+$((x + w / 2 - 30))+$((y + h / 2 + 40))" "$label")
    done
    "${IM[@]}" "${args[@]}" "$file"
}

# 30 Panel layouts for frame-by-frame reading. Numbers show the expected order.
d=$(fresh panels)
panels "$d/01.png" white black \
    40,40,720,330,1,'#b8c8e8' 40,410,340,330,2,'#e8c8b8' 420,410,340,330,3,'#c8e8b8' \
    40,780,213,380,4,'#e8e0b0' 293,780,213,380,5,'#d8b8e8' 546,780,214,380,6,'#b8e0e0'
panels "$d/02.png" white black \
    40,40,330,1120,1,'#b8c8e8' 410,40,350,540,2,'#e8c8b8' 410,620,350,540,3,'#c8e8b8'
panels "$d/03.png" white black 40,40,720,540,1,'#b8c8e8' 40,620,720,540,2,'#e8c8b8'
# A speech balloon crossing the gutter between the two panels.
"${IM[@]}" "$d/03.png" -fill white -stroke black -strokewidth 5 -draw "ellipse 300,600 120,90 0,360" \
    -fill '#222' -stroke none -pointsize 40 -annotate +215+615 'Balloon!' "$d/03.png"
panels "$d/04.png" black white \
    40,40,340,540,1,'#606878' 420,40,340,540,2,'#786860' 40,620,340,540,3,'#687860' 420,620,340,540,4,'#706078'
panels "$d/05.png" white black 30,30,740,1140,'Splash','#b8c8e8'
panels "$d/06.png" '#f6f1e6' '#333' \
    40,40,460,360,1,white 540,40,220,360,2,white \
    40,440,220,320,3,white 300,440,460,320,4,white \
    40,800,720,360,5,white
# Panels drawn over each other, with no gaps: one running off the top and
# left of the page, an inset over its right side, one over its bottom edge,
# and one butting up against it.
panels "$d/07.png" white black \
    0,0,616,570,1,'#b8c8e8' 464,114,304,396,2,'#e8c8b8' 40,546,320,372,3,'#c8e8b8' 400,570,360,600,4,'#e8e0b0'
zipdir "$d" "$OUT/30-panels.cbz"
made 30-panels.cbz "7 panel layouts, numbered in reading order"

# 31 The same grid as a manga: ComicInfo.xml says right to left.
d=$(fresh panelsmanga)
panels "$d/01.png" white black \
    40,40,720,330,1,'#b8c8e8' 40,410,340,330,3,'#e8c8b8' 420,410,340,330,2,'#c8e8b8' \
    40,780,213,380,6,'#e8e0b0' 293,780,213,380,5,'#d8b8e8' 546,780,214,380,4,'#b8e0e0'
panels "$d/02.png" white black \
    430,40,330,1120,1,'#b8c8e8' 40,40,350,540,2,'#e8c8b8' 40,620,350,540,3,'#c8e8b8'
printf '<?xml version="1.0"?><ComicInfo><Manga>YesAndRightToLeft</Manga></ComicInfo>' > "$d/ComicInfo.xml"
zipdir "$d" "$OUT/31-panels-manga.cbz"
made 31-panels-manga.cbz "manga panel order (right to left)"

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
