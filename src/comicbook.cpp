// SPDX-License-Identifier: GPL-3.0-or-later
#include "comicbook.h"

#include "pageimageprovider.h"
#include "pagesource.h"
#include "progressstore.h"

#include <QFileInfo>

ComicBook::ComicBook(PageImageProvider *provider, ProgressStore *progress, QObject *parent)
    : QObject(parent)
    , m_provider(provider)
    , m_progress(progress)
{
}

ComicBook::~ComicBook() = default;

QUrl ComicBook::source() const
{
    return m_source;
}

QString ComicBook::title() const
{
    return m_title;
}

bool ComicBook::isOpen() const
{
    return m_pages != nullptr;
}

bool ComicBook::isScalable() const
{
    return m_pages && m_pages->isScalable();
}

QString ComicBook::errorString() const
{
    return m_errorString;
}

int ComicBook::pageCount() const
{
    return m_pages ? m_pages->pageCount() : 0;
}

int ComicBook::currentPage() const
{
    return m_currentPage;
}

int ComicBook::bookId() const
{
    return m_bookId;
}

bool ComicBook::twoPageMode() const
{
    return m_twoPageMode;
}

bool ComicBook::rightToLeft() const
{
    return m_rightToLeft;
}

bool ComicBook::atStart() const
{
    return spreadOf(m_currentPage) <= 0;
}

bool ComicBook::atEnd() const
{
    return m_spreads.isEmpty() || spreadOf(m_currentPage) >= m_spreads.size() - 1;
}

QList<int> ComicBook::visiblePages() const
{
    const int spread = spreadOf(m_currentPage);
    return spread < 0 ? QList<int>() : m_spreads.at(spread);
}

QString ComicBook::pageLabel() const
{
    const QList<int> pages = visiblePages();
    if (pages.isEmpty()) {
        return {};
    }
    if (pages.size() == 1) {
        return QString::number(pages.first() + 1);
    }
    return QStringLiteral("%1–%2").arg(pages.first() + 1).arg(pages.last() + 1);
}

int ComicBook::spreadOf(int page) const
{
    return m_spreadOfPage.value(page, -1);
}

void ComicBook::moveToSpread(int spread)
{
    if (m_spreads.isEmpty()) {
        return;
    }
    spread = qBound(0, spread, int(m_spreads.size()) - 1);
    const int page = m_spreads.at(spread).first();
    if (page == m_currentPage) {
        return;
    }
    m_currentPage = page;
    saveProgress();
    Q_EMIT currentPageChanged();
}

void ComicBook::saveProgress()
{
    if (!m_progress || !m_source.isLocalFile()) {
        return;
    }
    const QString path = m_source.toLocalFile();
    m_progress->savePage(path, m_currentPage, pageCount());
    // Reaching the last page counts as finishing the book.
    if (atEnd() && !m_progress->load(path).read) {
        m_progress->setRead(path, true);
    }
}

void ComicBook::setCurrentPage(int page)
{
    if (!m_pages) {
        return;
    }
    moveToSpread(spreadOf(qBound(0, page, pageCount() - 1)));
}

bool ComicBook::isWidePage(int index) const
{
    const QSize size = pageSize(index);
    return size.width() > size.height();
}

void ComicBook::rebuildSpreads()
{
    m_spreads.clear();
    m_spreadOfPage.clear();
    const int count = pageCount();
    m_spreadOfPage.resize(count);

    auto add = [this](QList<int> pages) {
        for (int page : pages) {
            m_spreadOfPage[page] = m_spreads.size();
        }
        m_spreads.append(std::move(pages));
    };

    if (!m_twoPageMode || m_singlePage) {
        for (int i = 0; i < count; ++i) {
            add({i});
        }
        return;
    }

    // The cover is shown alone, like the front of a printed book, and so is
    // any page that's already a double-page spread. Everything else pairs up.
    int i = 0;
    if (count > 0) {
        add({0});
        i = 1;
    }
    while (i < count) {
        if (!isWidePage(i) && i + 1 < count && !isWidePage(i + 1)) {
            add({i, i + 1});
            i += 2;
        } else {
            add({i});
            ++i;
        }
    }
}

void ComicBook::setTwoPageMode(bool enabled)
{
    if (enabled == m_twoPageMode) {
        return;
    }
    m_twoPageMode = enabled;
    Q_EMIT twoPageModeChanged();

    if (m_pages) {
        rebuildSpreads();
        // Stay on the same page; it may now be the second half of a spread.
        m_currentPage = m_spreads.at(spreadOf(m_currentPage)).first();
        Q_EMIT currentPageChanged();
    }
}

void ComicBook::setSinglePage(bool single)
{
    if (single == m_singlePage) {
        return;
    }
    m_singlePage = single;
    if (m_pages && m_twoPageMode) {
        rebuildSpreads();
        m_currentPage = m_spreads.at(spreadOf(m_currentPage)).first();
        Q_EMIT currentPageChanged();
    }
}

std::shared_ptr<PageSource> ComicBook::pageSource() const
{
    return m_pages;
}

QString ComicBook::filePath() const
{
    return m_source.isLocalFile() ? m_source.toLocalFile() : QString();
}

void ComicBook::setRightToLeft(bool rightToLeft)
{
    if (m_pages && m_progress && m_source.isLocalFile()) {
        m_progress->saveRightToLeft(m_source.toLocalFile(), rightToLeft);
    }
    if (rightToLeft == m_rightToLeft) {
        return;
    }
    m_rightToLeft = rightToLeft;
    Q_EMIT rightToLeftChanged();
}

bool ComicBook::canOpen(const QUrl &url)
{
    return url.isLocalFile() && PageSource::supportedExtensions().contains(QFileInfo(url.toLocalFile()).suffix().toLower());
}

bool ComicBook::open(const QUrl &url)
{
    if (!url.isLocalFile()) {
        setErrorString(tr("Only local files can be opened."));
        return false;
    }

    const QString path = url.toLocalFile();
    if (!QFileInfo::exists(path)) {
        setErrorString(tr("The file %1 does not exist.").arg(path));
        return false;
    }

    QString error;
    std::shared_ptr<PageSource> pages = PageSource::open(path, &error);
    if (!pages || pages->pageCount() == 0) {
        setErrorString(tr("Could not open %1: %2").arg(QFileInfo(path).fileName(), error));
        return false;
    }

    m_pages = pages;
    m_source = url;
    m_title = QFileInfo(path).completeBaseName();
    ++m_bookId;
    if (m_provider) {
        m_provider->setBook(m_bookId, m_pages);
    }
    rebuildSpreads();

    ProgressStore::Entry saved;
    if (m_progress) {
        saved = m_progress->load(path);
    }
    // A book that lost pages since it was last read lands on its last page.
    const int page = qBound(0, saved.page, pageCount() - 1);
    m_currentPage = m_spreads.at(spreadOf(page)).first();

    const bool rightToLeft = saved.rightToLeft.value_or(m_pages->prefersRightToLeft());
    const bool directionChanged = rightToLeft != m_rightToLeft;
    m_rightToLeft = rightToLeft;

    saveProgress();

    setErrorString({});
    Q_EMIT loaded();
    Q_EMIT currentPageChanged();
    if (directionChanged) {
        Q_EMIT rightToLeftChanged();
    }
    return true;
}

QString ComicBook::pageUrl(int index) const
{
    if (index < 0 || index >= pageCount()) {
        return {};
    }
    return QStringLiteral("image://pages/%1/%2").arg(m_bookId).arg(index);
}

QSize ComicBook::pageSize(int index) const
{
    return m_pages ? m_pages->pageSize(index) : QSize();
}

void ComicBook::nextPage()
{
    moveToSpread(spreadOf(m_currentPage) + 1);
}

void ComicBook::previousPage()
{
    moveToSpread(spreadOf(m_currentPage) - 1);
}

void ComicBook::firstPage()
{
    moveToSpread(0);
}

void ComicBook::lastPage()
{
    moveToSpread(m_spreads.size() - 1);
}

void ComicBook::setErrorString(const QString &error)
{
    if (error == m_errorString) {
        return;
    }
    m_errorString = error;
    Q_EMIT errorStringChanged();
}
