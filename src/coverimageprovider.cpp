// SPDX-License-Identifier: GPL-3.0-or-later
#include "coverimageprovider.h"

#include "bookinfo.h"

#include <QCryptographicHash>
#include <QDir>
#include <QFileInfo>
#include <QImageReader>
#include <QQuickTextureFactory>
#include <QFutureWatcher>
#include <QtConcurrent>
#include <QSaveFile>
#include <QStandardPaths>
#include <QUrl>

namespace
{

// The cover is made on a worker thread and handed back through a future.
// If QML gives up on the image first (the cover scrolled out of view) and
// deletes the response, its watcher goes with it and the result is simply
// dropped when the worker finishes.
class CoverResponse : public QQuickImageResponse
{
public:
    explicit CoverResponse(const QFuture<QImage> &future)
    {
        connect(&m_watcher, &QFutureWatcher<QImage>::finished, this, [this] {
            m_image = m_watcher.result();
            Q_EMIT finished();
        });
        m_watcher.setFuture(future);
    }

    QQuickTextureFactory *textureFactory() const override
    {
        return QQuickTextureFactory::textureFactoryForImage(m_image);
    }

    QString errorString() const override
    {
        return m_image.isNull() ? QStringLiteral("No cover") : QString();
    }

private:
    QFutureWatcher<QImage> m_watcher;
    QImage m_image;
};

} // namespace

CoverImageProvider::CoverImageProvider(const QString &cacheDir)
    : m_cacheDir(cacheDir.isEmpty() ? QStandardPaths::writableLocation(QStandardPaths::GenericCacheLocation) + QStringLiteral("/gutter/covers")
                                    : cacheDir)
{
    QDir().mkpath(m_cacheDir);
    // Covers mostly wait on the disk, so a few more threads than cores helps.
    m_pool.setMaxThreadCount(qMax(2, QThread::idealThreadCount()));
}

QQuickImageResponse *CoverImageProvider::requestImageResponse(const QString &id, const QSize &requestedSize)
{
    QFuture<QImage> future = QtConcurrent::run(&m_pool, [this, id, requestedSize] {
        QImage image = cover(id);
        if (!image.isNull() && requestedSize.isValid() && !requestedSize.isEmpty()
            && (image.width() > requestedSize.width() || image.height() > requestedSize.height())) {
            image = image.scaled(requestedSize, Qt::KeepAspectRatio, Qt::SmoothTransformation);
        }
        return image;
    });
    return new CoverResponse(future);
}

QImage CoverImageProvider::cover(const QString &id) const
{
    // The id is "<encoded path>?<mtime>"; both go into the cache key so an
    // edited file gets a new cover.
    const QString path = QUrl::fromPercentEncoding(id.section(QLatin1Char('?'), 0, 0).toUtf8());
    const QString key = QString::fromLatin1(QCryptographicHash::hash(id.toUtf8(), QCryptographicHash::Sha1).toHex());
    const QString cached = m_cacheDir + QLatin1Char('/') + key + QStringLiteral(".jpg");

    if (QFileInfo::exists(cached)) {
        QImageReader reader(cached);
        const QImage image = reader.read();
        if (!image.isNull()) {
            return image;
        }
    }

    const QImage image = BookMetadata::cover(path, QSize(CoverHeight * 3, CoverHeight));
    if (image.isNull()) {
        return {};
    }
    QSaveFile file(cached);
    if (file.open(QIODevice::WriteOnly) && image.save(&file, "JPEG", 85)) {
        file.commit();
    }
    return image;
}
