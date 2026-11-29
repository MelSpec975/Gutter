// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QMutex>
#include <QQuickImageProvider>

#include <memory>

class PageSource;

/**
 * Serves the pages of the open book to QML as "image://pages/<book>/<index>".
 *
 * <book> is a number that changes every time a new book is opened, so QML's
 * image cache never shows a page from the previous book.
 *
 * QML loads pages asynchronously, so requestImage() runs on worker threads.
 * The provider only swaps which source it uses under a mutex; the source
 * itself is safe to read from several threads.
 */
class PageImageProvider : public QQuickImageProvider
{
public:
    PageImageProvider();

    /// Makes the pages of @p source available under @p bookId.
    void setBook(int bookId, std::shared_ptr<PageSource> source);

    QImage requestImage(const QString &id, QSize *size, const QSize &requestedSize) override;

private:
    QMutex m_mutex;
    int m_bookId = 0;
    std::shared_ptr<PageSource> m_source;
};
