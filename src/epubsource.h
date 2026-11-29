// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "archivesource.h"

#include <optional>

/**
 * Comic EPUBs: one image per page, in the order of the book's spine.
 *
 * Gutter is a comic reader, so text EPUBs (reflowable books with no page
 * images) and DRM-protected EPUBs are refused with a clear message.
 */
namespace EpubSource
{

/// What Gutter needs from an EPUB's package file.
struct Book {
    QStringList pages; // image entries, in reading order
    bool rightToLeft = false;
    QString title;
    QString series;
    QString seriesIndex;
};

/// Reads the book's structure and metadata without reading any page images.
std::optional<Book> readBook(const QString &path, QString *error);

std::shared_ptr<ArchiveSource> open(const QString &path, QString *error);

}
