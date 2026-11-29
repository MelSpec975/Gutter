# Gutter

A comic book reader for the KDE desktop, built with Qt 6 and Kirigami.

Gutter is named after the space between comic panels. Its long-term goal is
frame-by-frame reading: detecting the panels on each page and moving through
them one at a time, the way Kindle's Panel View does, but for your own CBZ and
CBR files.

> **Status:** early development. Gutter can open and page through comic
> archives today. See the [roadmap](#roadmap) for what's coming.

## Features

- Opens CBZ, CBR, CB7 and CBT archives (anything libarchive can read)
- Pages sorted in natural order, so `page2` comes before `page10`
- Fit page, fit width, fit height and free zoom (Ctrl + scroll wheel)
- Next page is decoded in the background so page turns are instant
- Open from the toolbar, the command line, or by dropping a file on the window

### Keyboard shortcuts

| Key | Action |
| --- | --- |
| Right / Left | Next / previous page |
| Space / Page Down | Scroll down, then turn to the next page |
| Shift+Space / Page Up | Scroll up, then turn to the previous page |
| Home / End | First / last page |
| Ctrl+0 / W / H | Fit page / fit width / fit height |
| Ctrl+1 | Actual size |
| Ctrl++ / Ctrl+- | Zoom in / out |
| F or F11 | Toggle full screen (Esc leaves it) |
| Ctrl+O | Open a comic |

You can also click the left or right third of the page to turn it.

## Roadmap

1. **Basic reader** for CBZ/CBR with zoom and fit modes ✅
2. **More formats and reading modes:** PDF, EPUB, two-page spreads, manga
   right-to-left mode, and remembering your place in each book
3. **Library:** scan folders, cover grid, series and issue metadata from
   ComicInfo.xml, read/unread tracking
4. **Frame-by-frame reading:** automatic panel detection, smooth panel-to-panel
   navigation, manual correction, and cached results per book

## Building

You need CMake 3.20+, a C++20 compiler, Qt 6.6+, KDE Frameworks 6
(Kirigami, KI18n, KCoreAddons), Extra CMake Modules and libarchive.

On Ubuntu 25.04 or newer, or KDE neon:

```sh
sudo apt install cmake g++ ninja-build extra-cmake-modules \
    qt6-base-dev qt6-declarative-dev libkirigami-dev libkf6i18n-dev \
    libkf6coreaddons-dev libarchive-dev qml6-module-org-kde-kirigami \
    qml6-module-qtquick-dialogs qml6-module-qtquick-layouts
```

On Fedora:

```sh
sudo dnf install cmake gcc-c++ ninja-build extra-cmake-modules \
    qt6-qtbase-devel qt6-qtdeclarative-devel kf6-kirigami-devel \
    kf6-ki18n-devel kf6-kcoreaddons-devel libarchive-devel
```

On Arch:

```sh
sudo pacman -S cmake ninja extra-cmake-modules qt6-base qt6-declarative \
    kirigami ki18n kcoreaddons libarchive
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
