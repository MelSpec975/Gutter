// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QByteArray>
#include <QImage>
#include <QSize>

namespace ImageDecoder
{

/// Largest page side we hand to the scene graph. Many GPUs (and the software
/// renderer) can't make textures bigger than 8192 pixels, and a page that big
/// is already sharper than any screen.
constexpr int MaxPageSide = 8192;

/**
 * Decodes a page image from @p data.
 *
 * When @p requestedSize is valid the image is scaled to fit inside it (JPEG
 * decodes straight to the smaller size). Images are always capped at
 * MaxPageSide and converted to 8 bits per channel. @p fullSize receives the
 * image's original dimensions. Returns a null image if it can't be decoded;
 * @p label names the page in the warning that is logged.
 */
QImage decode(const QByteArray &data, const QSize &requestedSize, QSize *fullSize, const QString &label = {});

/**
 * Returns an image's dimensions from the first part of its file, without
 * decoding it, or an invalid size if the header isn't in @p head.
 */
QSize probeSize(const QByteArray &head);

}
