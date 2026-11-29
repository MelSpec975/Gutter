// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "pagesource.h"

#include <QStringList>

/// Pages stored as image files inside an archive: CBZ, CBR, CB7, CBT, and
/// the images of a comic EPUB.
class ArchiveSource : public PageSource
{
public:
    /// Opens a comic archive, using every image in it in natural order and
    /// reading the reading direction from ComicInfo.xml if present.
    static std::shared_ptr<ArchiveSource> open(const QString &path, QString *error);

    /// Uses exactly @p entries of the archive at @p path as the pages.
    static std::shared_ptr<ArchiveSource> fromEntries(const QString &path, const QStringList &entries);

    QStringList entries() const;

    void setPrefersRightToLeft(bool rightToLeft);

    QImage image(int index, const QSize &requestedSize, QSize *fullSize) const override;

private:
    ArchiveSource(const QString &path, const QStringList &entries);
    void readPageSizes();

    QString m_path;
    QStringList m_entries;
};
