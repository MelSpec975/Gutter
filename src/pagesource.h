// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QImage>
#include <QList>
#include <QSize>
#include <QString>

#include <memory>

/**
 * A book's pages, whatever the file format.
 *
 * A source is opened once on the main thread and is then read-only, so the
 * QML image provider can call image() from several worker threads at once.
 * Subclasses that wrap non-thread-safe libraries must lock internally.
 */
class PageSource
{
public:
    virtual ~PageSource();

    /// Opens @p path, choosing the format from its contents and extension.
    /// Returns null and sets @p error on failure.
    static std::shared_ptr<PageSource> open(const QString &path, QString *error);

    /// Extensions (lower case, no dot) of every format Gutter can open.
    static QStringList supportedExtensions();

    int pageCount() const;

    /// Size of page @p index at 100% zoom. Always valid: pages whose size
    /// can't be read get a typical comic page size.
    QSize pageSize(int index) const;

    /// True if pages are re-rendered at any size (PDF) rather than decoded
    /// from a fixed bitmap, so the viewer should request the size it shows.
    virtual bool isScalable() const;

    /// True if the book says it reads right to left (manga).
    bool prefersRightToLeft() const;

    /**
     * Renders page @p index. With a valid @p requestedSize the result fits
     * inside it; otherwise it is the page's natural size. @p fullSize gets
     * the page's size at 100%. Returns a null image on failure.
     */
    virtual QImage image(int index, const QSize &requestedSize, QSize *fullSize) const = 0;

protected:
    QList<QSize> m_pageSizes;
    bool m_rightToLeft = false;
};
