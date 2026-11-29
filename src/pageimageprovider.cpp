// SPDX-License-Identifier: GPL-3.0-or-later
#include "pageimageprovider.h"

#include "pagesource.h"

#include <QImage>
#include <QMutexLocker>

PageImageProvider::PageImageProvider()
    : QQuickImageProvider(QQuickImageProvider::Image)
{
}

void PageImageProvider::setBook(int bookId, std::shared_ptr<PageSource> source)
{
    QMutexLocker lock(&m_mutex);
    m_bookId = bookId;
    m_source = std::move(source);
}

QImage PageImageProvider::requestImage(const QString &id, QSize *size, const QSize &requestedSize)
{
    bool okBook = false;
    bool okIndex = false;
    const int bookId = id.section(QLatin1Char('/'), 0, 0).toInt(&okBook);
    const int index = id.section(QLatin1Char('/'), 1, 1).toInt(&okIndex);

    std::shared_ptr<PageSource> source;
    {
        QMutexLocker lock(&m_mutex);
        if (!okBook || !okIndex || !m_source) {
            return {};
        }
        if (bookId != m_bookId) {
            // A request for the book that was open before, made just as
            // another one opened. The page is about to ask again with the
            // new book's address, so a blank stand-in avoids a warning.
            QImage blank(1, 1, QImage::Format_ARGB32_Premultiplied);
            blank.fill(Qt::transparent);
            if (size) {
                *size = blank.size();
            }
            return blank;
        }
        // Holding our own reference keeps the source alive even if another
        // book is opened while this page is still rendering.
        source = m_source;
    }
    if (index < 0 || index >= source->pageCount()) {
        return {};
    }
    return source->image(index, requestedSize, size);
}
