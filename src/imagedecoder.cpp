// SPDX-License-Identifier: GPL-3.0-or-later
#include "imagedecoder.h"

#include <QBuffer>
#include <QImageReader>

namespace
{

// Qt refuses to decode images that need more than 256 MB by default. A
// 6000x9000 page stored as 16-bit PNG needs about 430 MB while decoding, so
// allow more, but keep a ceiling so a malicious "image bomb" can't take all
// the memory.
constexpr int AllocationLimitMB = 1024;

} // namespace

namespace ImageDecoder
{

QImage decode(const QByteArray &data, const QSize &requestedSize, QSize *fullSize, const QString &label)
{
    QByteArray copy = data;
    QBuffer buffer(&copy);
    buffer.open(QIODevice::ReadOnly);
    QImageReader reader(&buffer);
    reader.setAllocationLimit(AllocationLimitMB);
    reader.setAutoTransform(true);

    const QSize original = reader.size();

    // Decide the size we want before decoding, so JPEG and other formats that
    // support it can decode straight to the smaller size.
    QSize target;
    if (original.isValid()) {
        if (requestedSize.isValid() && !requestedSize.isEmpty()) {
            target = original.scaled(requestedSize, Qt::KeepAspectRatio);
        }
        if (original.width() > MaxPageSide || original.height() > MaxPageSide) {
            const QSize capped = original.scaled(MaxPageSide, MaxPageSide, Qt::KeepAspectRatio);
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
        qWarning("Could not decode page %s: %s", qPrintable(label), qPrintable(reader.errorString()));
        return {};
    }

    // 16-bit and float pages take two to four times the memory for no visible
    // gain on screen.
    if (image.depth() > 32) {
        image.convertTo(image.hasAlphaChannel() ? QImage::Format_ARGB32_Premultiplied : QImage::Format_RGB32);
    }
    if (fullSize) {
        *fullSize = original.isValid() ? original : image.size();
    }
    return image;
}

QSize probeSize(const QByteArray &head)
{
    QByteArray copy = head;
    QBuffer buffer(&copy);
    buffer.open(QIODevice::ReadOnly);
    QImageReader reader(&buffer);
    reader.setAutoTransform(true);
    QSize size = reader.size();
    if (!size.isValid()) {
        return {};
    }
    // Rotated JPEGs report their stored size; swap to what will be shown.
    if (reader.transformation() & QImageIOHandler::TransformationRotate90) {
        size.transpose();
    }
    return size;
}

} // namespace ImageDecoder
