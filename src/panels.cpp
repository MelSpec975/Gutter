// SPDX-License-Identifier: GPL-3.0-or-later
#include "panels.h"

#include "comicbook.h"
#include "paneldetector.h"
#include "pagesource.h"

#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QFutureWatcher>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QStandardPaths>
#include <QtConcurrent>

namespace
{
// Corrections use their own format version, independent of the detector's.
constexpr int EditsVersion = 1;

// How many pages past the current one are analysed in advance.
constexpr int DetectAhead = 2;

// Height pages are rendered at for detection.
constexpr int DetectHeight = 1000;

QRectF normalised(QRectF rect)
{
    return rect.normalized().intersected(QRectF(0, 0, 1, 1));
}
} // namespace

Panels::Panels(ComicBook *comic, const QString &cacheDir, const QString &dataDir, QObject *parent)
    : QObject(parent)
    , m_comic(comic)
    , m_cacheDir(cacheDir.isEmpty() ? QStandardPaths::writableLocation(QStandardPaths::GenericCacheLocation) + QStringLiteral("/gutter/panels") : cacheDir)
    , m_dataDir(dataDir.isEmpty() ? QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + QStringLiteral("/gutter/panels") : dataDir)
{
    // One page at a time, so detection never competes with page rendering.
    m_pool.setMaxThreadCount(1);
    connect(m_comic, &ComicBook::loaded, this, &Panels::bookLoaded);
    connect(m_comic, &ComicBook::currentPageChanged, this, &Panels::pageChanged);
    connect(m_comic, &ComicBook::rightToLeftChanged, this, [this] {
        if (m_enabled && !edited() && m_current >= 0) {
            m_current = 0;
        }
        Q_EMIT changed();
    });
    if (m_comic->isOpen()) {
        bookLoaded();
    }
}

Panels::~Panels()
{
    m_pool.clear();
    m_pool.waitForDone();
}

bool Panels::enabled() const
{
    return m_enabled;
}

void Panels::setEnabled(bool enabled)
{
    if (enabled == m_enabled) {
        return;
    }
    m_enabled = enabled;
    // Panels are read a page at a time.
    m_comic->setSinglePage(enabled);
    Q_EMIT enabledChanged();
    if (m_enabled) {
        m_enterAtEnd = false;
        enterPage();
    } else {
        m_current = -1;
        m_wholePage = false;
        Q_EMIT changed();
    }
}

int Panels::page() const
{
    return m_page;
}

int Panels::current() const
{
    return m_current;
}

int Panels::count() const
{
    return panels().size();
}

std::optional<QList<QRectF>> Panels::panelsFor(int page) const
{
    if (const auto edit = m_edited.constFind(page); edit != m_edited.cend()) {
        return *edit;
    }
    if (const auto found = m_detected.constFind(page); found != m_detected.cend()) {
        return PanelDetector::readingOrder(*found, m_comic->rightToLeft());
    }
    return std::nullopt;
}

QList<QRectF> Panels::panels() const
{
    return panelsFor(m_page).value_or(QList<QRectF>());
}

QVariantList Panels::panelList() const
{
    QVariantList list;
    for (const QRectF &rect : panels()) {
        list.append(rect);
    }
    return list;
}

QRectF Panels::currentRect() const
{
    const QList<QRectF> list = panels();
    if (m_wholePage || m_current < 0 || m_current >= list.size()) {
        return QRectF(0, 0, 1, 1);
    }
    return list.at(m_current);
}

bool Panels::wholePage() const
{
    return m_wholePage;
}

void Panels::setWholePage(bool whole)
{
    if (whole == m_wholePage) {
        return;
    }
    m_wholePage = whole;
    Q_EMIT changed();
}

bool Panels::detecting() const
{
    return m_running.contains(m_page);
}

bool Panels::edited() const
{
    return m_edited.contains(m_page);
}

bool Panels::canUndo() const
{
    return !m_undo.isEmpty();
}

bool Panels::atStart() const
{
    return m_comic->atStart() && (!m_enabled || m_current <= 0);
}

bool Panels::atEnd() const
{
    return m_comic->atEnd() && (!m_enabled || m_current >= count() - 1);
}

QString Panels::cacheFile() const
{
    return m_bookKey.isEmpty() ? QString() : m_cacheDir + QLatin1Char('/') + m_bookKey + QStringLiteral(".json");
}

QString Panels::editsFile() const
{
    return m_bookKey.isEmpty() ? QString() : m_dataDir + QLatin1Char('/') + m_bookKey + QStringLiteral(".json");
}

void Panels::next()
{
    if (!m_enabled) {
        m_comic->nextPage();
        return;
    }
    if (m_wholePage) {
        // Back from the overview to the panel you were on.
        m_wholePage = false;
        if (m_current < 0 && count() > 0) {
            m_current = 0;
        }
        Q_EMIT changed();
        return;
    }
    if (m_current + 1 < count()) {
        ++m_current;
        Q_EMIT changed();
        return;
    }
    m_enterAtEnd = false;
    m_comic->nextPage();
}

void Panels::previous()
{
    if (!m_enabled) {
        m_comic->previousPage();
        return;
    }
    if (m_wholePage) {
        m_wholePage = false;
        Q_EMIT changed();
        return;
    }
    if (m_current > 0) {
        --m_current;
        Q_EMIT changed();
        return;
    }
    if (!m_comic->atStart()) {
        // Going back lands on the previous page's last panel.
        m_enterAtEnd = true;
        m_comic->previousPage();
    }
}

void Panels::setPanels(const QVariantList &panels)
{
    QList<QRectF> rects;
    for (const QVariant &value : panels) {
        const QRectF rect = normalised(value.toRectF());
        if (rect.width() > 0 && rect.height() > 0) {
            rects.append(rect);
        }
    }
    setPanels(rects);
}

void Panels::setPanels(const QList<QRectF> &panels)
{
    if (m_page < 0) {
        return;
    }
    m_undo.append({m_page, m_edited.contains(m_page) ? std::optional(m_edited.value(m_page)) : std::nullopt});
    m_edited.insert(m_page, panels);
    m_current = std::min(m_current, int(panels.size()) - 1);
    saveEdits();
    Q_EMIT changed();
}

void Panels::resetPanels()
{
    if (!m_edited.contains(m_page)) {
        return;
    }
    m_undo.append({m_page, m_edited.value(m_page)});
    m_edited.remove(m_page);
    saveEdits();
    m_current = std::min(m_current, count() - 1);
    if (!m_detected.contains(m_page)) {
        startDetection(m_page);
    }
    Q_EMIT changed();
}

void Panels::undo()
{
    if (m_undo.isEmpty()) {
        return;
    }
    const Undo step = m_undo.takeLast();
    if (step.edited) {
        m_edited.insert(step.page, *step.edited);
    } else {
        m_edited.remove(step.page);
    }
    saveEdits();
    if (step.page != m_page) {
        m_comic->setCurrentPage(step.page);
    }
    m_current = std::min(m_current, count() - 1);
    Q_EMIT changed();
}

void Panels::bookLoaded()
{
    ++m_generation;
    m_detected.clear();
    m_edited.clear();
    m_running.clear();
    m_undo.clear();
    m_pool.clear();

    const QFileInfo info(m_comic->filePath());
    const QString canonical = info.canonicalFilePath().isEmpty() ? info.absoluteFilePath() : info.canonicalFilePath();
    m_bookKey = QString::fromLatin1(QCryptographicHash::hash(canonical.toUtf8(), QCryptographicHash::Sha1).toHex());
    m_fileSize = info.size();
    m_modified = info.lastModified().toMSecsSinceEpoch();

    readFile(cacheFile(), DetectorVersion, &m_detected);
    readFile(editsFile(), EditsVersion, &m_edited);
    m_page = -1;
    pageChanged();
}

void Panels::pageChanged()
{
    if (m_comic->currentPage() == m_page && m_comic->isOpen()) {
        return;
    }
    m_page = m_comic->isOpen() ? m_comic->currentPage() : -1;
    m_wholePage = false;
    if (m_enabled) {
        enterPage();
    } else {
        m_current = -1;
        Q_EMIT changed();
    }
}

void Panels::enterPage()
{
    if (m_page < 0) {
        m_current = -1;
        Q_EMIT changed();
        return;
    }
    if (const auto list = panelsFor(m_page)) {
        m_current = list->isEmpty() ? -1 : (m_enterAtEnd ? int(list->size()) - 1 : 0);
        m_enterAtEnd = false;
    } else {
        // Shown whole until its panels are found.
        m_current = -1;
        startDetection(m_page);
    }
    detectAhead();
    Q_EMIT changed();
}

void Panels::detectAhead()
{
    for (int page = m_page + 1; page <= m_page + DetectAhead && page < m_comic->pageCount(); ++page) {
        if (!panelsFor(page)) {
            startDetection(page);
        }
    }
}

void Panels::startDetection(int page)
{
    const std::shared_ptr<PageSource> source = m_comic->pageSource();
    if (!source || page < 0 || page >= source->pageCount() || m_running.contains(page)) {
        return;
    }
    m_running.insert(page);
    const int generation = m_generation;
    auto *watcher = new QFutureWatcher<QList<QRectF>>(this);
    connect(watcher, &QFutureWatcherBase::finished, this, [this, watcher, generation, page] {
        watcher->deleteLater();
        // A cancelled job (the book was closed) has no result.
        if (watcher->future().resultCount() > 0) {
            finishDetection(generation, page, watcher->result());
        }
    });
    watcher->setFuture(QtConcurrent::run(&m_pool, [source, page] {
        // Sized by height; wide spreads come out wider.
        const QImage image = source->image(page, QSize(DetectHeight * 4, DetectHeight), nullptr);
        return PanelDetector::detect(image, false);
    }));
}

void Panels::finishDetection(int generation, int page, const QList<QRectF> &panels)
{
    if (generation != m_generation) {
        return;
    }
    m_running.remove(page);
    m_detected.insert(page, panels);
    saveCache();
    Q_EMIT detected(page);
    if (page == m_page) {
        if (m_enabled && m_current < 0 && !m_edited.contains(page)) {
            m_current = panels.isEmpty() ? -1 : (m_enterAtEnd ? int(panels.size()) - 1 : 0);
            m_enterAtEnd = false;
        }
        Q_EMIT changed();
    }
}

void Panels::saveCache() const
{
    writeFile(cacheFile(), DetectorVersion, m_detected);
}

void Panels::saveEdits() const
{
    writeFile(editsFile(), EditsVersion, m_edited);
}

bool Panels::readFile(const QString &fileName, int version, QHash<int, QList<QRectF>> *pages) const
{
    QFile file(fileName);
    if (fileName.isEmpty() || !file.open(QIODevice::ReadOnly)) {
        return false;
    }
    const QJsonObject root = QJsonDocument::fromJson(file.readAll()).object();
    // Results for an older detector, or for a file that has since changed,
    // no longer apply.
    if (root.value(QLatin1String("version")).toInt() != version || root.value(QLatin1String("size")).toInteger() != m_fileSize
        || root.value(QLatin1String("modified")).toInteger() != m_modified) {
        return false;
    }
    const QJsonObject list = root.value(QLatin1String("pages")).toObject();
    for (auto it = list.begin(); it != list.end(); ++it) {
        bool ok = false;
        const int page = it.key().toInt(&ok);
        if (!ok) {
            continue;
        }
        QList<QRectF> rects;
        for (const QJsonValue &value : it.value().toArray()) {
            const QJsonArray r = value.toArray();
            if (r.size() == 4) {
                rects.append(QRectF(r[0].toDouble(), r[1].toDouble(), r[2].toDouble(), r[3].toDouble()));
            }
        }
        pages->insert(page, rects);
    }
    return true;
}

void Panels::writeFile(const QString &fileName, int version, const QHash<int, QList<QRectF>> &pages) const
{
    if (fileName.isEmpty()) {
        return;
    }
    if (pages.isEmpty()) {
        QFile::remove(fileName);
        return;
    }
    QJsonObject list;
    for (auto it = pages.begin(); it != pages.end(); ++it) {
        QJsonArray rects;
        for (const QRectF &rect : it.value()) {
            // Four decimals is a tenth of a pixel on a 1,000-pixel page.
            auto round = [](qreal v) {
                return std::round(v * 10000) / 10000;
            };
            rects.append(QJsonArray{round(rect.x()), round(rect.y()), round(rect.width()), round(rect.height())});
        }
        list.insert(QString::number(it.key()), rects);
    }
    const QJsonObject root{
        {QStringLiteral("version"), version},
        {QStringLiteral("size"), m_fileSize},
        {QStringLiteral("modified"), m_modified},
        {QStringLiteral("pages"), list},
    };
    QDir().mkpath(QFileInfo(fileName).absolutePath());
    QSaveFile file(fileName);
    if (file.open(QIODevice::WriteOnly)) {
        file.write(QJsonDocument(root).toJson(QJsonDocument::Compact));
        file.commit();
    }
}
