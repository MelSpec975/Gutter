---
name: gutter-panels
description: Make a Gutter panel file (.gut) for a comic archive (CBZ, CBR, CB7, CBT) so Gutter's frame-by-frame reading follows hand-checked panels. Use when someone uploads or points at a comic and asks for a .gut file, panel boxes, or panel reading order for Gutter.
---

# Gutter panel files from a comic

[Gutter](https://github.com/MelSpec975/Gutter) is a comic reader for Linux
with a frame-by-frame mode. Its **Import Panels…** menu reads a `.gut` file
that lists each page's panels in reading order. This skill makes that file
from a comic archive without Gutter: a script proposes panels, **you check
every page by eye and fix what's wrong**, and the script writes the file.

The detector is simple. It does well on clean grids with white or black
gutters and badly on bleeds, overlapping or slanted panels, and art without
borders. Your review is the important part: most real comics need fixes on
some pages.

## What a .gut file must match

Gutter refuses a file whose `book.sha256` and `book.size` don't match the
comic's file **byte for byte**, and page numbers must follow Gutter's own page
order. The script handles both, so:

- Always run it on the **original file** the person will open in Gutter.
  Never re-zip, convert, rename entries or "clean up" the archive.
- Never write or edit the `.gut` by hand; use the commands below.

## Setup

```bash
S=<this skill's folder>/scripts/gutter_panels.py
python3 -c "import PIL, numpy" || pip install pillow numpy
```

Use one work folder per comic (`--work`). It holds `panels.json` (the
state, so you can stop and pick up again) and `review/` (images to look at).

## Steps

### 1. Inspect

```bash
python3 $S inspect "/path/to/Comic.cbz" --work work
```

Prints the page count, SHA-256 and reading direction. Direction comes from
ComicInfo.xml (`<Manga>YesAndRightToLeft</Manga>`). If the person says it's
manga, or the pages clearly read right to left, add `--rtl` (or `--ltr` to
force left to right). Tell the person the page count and direction.

### 2. Detect

```bash
python3 $S detect --work work            # all pages, about a second each
python3 $S detect --work work --pages 1-40   # or in chunks for long books
```

Safe to rerun: pages already done are skipped (`--redo` starts them over and
drops your fixes for those pages).

### 3. Review in batches

Skim with contact sheets, six pages per image:

```bash
python3 $S render --work work --sheet --pages 1-12
```

Open each sheet image and look at every page on it. Each panel is outlined
and numbered in reading order; a ruler marks 0 to 1 on both axes. For each
page decide:

- **Right**: every panel boxed, nothing extra, numbers in reading order.
- **Wrong**: render the page alone for a closer look, then fix it (step 4).

```bash
python3 $S render --work work --pages 7    # review/p007.jpg, large, with ruler
```

After a batch, mark the pages you accepted as reviewed (fixing a page marks
it for you):

```bash
python3 $S reviewed --work work 1-6,8-12
```

What counts as a panel, the way Gutter reads them:

- One box per panel, covering its border. Boxes may overlap (insets, panels
  drawn over others).
- Captions, page numbers and balloons floating in the gutter are not panels:
  include them in the nearest panel's box only if they belong to it.
- A splash page, a cover, a page of text or a full-page spread with no
  separate panels: **read whole** (no panels).
- A two-page spread in one image: panels across the whole image, left page
  first (right page first for manga).
- Reading order: rows top to bottom, panels in a row left to right
  (right to left for manga). A tall panel beside a stack is read before the
  stack on its side. When the art makes the order clear in another way,
  follow the art.

### 4. Fix a page

Read coordinates off the ruler. For precise edges, zoom in on part of the page
(x,y,w,h in page fractions); the grid lines are labelled with page positions:

```bash
python3 $S zoom --work work 7 0,0.25,0.5,0.15     # review/zoom-p007.jpg
```

Zoom on a region about half the page wide or less so the labels stay
readable; use `--step 0.005` for a finer grid.

Then replace the page's panels, in reading order, as `x,y,w,h` separated by
`;` (or `--corners` for `x0,y0,x1,y1`):

```bash
python3 $S set --work work 7 "0,0,1,0.31; 0.04,0.31,0.37,0.265; 0.42,0.31,0.555,0.265" --snap
python3 $S set --work work 12 whole        # read the page whole
python3 $S order --work work 9 2,1,3       # boxes are fine, order isn't
```

- `--snap` moves each edge onto the nearest gutter (within 3% of the page),
  which turns a rough box into an exact one. Use it whenever panels have
  gutters around them. Leave it off for panels drawn over each other or
  separated only by a border line, and give exact edges from a zoom instead.
- `--auto-order` sorts the boxes into reading order for you (the same rule
  Gutter uses).

Render the page again and look at it after every fix. Don't move on until
it's right.

### 5. Write and check

```bash
python3 $S status --work work      # what's left to review
python3 $S write --work work -o "Comic.gut"
python3 $S verify "Comic.gut" "/path/to/Comic.cbz"
```

`write` includes every page that has panels, and warns about pages not yet
reviewed. Pages left out of the file are detected by Gutter itself when read.
`verify` must say OK. Give the person the `.gut` file.

## Long comics

- Detect in chunks (`--pages 1-50`, then `51-100`) if time limits are tight;
  `status` shows where you are.
- Review with contact sheets in batches of 6 to 12 pages, and after each
  batch give the person a one-line progress note (for example "Pages 1-24
  checked, 5 fixed").
- `render --sheet --unreviewed` shows only pages not reviewed yet, which is
  handy after a break. Everything is saved in `panels.json` as you go.
- If the person only wants some pages done well, write the file anyway:
  unfixed pages carry the detector's guess, and they can use
  `write --reviewed-only` to leave the rest to Gutter's own detection.

## Telling the person how to use it

In Gutter: open the comic, open the toolbar's overflow menu (**⋮**), choose
**Import Panels…** and pick the `.gut` file (or drag the file onto the reader
window). Turn on panel mode to read frame by frame. Any page
can still be corrected in Gutter's panel editor afterwards. If Gutter says the
file is for a different copy, the comic they opened isn't the exact file the
`.gut` was made from.

## Formats

CBZ/ZIP and CBT/TAR are read directly. CBR and CB7 need `bsdtar`, `7z` or
`unrar` on the machine; if none is there, say so (don't convert the file, as
the result would no longer match). PDF and EPUB comics aren't supported by
this skill.

## File format (for reference)

```json
{"format": "gutter-panels", "version": 1,
 "book": {"name": "Comic.cbz", "size": 1234, "sha256": "…", "pages": 24},
 "pages": {"1": [], "2": [[0.04, 0.03, 0.91, 0.28], …], …}}
```

Pages count from 1; rectangles are `[x, y, w, h]` in fractions of the page
(EXIF rotation applied), four decimals, in reading order; `[]` means read the
page whole.
