// SPDX-License-Identifier: GPL-3.0-or-later
#include "pageimageprovider.h"

#include "archivereader.h"

#include <QBuffer>
#include <QImage>
#include <QImageReader>
#include <QMutexLocker>

namespace
{

// Largest page side we hand to the scene graph. Many GPUs (and the software
// renderer) can't make textures bigger than 8192 pixels, and a page that big
// is already sharper than any screen.
constexpr int MaxPageSide = 8192;

// Qt refuses to decode images that need more than 256 MB by default. A
// 6000x9000 page stored as 16-bit PNG needs about 430 MB while decoding, so
// allow more, but keep a ceiling so a malicious "image bomb" can't take all
// the memory.
constexpr int AllocationLimitMB = 1024;

} // namespace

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

    QByteArray data = ArchiveReader::readEntry(path, entry);
    QBuffer buffer(&data);
    buffer.open(QIODevice::ReadOnly);
    QImageReader reader(&buffer);
    reader.setAllocationLimit(AllocationLimitMB);
    reader.setAutoTransform(true);

    const QSize fullSize = reader.size();

    // Decide the size we want before decoding, so JPEG and other formats that
    // support it can decode straight to the smaller size.
    QSize target;
    if (fullSize.isValid()) {
        if (requestedSize.isValid() && !requestedSize.isEmpty()) {
            target = fullSize.scaled(requestedSize, Qt::KeepAspectRatio);
        }
        if (fullSize.width() > MaxPageSide || fullSize.height() > MaxPageSide) {
            const QSize capped = fullSize.scaled(MaxPageSide, MaxPageSide, Qt::KeepAspectRatio);
            if (!target.isValid() || target.width() > capped.width() || target.height() > capped.height()) {
                target = capped;
            }
        }
    }
    if (target.isValid()) {
        reader.setScaledSize(target);
    }

    QImage image = reader.read();
    if (image.isNull()) {
        qWarning("Could not decode page %d (%s): %s", index, qPrintable(entry), qPrintable(reader.errorString()));
        return {};
    }

    // 16-bit and float pages take two to four times the memory for no visible
    // gain on screen.
    if (image.depth() > 32) {
        image.convertTo(image.hasAlphaChannel() ? QImage::Format_ARGB32_Premultiplied : QImage::Format_RGB32);
    }
    if (size) {
        *size = fullSize.isValid() ? fullSize : image.size();
    }
    return image;
}
