# Gutter

A comic book reader for the KDE desktop, built with Qt 6 and Kirigami.

Gutter is named after the space between comic panels. Its standout feature is
frame-by-frame reading: it finds the panels on each page and moves through
them one at a time, the way Kindle's Panel View does, but for your own comic
files.

> **Status:** early development. All four steps of the [roadmap](#roadmap)
> are in place: comic archives, PDFs and EPUBs, a library, and panel-by-panel
> reading. See the [roadmap](#roadmap) for what's coming.

## Features

- **Panel-by-panel reading:** press **P** and Gutter zooms to each panel in
  turn, gliding from one to the next and fading out the rest of the page.
  Panels are found automatically (in manga order for right-to-left books),
  a page or two ahead of you, and remembered so each book is only analysed
  once. When it gets a page wrong, press **E** to fix the panels by hand:
  add, delete, move, resize and reorder them, with undo
- **Shareable panel fixes:** export the panels you've corrected as a `.gut`
  file and send it to someone with the same comic. They import it from the
  menu (or drop it on the window) and get your fixes. The file is matched to
  the comic by its contents, so names and folders don't matter. A
  [Claude skill](skills/README.md) can also make a `.gut` file for a whole
  comic, checking every page by eye
- A library of your comic folders, shown as a grid of covers. Gutter scans
  sub-folders too and notices new, changed and removed files while it runs
- Series, issue number, title and writer read from ComicInfo.xml, PDF and
  EPUB details, or the file name (`Paper Girls 001 (2016).cbz`), with issues
  in the right order (`1`, `1.5`, `2`, `10`, `Annual 1`)
- Search by title, series, writer or file name; show unread, in-progress or
  read books; sort by series, title, recently read or recently added
- Three ways to see the library: **Series** gathers the issues of each series
  into one card showing the next issue to read and how many you've read;
  **Books** shows every book on its own; **Folders** browses your folders
- Books are marked read when you reach the last page, and can be marked read
  or unread by hand
- Opens CBZ, CBR, CB7 and CBT archives (anything libarchive can read)
- Opens PDFs, re-rendering pages at your zoom level so they stay sharp
- Opens comic and manga EPUBs (one picture per page); text EPUBs and
  DRM-protected books are refused with a clear message
- Pages sorted in natural order, so `page2` comes before `page10`
- Two-page spreads like an open book: the cover and double-page images are
  shown alone
- Manga mode (right to left), switched on automatically when the book's
  ComicInfo.xml or EPUB says so, and remembered per book
- Reopens every book on the page you left it
- Fit page, fit width, fit height and free zoom (Ctrl + scroll wheel)
- Next page is decoded in the background so page turns are instant
- Open from the toolbar, the command line, or by dropping a file on the window

### Keyboard shortcuts

| Key | Action |
| --- | --- |
| Right / Left | Next / previous page (swapped in manga mode) |
| Space / Page Down | Scroll down, then turn to the next page |
| Shift+Space / Page Up | Scroll up, then turn to the previous page |
| Home / End | First / last page |
| Ctrl+0 / W / H | Fit page / fit width / fit height |
| Ctrl+1 | Actual size |
| Ctrl++ / Ctrl+- | Zoom in / out |
| F or F11 | Toggle full screen (Esc leaves it) |
| D | Two-page spreads on / off |
| M | Right-to-left (manga) on / off |
| Ctrl+O | Open a comic |
| P | Panel-by-panel reading on / off |
| Esc | Back to the library (leaves full screen first) |

In panel mode, the page-turning keys and clicks move between panels, and:

| Key | Action |
| --- | --- |
| Z | Show the whole page / back to the panel |
| E | Edit this page's panels |
| Delete | Delete the selected panel (while editing) |
| [ / ] | Read the selected panel earlier / later (while editing) |
| Ctrl+Z | Undo a panel change |

In the library:

| Key | Action |
| --- | --- |
| Ctrl+F | Search |
| F5 | Look for new, changed and removed books |
| Arrow keys, Enter | Pick a book and open it, or open a series or folder |
| Backspace, Alt+Left | Back out of a series or folder |
| Ctrl+O | Open a comic that isn't in the library |

You can also click the left or right third of the page to turn it.

Gutter keeps your place in each book in `~/.local/share/gutter/progress.ini`,
the library in `~/.local/share/gutter/library.json`, panels you've corrected in
`~/.local/share/gutter/panels/`, cover thumbnails and detected panels in
`~/.cache/gutter/`, and its settings in `~/.config/gutter/gutter.ini`.

## Roadmap

1. **Basic reader** for CBZ/CBR with zoom and fit modes ✅
2. **More formats and reading modes:** PDF, EPUB, two-page spreads, manga
   right-to-left mode, and remembering your place in each book ✅
3. **Library:** scan folders, cover grid, series and issue metadata from
   ComicInfo.xml, read/unread tracking ✅
4. **Frame-by-frame reading:** automatic panel detection, smooth panel-to-panel
   navigation, manual correction, and cached results per book ✅

## Installing

### Arch Linux

Gutter has a `PKGBUILD` that builds and installs it as a normal Arch package,
with its launcher entry, icon and Discover listing:

```sh
sudo pacman -S --needed base-devel git
git clone https://github.com/MelSpec975/Gutter.git
cd Gutter/packaging/arch
makepkg -si
```

To update to the newest code later, run `makepkg -si` again in the same
folder. To remove Gutter, run `sudo pacman -R gutter-git`.

### Other distributions

For now, build it from source as described below, then install it with
`sudo cmake --install build`.

## Building

You need CMake 3.20+, a C++20 compiler, Qt 6.6+, KDE Frameworks 6
(Kirigami, KI18n, KCoreAddons), Extra CMake Modules, libarchive and
Poppler's Qt 6 bindings.

On Ubuntu 25.04 or newer, or KDE neon:

```sh
sudo apt install cmake g++ ninja-build extra-cmake-modules \
    qt6-base-dev qt6-declarative-dev libkirigami-dev libkf6i18n-dev \
    libkf6coreaddons-dev libarchive-dev libpoppler-qt6-dev \
    qml6-module-org-kde-kirigami \
    qml6-module-qtquick-dialogs qml6-module-qtquick-layouts
```

On Fedora:

```sh
sudo dnf install cmake gcc-c++ ninja-build extra-cmake-modules \
    qt6-qtbase-devel qt6-qtdeclarative-devel kf6-kirigami-devel \
    kf6-ki18n-devel kf6-kcoreaddons-devel libarchive-devel poppler-qt6-devel
```

On Arch:

```sh
sudo pacman -S cmake ninja extra-cmake-modules qt6-base qt6-declarative \
    kirigami ki18n kcoreaddons libarchive poppler-qt6 qqc2-desktop-style
```

Then build, test and run:

```sh
cmake -B build -G Ninja -DCMAKE_INSTALL_PREFIX=/usr
cmake --build build
ctest --test-dir build --output-on-failure
./build/bin/gutter path/to/comic.cbz
```

## Contributing

Bug reports and pull requests are welcome on
[GitHub](https://github.com/MelSpec975/Gutter/issues).

## License

Gutter is free software, released under the
[GNU General Public License v3.0 or later](LICENSE).
