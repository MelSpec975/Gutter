// SPDX-License-Identifier: GPL-3.0-or-later
#include "comicbook.h"

#include "archivereader.h"
#include "pageimageprovider.h"

#include <QFileInfo>

ComicBook::ComicBook(PageImageProvider *provider, QObject *parent)
    : QObject(parent)
    , m_provider(provider)
{
}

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
    return !m_pages.isEmpty();
}

QString ComicBook::errorString() const
{
    return m_errorString;
}

int ComicBook::pageCount() const
{
    return m_pages.size();
}

int ComicBook::currentPage() const
{
    return m_currentPage;
}

int ComicBook::bookId() const
{
    return m_bookId;
}

QStringList ComicBook::pages() const
{
    return m_pages;
}

void ComicBook::setCurrentPage(int page)
{
    if (m_pages.isEmpty()) {
        return;
    }
    page = qBound(0, page, int(m_pages.size()) - 1);
    if (page == m_currentPage) {
        return;
    }
    m_currentPage = page;
    Q_EMIT currentPageChanged();
}

bool ComicBook::canOpen(const QUrl &url)
{
    static const QStringList extensions = {
        QStringLiteral("cbz"),
        QStringLiteral("zip"),
        QStringLiteral("cbr"),
        QStringLiteral("rar"),
        QStringLiteral("cb7"),
        QStringLiteral("7z"),
        QStringLiteral("cbt"),
        QStringLiteral("tar"),
    };
    return url.isLocalFile() && extensions.contains(QFileInfo(url.toLocalFile()).suffix().toLower());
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
    const QStringList pages = ArchiveReader::listPages(path, &error);
    if (pages.isEmpty()) {
        setErrorString(tr("Could not open %1: %2").arg(QFileInfo(path).fileName(), error));
        return false;
    }

    m_source = url;
    m_title = QFileInfo(path).completeBaseName();
    m_pages = pages;
    m_currentPage = 0;
    ++m_bookId;
    if (m_provider) {
        m_provider->setBook(m_bookId, path, m_pages);
    }

    setErrorString({});
    Q_EMIT loaded();
    Q_EMIT currentPageChanged();
    return true;
}

QString ComicBook::pageUrl(int index) const
{
    if (index < 0 || index >= m_pages.size()) {
        return {};
    }
    return QStringLiteral("image://pages/%1/%2").arg(m_bookId).arg(index);
}

void ComicBook::nextPage()
{
    setCurrentPage(m_currentPage + 1);
}

void ComicBook::previousPage()
{
    setCurrentPage(m_currentPage - 1);
}

void ComicBook::firstPage()
{
    setCurrentPage(0);
}

void ComicBook::lastPage()
{
    setCurrentPage(m_pages.size() - 1);
}

void ComicBook::setErrorString(const QString &error)
{
    if (error == m_errorString) {
        return;
    }
    m_errorString = error;
    Q_EMIT errorStringChanged();
}
