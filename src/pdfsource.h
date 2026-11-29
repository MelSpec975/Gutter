// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "pagesource.h"

#include <QMutex>

namespace Poppler
{
class Document;
}

/// PDF pages rendered with Poppler at whatever size the viewer shows them.
class PdfSource : public PageSource
{
public:
    /// Resolution that counts as 100% zoom: a page shows at its printed size
    /// on a typical desktop monitor.
    static constexpr double NaturalDpi = 96.0;

    static std::shared_ptr<PdfSource> open(const QString &path, QString *error);
    ~PdfSource() override;

    bool isScalable() const override;
    QImage image(int index, const QSize &requestedSize, QSize *fullSize) const override;

private:
    PdfSource() = default;

    // Poppler documents must not be used from two threads at once.
    mutable QMutex m_mutex;
    std::unique_ptr<Poppler::Document> m_document;
};
