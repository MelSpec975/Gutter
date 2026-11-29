# Gutter

A comic book reader for the KDE desktop, built with Qt 6 and Kirigami.

Gutter is named after the space between comic panels. Its long-term goal is
frame-by-frame reading: detecting the panels on each page and moving through
them one at a time, the way Kindle's Panel View does, but for your own CBZ and
CBR files.

> **Status:** early development. Gutter reads comic archives, PDFs and comic
> EPUBs and keeps them in a library today. See the [roadmap](#roadmap) for what's coming.

## Features

- A library of your comic folders, shown as a grid of covers. Gutter scans
  sub-folders too and notices new, changed and removed files while it runs
- Series, issue number, title and writer read from ComicInfo.xml, PDF and
  EPUB details, or the file name (`Paper Girls 001 (2016).cbz`), with issues
  in the right order (`1`, `1.5`, `2`, `10`, `Annual 1`)
- Search by title, series, writer or file name; show unread, in-progress or
  read books; sort by series, title, recently read or recently added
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
| Esc | Back to the library (leaves full screen first) |

In the library:

| Key | Action |
| --- | --- |
| Ctrl+F | Search |
| F5 | Look for new, changed and removed books |
| Arrow keys, Enter | Pick a book and open it |
| Ctrl+O | Open a comic that isn't in the library |

You can also click the left or right third of the page to turn it.

Gutter keeps your place in each book in `~/.local/share/gutter/progress.ini`,
the library in `~/.local/share/gutter/library.json`, cover thumbnails in
`~/.cache/gutter/covers/`, and its settings in `~/.config/gutter/gutter.ini`.

## Roadmap

1. **Basic reader** for CBZ/CBR with zoom and fit modes ✅
2. **More formats and reading modes:** PDF, EPUB, two-page spreads, manga
   right-to-left mode, and remembering your place in each book ✅
3. **Library:** scan folders, cover grid, series and issue metadata from
   ComicInfo.xml, read/unread tracking ✅
4. **Frame-by-frame reading:** automatic panel detection, smooth panel-to-panel
   navigation, manual correction, and cached results per book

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
    kirigami ki18n kcoreaddons libarchive poppler-qt6
```

Then build, test and run:

```sh
cmake -B build -G Ninja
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
