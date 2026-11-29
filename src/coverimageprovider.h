// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QQuickAsyncImageProvider>
#include <QThreadPool>

/**
 * Serves book covers to QML as "image://covers/<percent-encoded path>?<mtime>".
 *
 * Covers are made on demand, the first time the grid scrolls a book into
 * view, on a pool of worker threads, and saved as small JPEGs in
 * ~/.cache/gutter/covers so later starts are instant.
 */
class CoverImageProvider : public QQuickAsyncImageProvider
{
public:
    /// Height covers are cached at; the grid scales them down from this.
    static constexpr int CoverHeight = 480;

    /// Uses @p cacheDir, or the default location when it is empty.
    explicit CoverImageProvider(const QString &cacheDir = {});

    QQuickImageResponse *requestImageResponse(const QString &id, const QSize &requestedSize) override;

    /// Makes (or loads from the cache) the cover for @p id. Thread-safe.
    QImage cover(const QString &id) const;

private:
    QString m_cacheDir;
    QThreadPool m_pool;
};
