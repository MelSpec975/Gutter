// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QMutex>
#include <QQuickImageProvider>
#include <QStringList>

/**
 * Serves the pages of the open comic to QML as "image://pages/<book>/<index>".
 *
 * <book> is a number that changes every time a new comic is opened, so QML's
 * image cache never shows a page from the previous book.
 *
 * QML loads pages asynchronously, so requestImage() runs on worker threads;
 * the book data is guarded by a mutex.
 */
class PageImageProvider : public QQuickImageProvider
{
public:
    PageImageProvider();

    /// Makes @p pages of the archive at @p archivePath available under @p bookId.
    void setBook(int bookId, const QString &archivePath, const QStringList &pages);

    QImage requestImage(const QString &id, QSize *size, const QSize &requestedSize) override;

private:
    QMutex m_mutex;
    int m_bookId = 0;
    QString m_archivePath;
    QStringList m_pages;
};
