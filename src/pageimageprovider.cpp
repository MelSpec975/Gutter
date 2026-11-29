// SPDX-License-Identifier: GPL-3.0-or-later
#include "pageimageprovider.h"

#include "archivereader.h"

#include <QImage>
#include <QMutexLocker>

PageImageProvider::PageImageProvider()
    : QQuickImageProvider(QQuickImageProvider::Image)
{
}

void PageImageProvider::setBook(int bookId, const QString &archivePath, const QStringList &pages)
{
    QMutexLocker lock(&m_mutex);
    m_bookId = bookId;
    m_archivePath = archivePath;
    m_pages = pages;
}

QImage PageImageProvider::requestImage(const QString &id, QSize *size, const QSize &requestedSize)
{
    bool okBook = false;
    bool okIndex = false;
    const int bookId = id.section(QLatin1Char('/'), 0, 0).toInt(&okBook);
    const int index = id.section(QLatin1Char('/'), 1, 1).toInt(&okIndex);

    QString path;
    QString entry;
    {
        QMutexLocker lock(&m_mutex);
        if (!okBook || !okIndex || bookId != m_bookId || index < 0 || index >= m_pages.size()) {
            return {};
        }
        path = m_archivePath;
        entry = m_pages.at(index);
    }

    QImage image = QImage::fromData(ArchiveReader::readEntry(path, entry));
    if (image.isNull()) {
        return {};
    }
    if (size) {
        *size = image.size();
    }
    if (requestedSize.isValid() && !requestedSize.isEmpty()) {
        image = image.scaled(requestedSize, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    }
    return image;
}
