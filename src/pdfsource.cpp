// SPDX-License-Identifier: GPL-3.0-or-later
#include "pdfsource.h"

#include "imagedecoder.h"

#include <QCoreApplication>
#include <QMutexLocker>

#include <poppler-qt6.h>

PdfSource::~PdfSource() = default;

std::shared_ptr<PdfSource> PdfSource::open(const QString &path, QString *error)
{
    std::unique_ptr<Poppler::Document> document = Poppler::Document::load(path);
    if (!document) {
        if (error) {
            *error = QCoreApplication::translate("PdfSource", "The PDF is damaged or isn't a PDF.");
        }
        return nullptr;
    }
    if (document->isLocked()) {
        if (error) {
            *error = QCoreApplication::translate("PdfSource", "The PDF is password-protected, which Gutter doesn't support yet.");
        }
        return nullptr;
    }
    if (document->numPages() <= 0) {
        if (error) {
            *error = QCoreApplication::translate("PdfSource", "The PDF has no pages.");
        }
        return nullptr;
    }

    document->setRenderHint(Poppler::Document::Antialiasing);
    document->setRenderHint(Poppler::Document::TextAntialiasing);
    document->setRenderHint(Poppler::Document::ThinLineSolid);

    std::shared_ptr<PdfSource> source(new PdfSource);
    const int count = document->numPages();
    source->m_pageSizes.reserve(count);
    for (int i = 0; i < count; ++i) {
        QSize size;
        if (std::unique_ptr<Poppler::Page> page = document->page(i)) {
            const QSizeF points = page->pageSizeF();
            size = (points * NaturalDpi / 72.0).toSize();
        }
        source->m_pageSizes.append(size.isEmpty() ? QSize(816, 1056) : size);
    }
    source->m_document = std::move(document);
    return source;
}

bool PdfSource::isScalable() const
{
    return true;
}

QImage PdfSource::image(int index, const QSize &requestedSize, QSize *fullSize) const
{
    if (index < 0 || index >= m_pageSizes.size()) {
        return {};
    }
    const QSize natural = m_pageSizes.at(index);
    if (fullSize) {
        *fullSize = natural;
    }

    QSize target = natural;
    if (requestedSize.isValid() && !requestedSize.isEmpty()) {
        target = natural.scaled(requestedSize, Qt::KeepAspectRatio);
    }
    if (target.width() > ImageDecoder::MaxPageSide || target.height() > ImageDecoder::MaxPageSide) {
        target = target.scaled(ImageDecoder::MaxPageSide, ImageDecoder::MaxPageSide, Qt::KeepAspectRatio);
    }
    const double dpi = NaturalDpi * target.width() / qMax(1, natural.width());

    QMutexLocker lock(&m_mutex);
    std::unique_ptr<Poppler::Page> page = m_document->page(index);
    if (!page) {
        return {};
    }
    QImage image = page->renderToImage(dpi, dpi);
    if (image.isNull()) {
        qWarning("Could not render PDF page %d", index);
    }
    return image;
}
