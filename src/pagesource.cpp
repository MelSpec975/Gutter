// SPDX-License-Identifier: GPL-3.0-or-later
#include "pagesource.h"

#include "archivesource.h"
#include "epubsource.h"
#include "pdfsource.h"

#include <QFile>
#include <QFileInfo>

PageSource::~PageSource() = default;

QStringList PageSource::supportedExtensions()
{
    return {
        QStringLiteral("cbz"),
        QStringLiteral("zip"),
        QStringLiteral("cbr"),
        QStringLiteral("rar"),
        QStringLiteral("cb7"),
        QStringLiteral("7z"),
        QStringLiteral("cbt"),
        QStringLiteral("tar"),
        QStringLiteral("pdf"),
        QStringLiteral("epub"),
    };
}

std::shared_ptr<PageSource> PageSource::open(const QString &path, QString *error)
{
    // Trust the file's contents over its name where they're easy to tell
    // apart: a PDF starts with "%PDF", and an EPUB is a zip whose first entry
    // is "mimetype" containing "application/epub+zip".
    QFile file(path);
    QByteArray head;
    if (file.open(QIODevice::ReadOnly)) {
        head = file.read(64);
    }

    if (head.startsWith("%PDF")) {
        return PdfSource::open(path, error);
    }
    const bool looksLikeEpub = head.startsWith("PK") && head.contains("mimetypeapplication/epub+zip");
    if (looksLikeEpub || QFileInfo(path).suffix().compare(QLatin1String("epub"), Qt::CaseInsensitive) == 0) {
        return EpubSource::open(path, error);
    }
    if (QFileInfo(path).suffix().compare(QLatin1String("pdf"), Qt::CaseInsensitive) == 0) {
        return PdfSource::open(path, error);
    }
    return ArchiveSource::open(path, error);
}

int PageSource::pageCount() const
{
    return m_pageSizes.size();
}

QSize PageSource::pageSize(int index) const
{
    return m_pageSizes.value(index);
}

bool PageSource::isScalable() const
{
    return false;
}

bool PageSource::prefersRightToLeft() const
{
    return m_rightToLeft;
}
