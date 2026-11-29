// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QList>
#include <QObject>
#include <QSize>
#include <QUrl>

#include <memory>

class PageImageProvider;
class PageSource;
class ProgressStore;

/**
 * The book that is currently open, exposed to QML as the "Comic" singleton.
 *
 * Opening a file reads its page list and sizes; the pages themselves are
 * rendered on demand by PageImageProvider. In two-page mode the book is laid
 * out as "spreads" of one or two pages, and navigation moves a spread at a
 * time. currentPage is always the first page (in reading order) of the
 * spread on screen.
 */
class ComicBook : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QUrl source READ source NOTIFY loaded)
    Q_PROPERTY(QString title READ title NOTIFY loaded)
    Q_PROPERTY(bool isOpen READ isOpen NOTIFY loaded)
    Q_PROPERTY(bool isScalable READ isScalable NOTIFY loaded)
    Q_PROPERTY(QString errorString READ errorString NOTIFY errorStringChanged)
    Q_PROPERTY(int pageCount READ pageCount NOTIFY loaded)
    Q_PROPERTY(int currentPage READ currentPage WRITE setCurrentPage NOTIFY currentPageChanged)
    Q_PROPERTY(int bookId READ bookId NOTIFY loaded)
    Q_PROPERTY(bool twoPageMode READ twoPageMode WRITE setTwoPageMode NOTIFY twoPageModeChanged)
    Q_PROPERTY(bool rightToLeft READ rightToLeft WRITE setRightToLeft NOTIFY rightToLeftChanged)
    Q_PROPERTY(QList<int> visiblePages READ visiblePages NOTIFY currentPageChanged)
    Q_PROPERTY(QString pageLabel READ pageLabel NOTIFY currentPageChanged)
    Q_PROPERTY(bool atStart READ atStart NOTIFY currentPageChanged)
    Q_PROPERTY(bool atEnd READ atEnd NOTIFY currentPageChanged)

public:
    explicit ComicBook(PageImageProvider *provider = nullptr, ProgressStore *progress = nullptr, QObject *parent = nullptr);
    ~ComicBook() override;

    QUrl source() const;
    QString title() const;
    bool isOpen() const;
    bool isScalable() const;
    QString errorString() const;
    int pageCount() const;
    int currentPage() const;
    int bookId() const;
    bool twoPageMode() const;
    bool rightToLeft() const;
    bool atStart() const;
    bool atEnd() const;

    /// Pages on screen, in reading order (one or two).
    QList<int> visiblePages() const;

    /// "7" or "4–5": the pages on screen, counting from 1.
    QString pageLabel() const;

    /// Moves to the spread containing @p page.
    void setCurrentPage(int page);
    void setTwoPageMode(bool enabled);

    /// Shows one page at a time whatever twoPageMode says (for panel
    /// reading), without changing the saved preference.
    void setSinglePage(bool single);

    /// The open book's pages, for background work such as panel detection.
    std::shared_ptr<PageSource> pageSource() const;

    /// Path of the open book, or empty.
    QString filePath() const;

    /// Sets the reading direction and remembers it for this book.
    void setRightToLeft(bool rightToLeft);

    /// Opens a comic archive, PDF or EPUB. Returns false and sets errorString
    /// on failure, leaving any previously open book untouched.
    Q_INVOKABLE bool open(const QUrl &url);

    /// URL QML can hand to an Image for page @p index ("" if out of range).
    Q_INVOKABLE QString pageUrl(int index) const;

    /// Size of page @p index at 100% zoom.
    Q_INVOKABLE QSize pageSize(int index) const;

    /// True if page @p index is wider than it is tall (a double-page spread
    /// stored as one image), which is always shown on its own.
    Q_INVOKABLE bool isWidePage(int index) const;

    /// Returns true if @p url looks like a file Gutter can open.
    Q_INVOKABLE static bool canOpen(const QUrl &url);

    Q_INVOKABLE void nextPage();
    Q_INVOKABLE void previousPage();
    Q_INVOKABLE void firstPage();
    Q_INVOKABLE void lastPage();

Q_SIGNALS:
    void loaded();
    void currentPageChanged();
    void errorStringChanged();
    void twoPageModeChanged();
    void rightToLeftChanged();

private:
    void setErrorString(const QString &error);
    void rebuildSpreads();
    int spreadOf(int page) const;
    void moveToSpread(int spread);
    void saveProgress();

    PageImageProvider *m_provider = nullptr;
    ProgressStore *m_progress = nullptr;
    std::shared_ptr<PageSource> m_pages;
    QUrl m_source;
    QString m_title;
    QString m_errorString;
    int m_currentPage = 0;
    int m_bookId = 0;
    bool m_twoPageMode = false;
    bool m_singlePage = false;
    bool m_rightToLeft = false;

    // Each spread is the list of its pages in reading order; m_spreadOfPage
    // maps a page back to its spread.
    QList<QList<int>> m_spreads;
    QList<int> m_spreadOfPage;
};
