// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QObject>
#include <QStringList>
#include <QUrl>

class PageImageProvider;

/**
 * The comic that is currently open, exposed to QML as the "Comic" singleton.
 *
 * Opening a file lists its pages; the pages themselves are decoded on demand
 * by PageImageProvider. Navigation is index based and clamped to the book.
 */
class ComicBook : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QUrl source READ source NOTIFY loaded)
    Q_PROPERTY(QString title READ title NOTIFY loaded)
    Q_PROPERTY(bool isOpen READ isOpen NOTIFY loaded)
    Q_PROPERTY(QString errorString READ errorString NOTIFY errorStringChanged)
    Q_PROPERTY(int pageCount READ pageCount NOTIFY loaded)
    Q_PROPERTY(int currentPage READ currentPage WRITE setCurrentPage NOTIFY currentPageChanged)
    Q_PROPERTY(int bookId READ bookId NOTIFY loaded)

public:
    explicit ComicBook(PageImageProvider *provider = nullptr, QObject *parent = nullptr);

    QUrl source() const;
    QString title() const;
    bool isOpen() const;
    QString errorString() const;
    int pageCount() const;
    int currentPage() const;
    int bookId() const;
    QStringList pages() const;

    void setCurrentPage(int page);

    /// Opens a comic archive. Returns false and sets errorString on failure,
    /// leaving any previously open book untouched.
    Q_INVOKABLE bool open(const QUrl &url);

    /// URL QML can hand to an Image for page @p index ("" if out of range).
    Q_INVOKABLE QString pageUrl(int index) const;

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

private:
    void setErrorString(const QString &error);

    PageImageProvider *m_provider = nullptr;
    QUrl m_source;
    QString m_title;
    QString m_errorString;
    QStringList m_pages;
    int m_currentPage = 0;
    int m_bookId = 0;
};
