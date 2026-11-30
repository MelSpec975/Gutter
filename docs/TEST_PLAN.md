# Gutter manual test plan

This is a hands-on checklist for testing Gutter before a pull request is
merged. Part A covers step 1 of the roadmap (the basic CBZ/CBR reader) and Part C
covers step 2 (PDF, EPUB, spreads, manga mode and progress). Part D covers
step 3 (the library), Part E step 4 (frame-by-frame panel reading) and Part F
the series and folder views. Part B says how to extend the plan as later steps
land.

The automated tests (`ctest`) cover archive reading, page sorting and
navigation logic. This plan covers what they can't: the window, the keyboard,
the mouse, and real files.

**How to record results.** Work through the sections in order. Tick each
check that behaves as described. When one doesn't, write down the check
number, what you saw, and the terminal output, and open an issue (or comment
on the PR). Run Gutter from a terminal so you can see any warnings it prints.

---

## Part A: Step 1, basic reader

### A0. Setup (about 10 minutes)

**0.1 Install the build dependencies.** Use the command for your distro in
the [README](../README.md#building). Also install these, which the plan needs:

| Distro | Extra packages |
| --- | --- |
| Ubuntu / KDE neon | `imagemagick zip p7zip-full qt6-image-formats-plugins kimageformat6-plugins` |
| Fedora | `ImageMagick zip p7zip p7zip-plugins qt6-qtimageformats kf6-kimageformats` |
| Arch | `imagemagick zip 7zip qt6-imageformats kimageformats` |

The image-format plugins are what let Qt decode WebP, AVIF and JPEG XL. If you
can, also install `rar` (non-free; on Arch it's in the AUR) so the script can
build a real RAR file. Without it, use a CBR file you already own for check 2.4.

**0.2 Get the PR branch and build it.**

```sh
git clone https://github.com/MelSpec975/Gutter.git
cd Gutter
git switch step-1-basic-reader        # or: git fetch origin pull/1/head:pr1 && git switch pr1
cmake -B build -G Ninja -DBUILD_TESTING=ON
cmake --build build
```

- [ ] **0.2a** The build finishes with no errors.

**0.3 Run the automated tests.**

```sh
ctest --test-dir build --output-on-failure
```

- [ ] **0.3a** Every test passes.

**0.4 Make the sample comics.**

```sh
tests/manual/make-samples.sh ~/gutter-samples          # add --big for section A8
```

- [ ] **0.4a** The script lists the samples it built, ending in `Done.` (lines
  saying SKIPPED are fine; they just mean a tool is missing.)

Below, `gutter` means `./build/bin/gutter` and `S` means `~/gutter-samples`.

When run from the build folder, Gutter may print `Failed to register with host
portal … App info not found for 'io.github.melspec975.Gutter'`. That's
harmless: it only means the app's desktop file isn't installed (see 9.6).

### A1. Starting and opening

| # | Do this | Expect |
| --- | --- | --- |
| 1.1 | Run `gutter` with no file. | A window titled "Gutter" with a "No comic open" message and an **Open Comic…** button. No errors in the terminal. |
| 1.2 | Click **Open Comic…** and pick `S/01-basic.cbz`. | Page **1** appears. The footer reads `1 / 12`. The window title is `01-basic — Gutter`. |
| 1.3 | Close Gutter. Run `gutter S/01-basic.cbz`. | Opens straight to page 1. |
| 1.4 | Run it from inside the folder: `cd S && /path/to/gutter 01-basic.cbz`. | A relative path works too. |
| 1.5 | Press **Ctrl+O**. | The open dialog appears. Its filter shows comic book types; switching to "All files" shows everything. |
| 1.6 | With a comic open, open `S/02-second-book.cbz`. | Blue page **B1** replaces the old book. Footer `1 / 5`, title updates. Paging shows only B pages (none from book 1). |
| 1.7 | Drag `S/01-basic.cbz` from Dolphin onto the window. | It opens at page 1. |
| 1.8 | Drag `S/19-not-a-comic.txt` onto the window. | The drop is refused (no-entry cursor). Nothing changes. |
| 1.9 | Run `gutter --version` and `gutter --help`. | Prints `gutter 0.1.0` and a usage line mentioning `[file]`. |

### A2. Archive formats

| # | Do this | Expect |
| --- | --- | --- |
| 2.1 | Open `01-basic.cbz`. | 12 pages. |
| 2.2 | Open `12-zip-named-as.cbr` (ZIP data with a CBR name). | Opens with 5 blue pages. Gutter goes by content, not extension. |
| 2.3 | Open `13-real-rar.cbr` if it was built. | 6 purple pages R1 to R6. |
| 2.4 | Open a real CBR you own (RAR4 or RAR5). | Opens, pages in the right order. Note which RAR version if it fails. |
| 2.5 | Open `14-sample.cb7` if it was built. | 4 pages. |
| 2.6 | Open `15-sample.cbt`. | 4 pages. |
| 2.7 | Open `16 Ünïcödé 漫画 & spaces.cbz`, both from the dialog and from the command line (quote the name). | Opens with 2 pages. The title shows the name correctly, with no `?` or boxes. |

### A3. Page order and contents

| # | Do this | Expect |
| --- | --- | --- |
| 3.1 | Open `01-basic.cbz` and step through every page. | Exactly 1, 2, 3 … 12. (The zip stores them shuffled, and a plain sort would put 10 after 1.) |
| 3.2 | Open `06-zero-padding.cbz` and step through. | 1, 2, 3, 10, 11, 100. |
| 3.3 | Open `04-junk-files.cbz`. | Footer `1 / 3`, pages 1, 2, 3. No page for ComicInfo.xml, Thumbs.db, readme.txt, `.hidden.jpg` or anything under `__MACOSX` (that folder holds a `99.jpg` that must not appear). |
| 3.4 | Open `03-image-formats.cbz` and step through. | Every page shows its format name (JPG, PNG, GIF, BMP, WEBP, JPEG caps, plus AVIF/JXL if your ImageMagick could make them). A blank page means the Qt image plugin for that format is missing (see 0.1). |
| 3.5 | Open `18-single-page.cbz`. | One page. Previous and Next are both greyed out. Slider can't move. |

### A4. Page turning

Open `01-basic.cbz` for this section.

| # | Do this | Expect |
| --- | --- | --- |
| 4.1 | Press **Right** five times, then **Left** twice. | Page 4. Footer follows each step. |
| 4.2 | Click the toolbar **Next** and **Previous** arrows. | One page each way. |
| 4.3 | Press **End**, then **Home**. | Page 12, then page 1. |
| 4.4 | On page 1, press **Left** and click **Previous**. | Nothing happens; Previous is greyed out. |
| 4.5 | On page 12, press **Right**. | Nothing happens; Next is greyed out. |
| 4.6 | Click the right third of the page, then the left third. | Next page, then previous page. |
| 4.7 | Click the middle third. | Nothing happens. |
| 4.8 | Drag the footer slider to the far right, then to the middle. | Page jumps to 12, then to about 6. Footer number matches the page shown. |
| 4.9 | Hold **Right** down from page 1. | Pages race forward and stop cleanly on 12. Gutter doesn't freeze. |
| 4.10 | Turn pages quickly with Right. | Each page appears straight away (the next one is pre-loaded). A spinner, if any, shows only briefly. |

### A5. Zoom, fit and scrolling

Open `05-page-shapes.cbz` for this section. Watch the zoom percentage in the
footer.

| # | Do this | Expect |
| --- | --- | --- |
| 5.1 | On page 1 ("Normal"), resize the window. | In the default **Fit Page** mode the whole page always fits and stays centred. |
| 5.2 | Press **W** (Fit Width). | Page fills the width; scroll bar appears if it's taller than the window. |
| 5.3 | Press **H** (Fit Height). | Page fills the height. |
| 5.4 | Press **Ctrl+1** (Actual Size). | Footer shows `100%`. |
| 5.5 | Press **Ctrl+0**. | Back to Fit Page. |
| 5.6 | Open the **Fit** toolbar menu. | It lists the four modes, with a tick on the current one. |
| 5.7 | Press **Ctrl++** several times, then **Ctrl+-**. | Zoom goes up 25% at a time, then down. It stops at 800% (Zoom In greys out) and at 10% (Zoom Out greys out). |
| 5.8 | Hold **Ctrl** and scroll the mouse wheel. | Zooms in and out. Scrolling without Ctrl scrolls the page instead. |
| 5.9 | Zoom in until the page is larger than the window, then drag it with the mouse and use the scroll bars. | You can pan in both directions. |
| 5.10 | Go to page 2 ("Tall", 800×6000) in Fit Width. Press **Space** repeatedly. | It scrolls down the tall page about a screen at a time, and only turns to page 3 once you reach the bottom. |
| 5.11 | On page 3 press **Shift+Space** (also try **Page Up** and **Backspace**). | Back to page 2, and further presses scroll up through it before going to page 1. |
| 5.12 | Turn to any new page while scrolled down. | The new page starts at its top. |
| 5.13 | Look at page 3 ("Double spread") in Fit Page and Fit Height. | Fits sideways; in Fit Height a horizontal scroll bar appears. |
| 5.14 | Look at page 4 ("Tiny") in Fit Page, then Actual Size. | Fit Page blows it up to fill the window (blurry is fine). Actual Size shows it small and centred. |
| 5.15 | Look at page 5 ("Huge", a 16-bit 6000×9000 PNG). | Loads within a couple of seconds and is sharp when zoomed in. No crash, and no "exceeds the current allocation limit" warning in the terminal. |
| 5.16 | Set Fit Width, then turn the page. | The fit mode stays the same on the next page. |

### A6. Full screen

| # | Do this | Expect |
| --- | --- | --- |
| 6.1 | Press **F**. | Window goes full screen, page re-fits. |
| 6.2 | Press **Esc**. | Back to a normal window. |
| 6.3 | Press **F11** twice. | Full screen on, then off. |
| 6.4 | Use the toolbar overflow menu (⋮) → **Full Screen**, and also **Ctrl+Shift+F**. | Both toggle full screen. |
| 6.5 | In full screen, turn pages with keys, clicks and the slider. | Everything works the same. |
| 6.6 | Press **Esc** when *not* in full screen. | Nothing happens. |

### A7. Bad and unusual files

None of these should crash or freeze Gutter. After each one, open
`01-basic.cbz` to check Gutter still works.

| # | Do this | Expect |
| --- | --- | --- |
| 7.1 | Open `07-no-images.cbz`. | A red error bar: "Could not open 07-no-images.cbz: The archive contains no images." |
| 7.2 | Open `08-garbage.cbz`. | A red error bar saying it couldn't be opened. |
| 7.3 | Open `11-empty-file.cbz`. | A red error bar. |
| 7.4 | Open `20-no-permission.cbz`. | A red error bar (permission denied or similar). |
| 7.5 | Run `gutter /no/such/file.cbz`. | Window opens with "The file … does not exist." |
| 7.6 | With `01-basic.cbz` open on page 5, try to open `08-garbage.cbz`. | Error bar appears, but book 1 stays open on page 5 and still works. |
| 7.7 | Close the error bar with its ✕, then open a good comic after a failed one. | The bar goes away, and opening a good comic also clears it. |
| 7.8 | Open `09-truncated.cbz` (half a download). | It opens with the pages that survived. Any page cut off part-way shows "This page couldn't be loaded" instead of a blank. No crash. |
| 7.9 | Open `10-broken-page.cbz` and go to page 3. | Page 3 shows "This page couldn't be loaded". Pages 1, 2, 4 and 5 still work and you can move past 3. No crash. |
| 7.10 | Open `17-password.cbz`. | No crash. Pages show "This page couldn't be loaded". (Password support isn't planned for step 1.) |
| 7.11 | Rename or delete the open comic in Dolphin, then turn pages. | Pages already shown may still appear; others go blank. No crash. Opening another comic works. |

### A8. Performance and memory

Build the big sample first: `tests/manual/make-samples.sh ~/gutter-samples --big`.
Keep System Monitor (or `top -p $(pgrep gutter)`) open.

| # | Do this | Expect |
| --- | --- | --- |
| 8.1 | Open `21-big.cbz` (300 pages, a few hundred MB). | Page 1 appears within a few seconds. Note the time. |
| 8.2 | Press **End**, then **Home**. | Each takes no more than a second or two. |
| 8.3 | Turn 30 pages in a row with **Right**. | Pages keep up; no long stalls. |
| 8.4 | Watch memory while paging through 50+ pages. | Memory levels off; it doesn't climb steadily with every page. Note the peak. |
| 8.5 | Open a different comic, then go back to `21-big.cbz` five times. | Memory doesn't grow each time. |

### A9. Desktop integration and looks

| # | Do this | Expect |
| --- | --- | --- |
| 9.1 | In Plasma, switch between Breeze Light and Breeze Dark (System Settings → Colours). | Gutter follows the theme; no unreadable text. |
| 9.2 | Make the window as small as it goes. | Toolbar actions fold into the overflow menu; nothing overlaps or is cut off. |
| 9.3 | Hover over the toolbar buttons. | Each has a tooltip (Previous Page, Next Page, Zoom In, Zoom Out). |
| 9.4 | Run with `QT_SCALE_FACTOR=2 gutter S/01-basic.cbz` (or on a HiDPI screen). | UI is scaled; pages are sharp. |
| 9.5 | Run once on Wayland and once on X11 (pick "Plasma (X11)" at login) if you can. | Works on both, including full screen. |
| 9.6 | Optional: `cmake --install build --prefix ~/.local`, then search for Gutter in the app launcher. | It appears with the Gutter icon (a speech bubble split into four coloured panels) and starts. |
| 9.7 | Start Gutter straight from the build folder (`build/bin/gutter`) and look at the taskbar and the Alt+Tab switcher. | The window shows the Gutter icon, not a generic one, both installed and uninstalled. |

### A10. Sign-off

- [ ] All of A0 to A9 done, with any failures written up.
- [ ] Tested on: distro and version, Plasma version, Qt version (`qtpaths6 --qt-version`), Wayland or X11.

---

## Part C: Step 2, formats and reading modes

Re-run A3, A4, A7 and A8 first, since step 2 reworked how pages load and how
they are laid out. Rebuild the samples so you have files 22 to 28. Start each
section with two-page mode off unless it says otherwise (toolbar **Two Pages**
button, or **D**). Gutter remembers your page in every book, so a book may
reopen where you left it; press **Home** first if a check starts on page 1.

### C1. PDF

| # | Do this | Expect |
| --- | --- | --- |
| C1.1 | Open `24-sample.pdf`. | Footer `1 / 5`, page reads "PDF 1". |
| C1.2 | Step through to page 4. | Page 4 is landscape and fits the window. |
| C1.3 | On page 1, zoom in to about 300% (Ctrl++), wait a moment. | The view stays centred on what you were looking at. Edges of the text are sharp, not blurry or blocky, once you stop zooming. |
| C1.4 | Open a real text PDF you have (a manual or paper) and zoom to 200%. | Text is crisp at every zoom level. |
| C1.5 | Open a PDF with 500+ pages if you have one. | Opens in a few seconds; dragging the slider to the end shows the last page. |
| C1.6 | Open `28-damaged.pdf`. | Red message saying the PDF is damaged. The previous book stays open. |
| C1.7 | Open a password-protected PDF if you have one. | Red message saying password-protected PDFs aren't supported yet. |

### C2. EPUB

| # | Do this | Expect |
| --- | --- | --- |
| C2.1 | Open `25-comic.epub` and step through. | `1 / 4`, pages EPUB 1, 2, 3, 4 in that order (the image files are named backwards, so this proves the book's own order is used). |
| C2.2 | Open `26-novel.epub`. | Red message: a text book rather than a comic, suggesting a book reader. |
| C2.3 | Open `27-drm.epub`. | Red message: protected by DRM. |
| C2.4 | Open a real comic or manga EPUB you own (DRM-free). | Pages appear in order; a manga EPUB opens right to left. |

### C3. Two-page spreads

Open `22-spreads.cbz` and turn on **Two Pages** (D).

| # | Do this | Expect |
| --- | --- | --- |
| C3.1 | Look at the first screen. | Page 1 (the cover) alone. Footer `1 / 8`. |
| C3.2 | Press **Right** repeatedly. | 2–3 side by side, then 4 alone, then "5 (double)" alone, then 6–7, then 8 alone. Footer shows `2–3 / 8` and so on. |
| C3.3 | Press **Left** back to the start. | The same screens in reverse. |
| C3.4 | Drag the slider to page 3. | Shows 2–3 (a page always appears with its partner). |
| C3.5 | While on 6–7, turn Two Pages off. | Shows page 6 alone. Turn it back on: 6–7. |
| C3.6 | Quit and restart Gutter with any book. | Two Pages is still on. |
| C3.7 | Zoom and fit (W, H, Ctrl+0) with a spread showing. | Both pages zoom together as one picture. |

### C4. Manga right to left

| # | Do this | Expect |
| --- | --- | --- |
| C4.1 | Open `23-manga-rtl.cbz`. | Opens right to left without you doing anything (its ComicInfo.xml says so). The **Right to Left** button is on and the slider handle starts at the right. |
| C4.2 | With Two Pages on, press **Left**. | Moves forward: M2 on the right, M3 on the left. |
| C4.3 | Press **Right**, then click the left third of the page. | Back to M1, then forward again. |
| C4.4 | Turn Right to Left off (M), then reopen the book. | It stays off for this book. Other books are unaffected. |
| C4.5 | Turn Right to Left on for `01-basic.cbz`, open another book, then reopen `01-basic.cbz`. | It's still right to left. |

### C5. Reading progress

| # | Do this | Expect |
| --- | --- | --- |
| C5.1 | Open `01-basic.cbz`, go to page 7, open `02-second-book.cbz`, go to B3. | — |
| C5.2 | Reopen `01-basic.cbz`. | Page 7. |
| C5.3 | Quit Gutter, start it with `02-second-book.cbz`. | B3. |
| C5.4 | Go to page 12 of `01-basic.cbz`, quit, replace the file with `18-single-page.cbz` (same name), reopen. | Opens on its only page, with no error. |
| C5.5 | Look at `~/.local/share/gutter/progress.ini`. | One section per book, with its path and page. |

---

## Part D: Step 3, library

Gutter now starts on the library instead of an empty reader. Re-run A1 and C5
first, since opening books and saving progress changed. Rebuild the samples so
you have the `29-library` folder (15 books, in `Saga`, `Paper Girls/2016`,
`New this week` and `One-shots`, plus a `readme.txt` that should be ignored).

Since Part F, the library groups series into one card by default. For the
checks in this part, click **Books** at the left of the library toolbar so
every book shows on its own.

To start from an empty library, quit Gutter and delete
`~/.local/share/gutter/library.json`.

### D1. Adding folders

| # | Do this | Expect |
| --- | --- | --- |
| D1.1 | Start Gutter with an empty library. | "Your library is empty" with an **Add Folder…** button. |
| D1.2 | Click **Add Folder…** and choose `gutter-samples/29-library`. | A spinner and "Scanning folders…" in the footer, then a grid of 15 books and "15 books". `readme.txt` doesn't appear. |
| D1.3 | Quit and restart Gutter. | The grid appears straight away, with the same 15 books. |
| D1.4 | Open the toolbar menu (⋮) and choose **Library Folders…**. | One folder listed. |
| D1.5 | Add `gutter-samples/29-library/Saga` as a folder too. | Still 15 books, and still one folder in the list (it's already inside the first). |
| D1.6 | In **Library Folders…**, remove the folder. | The grid empties and the "Your library is empty" message comes back. The files on disk are untouched. Add the folder again before carrying on. |
| D1.7 | Add a large folder of your own comics. | The grid fills in while scanning. Gutter stays responsive. Note how long the first scan takes, then press **F5** and note how long the rescan takes (it should be much quicker). |

### D2. The grid and book details

| # | Do this | Expect |
| --- | --- | --- |
| D2.1 | Look at the Saga books. | Titled "Saga #1", "Saga #2", "Saga #3", "Saga #10", "Saga #11" and "Saga Annual 1", in that order, with "Chapter 1" and so on underneath. The files are called `issue-1.cbz` and so on, so these names come from ComicInfo.xml. |
| D2.2 | Look at the Paper Girls books. | "Paper Girls #1", "#2", "#3", taken from the file names (`Paper Girls 001 (2016) (Digital).cbz`). |
| D2.3 | Look at `08-garbage`. | A blank cover with "Can't be opened" in red. |
| D2.4 | Look at the covers. | Each book shows its first page (Saga 1, PG 1, PDF 1, EPUB 1, M1, Maus). |
| D2.5 | Make the window wider and narrower. | The number of columns changes and the covers grow to fill each row. |
| D2.6 | In your own large library, scroll quickly to the bottom. | Covers fill in as you go without the scrolling stuttering. Scroll back up: covers seen before appear immediately. |
| D2.7 | Click in the search box, press **Down**, then use the arrow keys. | A highlighted book moves with the arrows. **Enter** opens it. |

### D3. Opening books and coming back

| # | Do this | Expect |
| --- | --- | --- |
| D3.1 | Click "Maus". | The reader opens on page 1. The window title says "Maus — Gutter". |
| D3.2 | Press **Esc**. | Back to the library, scrolled where you left it. |
| D3.3 | Open "Saga #2", click the back arrow at the top of the toolbar, then open "Maus". Then do the same with **Alt+Left**. | Each time the library comes back, and the next book opens in the reader. Arrow keys pressed in the library don't turn the hidden book's pages. |
| D3.4 | Press **F** for full screen, then **Esc** twice. | The first Esc leaves full screen, the second goes back to the library. |
| D3.5 | Click `08-garbage`. | A red message at the top of the library: could not open, unrecognised format. The reader doesn't open. Close the message with its ✕. |
| D3.6 | Press **Ctrl+O** in the library and open `01-basic.cbz` (not in the library). | It opens in the reader as before. |
| D3.7 | Start Gutter from a terminal with `gutter gutter-samples/01-basic.cbz`. | It opens straight into the reader. **Esc** shows the library. |
| D3.8 | Drop a comic file on the library window. | It opens in the reader. |

### D4. Read and unread

| # | Do this | Expect |
| --- | --- | --- |
| D4.1 | Note that titles of books you haven't started are in bold. Open "Saga #1", go to page 2, press **Esc**. | A thin progress bar under the cover and "Page 2 of 3" underneath. The title is no longer bold. |
| D4.2 | Open "Saga #1" again. | It opens on page 2. |
| D4.3 | Press **End**, then **Esc**. | The cover is faded with a ✓ badge: the book is marked read. |
| D4.4 | Right-click "Saga #2" and choose **Mark as Read**. | Faded with a ✓. |
| D4.5 | Right-click "Saga #1" and choose **Mark as Unread**. | Bold again, no badge, no progress bar. Opening it starts at page 1. |
| D4.6 | Quit and restart. | Every book shows the same state as before. |
| D4.7 | Right-click a book and choose **Show in Folder**. | Your file manager opens the folder the book is in. |

### D5. Search, filter and sort

| # | Do this | Expect |
| --- | --- | --- |
| D5.1 | Press **Ctrl+F** and type `saga`. | Only the 6 Saga books. The footer says "5 of 15 books". |
| D5.2 | Type `saga annual` instead. | Only "Saga Annual 1". |
| D5.3 | Type `writer` instead. | The Saga books (their ComicInfo.xml has "Sample Writer"). |
| D5.4 | Type `zzz`. | "No books match" with a **Show All Books** button. Click it: everything comes back and the search box is cleared. |
| D5.5 | Choose **Unread**, then **In progress**, then **Read** in the first drop-down. | Only the matching books each time (use the states you set in D4). |
| D5.6 | Choose **Title** in the sort drop-down. | Books in alphabetical order by title, with numbers in natural order (#2 before #10). |
| D5.7 | Choose **Recently read**. | The books you opened last come first, newest first; books never opened come after. |
| D5.8 | Choose **Recently added**, then quit and restart. | The sort and filter you chose are still selected. |

### D6. Keeping up with changes

| # | Do this | Expect |
| --- | --- | --- |
| D6.1 | With Gutter open, copy `01-basic.cbz` into `29-library/One-shots`. | Within about 2 seconds the book appears in the grid. |
| D6.2 | Rename it to `Basic.cbz` in your file manager. | The grid updates to the new name. |
| D6.3 | Delete it. | It disappears from the grid. |
| D6.4 | Quit Gutter, add a comic to the folder, start Gutter. | The new book appears after a moment. |
| D6.5 | Add a folder on a USB stick, quit, unplug the stick, start Gutter. | That folder's books are still listed (they come back when the stick is plugged in and you press **F5**). |
| D6.6 | Look at `~/.local/share/gutter/library.json` and `~/.cache/gutter/covers/`. | The library file lists your folders and books; the cache folder holds one small JPEG per cover. Delete the covers folder and restart: the covers are made again. |

---

## Part E: Step 4, frame-by-frame panel reading

Rebuild the samples so you have `30-panels.cbz` and `31-panels-manga.cbz`.
Every panel in them carries its number in the expected reading order, so a
wrong order is easy to spot. Turn panel mode on with the toolbar **Panels**
button or **P**.

### E1. Reading panel by panel

Open `30-panels.cbz`, press **Home**, then turn panel mode on.

| # | Do this | Expect |
| --- | --- | --- |
| E1.1 | Look at the screen. | Panel 1 fills the window. The rest of the page is faded out. The footer says "Panel 1 of 6". |
| E1.2 | Press **Right** five times. | Panels 2 to 6 in order. Each move glides and zooms smoothly to the next panel rather than jumping. |
| E1.3 | Press **Right** again. | Page 2 opens on its tall panel 1, then panels 2 and 3 on the right. |
| E1.4 | Press **Left** from panel 1 of page 2. | Back to panel 6 of page 1 (the last panel, not the first). |
| E1.5 | Go on to page 3 (two panels with a speech balloon across the gap). | Two panels, not one: the balloon doesn't join them. |
| E1.6 | Page 4 (black gaps between panels). | Four panels, in order. |
| E1.7 | Page 5 (a single splash panel). | The whole page is shown and the footer says "Whole page". **Right** goes straight on to page 6. |
| E1.8 | Page 6 (white panels on cream paper). | Five panels, in order. |
| E1.9 | Page 7 (panels drawn over each other, with no gaps). | Four panels, in order. Each zoom shows the whole of its panel, including the parts hidden under the panels on top. |
| E1.10 | On any panel, press **Z**. | The whole page, with nothing faded. Press **Z** or **Right** again: back to the same panel. |
| E1.11 | Click the right third of the window, then the left third. | Next panel, then previous panel. **Space** and **Page Down** also go to the next panel. |
| E1.12 | Make the window much smaller and much larger, and try full screen. | The panel always fits the window, with a small margin. |
| E1.13 | Turn panel mode off (**P**). | The normal page view comes back, with two-page spreads if those were on. **Fit** and zoom work again. |
| E1.14 | Quit and restart with panel mode on. | Panel mode is still on. |

### E2. Manga

| # | Do this | Expect |
| --- | --- | --- |
| E2.1 | Open `31-panels-manga.cbz` with panel mode on. | Right to left is on. Panel 1 (the wide one) first. |
| E2.2 | Press **Left** repeatedly. | Panels 1 to 6 in number order: within each row, right to left. Then page 2: the tall panel on the right first. |
| E2.3 | Turn Right to Left off (**M**) on page 1. | The order switches to left to right within each row. |

### E3. Fixing panels by hand

Open `30-panels.cbz` at page 6 with panel mode on.

| # | Do this | Expect |
| --- | --- | --- |
| E3.1 | Press **E** (or the **Edit Panels** button). | The whole page with every panel outlined and numbered, and an editing bar above it. |
| E3.2 | Click panel 2, press **Delete**. | It disappears and the others are renumbered 1 to 4. |
| E3.3 | Press **Ctrl+Z**. | Panel 2 is back. |
| E3.4 | Drag panel 3 a little to the right, then drag one of its corners. | It moves, then resizes, following the mouse. |
| E3.5 | Select panel 4 and press **[** (or **Earlier**). | It becomes panel 3, and the old 3 becomes 4. |
| E3.6 | Delete every panel, then drag out a new rectangle on the page. | A new panel 1 appears where you dragged. Tiny drags (a click) don't add anything. |
| E3.7 | Press **Esc** (or **Done**), then step through the page. | Your panels, in your order. |
| E3.8 | Quit, restart and go back to page 6. | Your panels are still there. |
| E3.9 | Press **E**, then **Detect Again**. | The detected panels come back. **Ctrl+Z** brings your version back again. |
| E3.10 | While editing, press **Left**. | The previous page, still in editing mode. |

### E4. Your own comics

Panel detection is what most needs real-world testing. Try a range of your
own books: classic superhero grids, European albums, newspaper strips,
manga, borderless art, pages with panels that overlap, and scanned pages.

| # | Do this | Expect |
| --- | --- | --- |
| E4.1 | Read 10 pages of each book in panel mode. | Write down pages where panels are missed, merged, split wrongly or read in the wrong order. Save those pages as images with `tests/manual/extract-page.sh book.cbz 12` and send them with the bug report. `build/bin/paneldebug page.jpg` draws what the detector finds on a page. |
| E4.2 | Open a 200-page book and go straight to the middle in panel mode. | The page appears at once, shown whole for a moment ("Finding panels…"), then zooms to the first panel. Turning on through the book doesn't stutter: the next pages are analysed in advance. |
| E4.3 | Close the book and open it again. | Panels on pages you've seen appear immediately. |
| E4.4 | Look in `~/.cache/gutter/panels/` and `~/.local/share/gutter/panels/`. | One file per book you've read in panel mode, and one per book you've corrected. Deleting the cache folder just means panels are found again. |
| E4.5 | Open a PDF in panel mode and zoom into a small panel. | Text stays sharp once the zoom settles. |

### E5. Sharing panel fixes (.gut files)

Open `30-panels.cbz` with panel mode on, and correct the panels on page 6
(E3 leaves it that way).

| # | Do this | Expect |
| --- | --- | --- |
| E5.1 | Open the toolbar's overflow menu (**⋮**). | **Export Panels…** and **Import Panels…**. Export is greyed out in a book with no corrections. |
| E5.2 | Choose **Export Panels…**. | A save dialog suggesting `30-panels.gut` next to the comic. Save it: "Saved panels for 1 page." appears at the bottom and fades after a few seconds. |
| E5.3 | Copy `30-panels.cbz` to another folder under another name, open the copy, and choose **Import Panels…** with the `.gut` file. The file dialog opens in the folder of the open comic. | "Imported panels for 1 page." Page 6 has your corrected panels. |
| E5.4 | On the copy, press **E** on page 6 and **Ctrl+Z**. | The import is undone for that page. |
| E5.5 | Open a different comic and import the same `.gut` file. | A warning that the file was made for a different copy of `30-panels.cbz`, with an **Import Anyway** button. Pressing it imports the panels. |
| E5.6 | Drag the `.gut` file from your file manager onto the reader window. | Imported, as in E5.3. |
| E5.7 | Import a file that isn't a panel file (rename any text file to `.gut`). | "… is not a Gutter panel file." Nothing changes. |

---

## Part F: Series and folder views

The library can show a series as one card and browse by folder. Rebuild the
samples first: `29-library` now has a `New this week` folder holding
"Saga #11", so Saga is split across two folders. Start with **All books**
and **Series** chosen in the two drop-downs, and nothing marked read (right-click
any read book and choose **Mark as Unread**).

### F1. Series view

| # | Do this | Expect |
| --- | --- | --- |
| F1.1 | Click **Series** at the left of the library toolbar. | Saga is one card, drawn as a small stack of covers with "6" in its corner badge and "6 issues" underneath. Paper Girls is one card with 3. Maus, the PDF, the EPUB, the manga sample and the two broken files are plain books. The footer still says "15 books". |
| F1.2 | Click the Saga card. | The toolbar title changes to "Saga", a back arrow appears to its left, and the 6 issues show in order: #1, #2, #3, #10, #11, Annual 1. "Saga #11" is there even though it's in `New this week`. The footer says "6 books here". |
| F1.3 | Press **Backspace**. Open Saga again and press **Alt+Left**. Open it again and click the back arrow at the top left. If your mouse has a back button, try that too. | Each time you're back at the top-level grid. |
| F1.4 | Open Saga, use the arrow keys and press **Enter** on "Saga #2". Press **Esc**. | The issue opens in the reader. Esc brings you back inside Saga, not to the top. |
| F1.5 | Read "Saga #1" to the end (press **End**), press **Esc**, then **Back**. | The Saga card now shows the Saga 2 cover, a progress bar a sixth of the way along, and "1 of 6 read". |
| F1.6 | Right-click the Saga card and choose **Read Next Issue**. | "Saga #2" opens straight away. |
| F1.7 | Right-click the Saga card and choose **Mark Series as Read**. | The card fades with a ✓ and its cover goes back to Saga 1. Open it: every issue is marked read. Right-click the card and choose **Mark Series as Unread** to undo. |
| F1.8 | Right-click the Saga card and choose **Show in Folder**. | Your file manager opens the folder of the next issue to read. |
| F1.9 | In your own library, find series named with volumes and titles, such as `Y - THE LAST MAN - VOLUME 01 - UNMANNED (2003).cbr` or `theboys_vol1_thenameofthegame.cbz`. | Each is one series card ("Y - THE LAST MAN", "theboys"). Inside, the books read "Y - THE LAST MAN Vol. 1" and so on, in volume order (Vol. 2 before Vol. 10), with the title ("UNMANNED") underneath. This works straight after updating Gutter, without pressing F5. |

### F2. Search, filter and sort with series

| # | Do this | Expect |
| --- | --- | --- |
| F2.1 | Type `saga` in the search box. | Just the Saga card, still saying "6 issues". The footer says "6 of 15 books". |
| F2.2 | Type `saga annual` instead. | Not a series card: the "Saga Annual 1" book on its own, since it's the only match. Clear the search. |
| F2.3 | Mark "Saga #1" as read, choose **Unread** in the first drop-down, and open Saga. | Only the 5 unread issues are inside. Go back and choose **All books** again. |
| F2.4 | Open "Paper Girls #2" for a moment, then choose **Recently read** in the sort drop-down. | The Paper Girls card comes first, since it holds the book you opened last. |
| F2.5 | Choose **Series** sorting again. Quit and restart Gutter. | The library comes back in the Series view. |

### F3. Books view

| # | Do this | Expect |
| --- | --- | --- |
| F3.1 | Click **Books**. | Every book on its own, as in Part D. No back arrow. |
| F3.2 | Open Saga in the Series view, then click **Books**. | The flat grid of all 15 books, not just Saga's. |

### F4. Folders view

| # | Do this | Expect |
| --- | --- | --- |
| F4.1 | Click **Folders**. | Four folder cards in name order: New this week (1 book), One-shots (6 books), Paper Girls (3 books), Saga (5 books). Each has a folder badge with its book count and shows its first book's cover; One-shots shows a working cover, not the broken file's blank one. No back arrow: with one library folder, its contents are the top. |
| F4.2 | Click **Paper Girls**. | The title is "Paper Girls" and there's one folder card, "2016". Click it: one Paper Girls series card. Click that: the three issues. |
| F4.3 | Press **Backspace** three times. | Back out of the series, then up to Paper Girls, then to the top. A fourth press does nothing. |
| F4.4 | Click **Saga**. | One Saga series card with 5 issues: inside a folder, a series only gathers that folder's issues, so #11 isn't here. |
| F4.5 | Type `maus` in the search box. | Only the One-shots folder, with 1 book. Clear the search. |
| F4.6 | Add a second library folder (for example `gutter-samples` itself, or a folder of your own comics) and go to the top of the Folders view. | One card for each library folder. Click one to browse it. Remove the extra folder afterwards. |
| F4.7 | Right-click a folder card and choose **Open in File Manager**. | Your file manager opens that folder. |
| F4.8 | Make the window narrow. | The Series / Books / Folders buttons shrink to icons with tooltips. |

### F5. Keeping up

| # | Do this | Expect |
| --- | --- | --- |
| F5.1 | In the Series view, scroll down a little in your own large library, then copy a comic into one of its folders. | It appears without the grid jumping back to the top. |
| F5.2 | Open Saga, then delete `New this week/Saga 011.cbz` in your file manager. | "Saga #11" disappears from the open series. Rebuild the samples afterwards to get it back. |
| F5.3 | Open the Paper Girls folder in the Folders view, then remove the library folder in **Library Folders…**. | The view goes back to an empty library without errors. Add the folder again. |

## Part G: Installing on Arch Linux

Gutter can be installed as a real Arch package, built by `makepkg` from
`packaging/arch/PKGBUILD`. Do this on your Arch machine, not in the build
folder you use for development.

| # | Do this | Expect |
| --- | --- | --- |
| G1 | `sudo pacman -S --needed base-devel git`, then copy `packaging/arch/PKGBUILD` into an empty folder and run `makepkg -si` there. | makepkg clones Gutter from GitHub, builds it, runs the tests (all pass) and asks to install `gutter-git`. Say yes. |
| G2 | `pacman -Qi gutter-git` | Version like `0.1.0.r33.gabc1234`, and the dependencies listed. |
| G3 | `pacman -Ql gutter-git` | Exactly four files: `/usr/bin/gutter`, the `.desktop` file, the metainfo `.xml` and the `.svg` icon. |
| G4 | Open the application launcher and type `comic` or `Gutter`. | Gutter appears with its icon, under **Graphics**. It starts on the library. |
| G5 | Right-click a `.cbz` in Dolphin and choose **Open With**. | Gutter is listed, with its icon. Choosing it opens the comic. |
| G6 | With Gutter open, look at the task bar. Then run `gutter --version`. | The task bar shows Gutter's icon, not a generic one. It prints `gutter 0.1.0`. |
| G7 | Run `appstreamcli get io.github.melspec975.Gutter`. | Shows Gutter's summary, "Read comics panel by panel", read from the installed metainfo file. (Discover may also list it, under Installed, once its cache refreshes.) |
| G8 | `sudo pacman -R gutter-git` | Gutter is gone from the launcher. Your library and progress in `~/.local/share/gutter` are kept. |

---

## Part B: Extending the plan for later steps

Add a new section to Part A's pattern for each roadmap step: a short setup,
then numbered checks with an expected result each. Add any new sample files to
`tests/manual/make-samples.sh` so everyone tests with the same files. Re-run
A3, A4, A7 and A8 on every step, since later work touches the same code.

### Step 2: more formats and reading modes

Now covered by Part C. The original notes are kept here for anything Part C
doesn't cover yet.

- **PDF:** a text-only PDF, a scanned image PDF, a mixed-size PDF, a large
  (500+ page) PDF, a password-protected PDF, a damaged PDF. Check sharpness
  when zoomed, since PDFs should re-render at the zoom level instead of
  stretching.
- **EPUB:** a fixed-layout comic EPUB, a reflowable text EPUB (decide and test
  what Gutter does with it), an EPUB with a missing image, and a DRM-protected
  EPUB (must fail with a clear message).
- **Two-page spreads:** odd and even page counts, the cover shown alone, a page
  that is already a double spread (should be shown alone), turning pages two
  at a time, and the page counter showing "4–5 / 24".
- **Manga right-to-left:** arrow keys and click zones swap, the slider runs
  right to left, and spreads put the earlier page on the right. Check that
  the setting is remembered per book.
- **Reading progress:** close on page 17 and reopen (lands on 17); progress
  survives a restart; a book that was edited or replaced since doesn't jump to
  a page that no longer exists; two books keep separate progress.

### Step 3: library

- Add a folder with nested sub-folders; add a folder of 1,000+ comics and time
  the first scan and a re-scan.
- Add, delete, rename and move files while Gutter is running and while it is
  closed; the library should catch up.
- ComicInfo.xml: series, issue number, title, writer; missing or malformed
  XML; issue numbers like `1`, `1.5`, `10`, `Annual 1` sorting correctly.
- Cover grid: covers load lazily while scrolling, odd-shaped covers, a
  network or removable drive that goes away.
- Read/unread: marking by hand, marking automatically at the last page, and
  surviving a restart.

### Step 4: frame-by-frame panel reading

Collect a reference set of 20 to 30 real pages covering classic grids,
borderless art, panels that overlap, splash pages, wide spreads, manga, and
webtoon strips. For each page, write down the expected panels and their reading
order.

- **Detection:** for each reference page, count panels found against expected
  and note any wrong order (left-to-right vs right-to-left books).
- **Navigation:** next and previous panel, crossing to the next page at the
  last panel, the zoom animation is smooth, and a key to show the whole page.
- **Manual correction:** add, delete, resize and re-order panels; undo; the fix
  survives a restart.
- **Sharing:** a `.gut` export imports on another copy of the same file (other
  name, other folder, other computer) and is refused, with an override, on a
  different file.
- **Cache:** the second open of a book is instant; the cache is cleared or
  redone when the file changes; deleting the cache folder doesn't break
  anything.
- **Performance:** detection on a 200-page book doesn't block reading, and
  memory stays level.
