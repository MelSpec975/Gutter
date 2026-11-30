// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QHash>
#include <QList>
#include <QObject>
#include <QRectF>
#include <QSet>
#include <QThreadPool>
#include <QUrl>
#include <QVariantList>

#include <optional>

class ComicBook;

/**
 * Frame-by-frame reading, exposed to QML as the "Panels" singleton.
 *
 * In panel mode the reader shows one page at a time and moves through its
 * panels in reading order, turning the page after the last one. Panels are
 * detected in the background, a page or two ahead of the reader, and kept
 * in a cache so a book only has to be analysed once. Panels you correct by
 * hand are kept separately and always win over detected ones.
 *
 * Rectangles are in page fractions (0 to 1).
 *
 * Detected panels: ~/.cache/gutter/panels/<hash>.json
 * Corrections:     ~/.local/share/gutter/panels/<hash>.json
 * Both are thrown away if the book's file changes.
 *
 * Corrections can be shared as a .gut file (JSON), which names the book by
 * a hash of its contents so it matches the same file on another computer,
 * wherever it is kept and whatever it is called:
 *
 *   {"format": "gutter-panels", "version": 1,
 *    "book": {"name": "...", "size": 1234, "sha256": "...", "pages": 24},
 *    "pages": {"3": [[x, y, w, h], ...], ...}}
 *
 * Page numbers in the file count from 1.
 */
class Panels : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool enabled READ enabled WRITE setEnabled NOTIFY enabledChanged)
    Q_PROPERTY(int page READ page NOTIFY changed)
    Q_PROPERTY(int current READ current NOTIFY changed)
    Q_PROPERTY(int count READ count NOTIFY changed)
    Q_PROPERTY(QVariantList panels READ panelList NOTIFY changed)
    Q_PROPERTY(QRectF currentRect READ currentRect NOTIFY changed)
    Q_PROPERTY(bool wholePage READ wholePage WRITE setWholePage NOTIFY changed)
    Q_PROPERTY(bool detecting READ detecting NOTIFY changed)
    Q_PROPERTY(bool edited READ edited NOTIFY changed)
    Q_PROPERTY(bool canUndo READ canUndo NOTIFY changed)
    Q_PROPERTY(bool atStart READ atStart NOTIFY changed)
    Q_PROPERTY(bool atEnd READ atEnd NOTIFY changed)
    /// Number of pages in the book with corrections, which is what exports.
    Q_PROPERTY(int editedPages READ editedPages NOTIFY changed)

public:
    enum ImportResult {
        Imported,
        /// The file is for a different book (or another copy of it).
        OtherBook,
        /// Not a panel file, or it couldn't be read.
        Unreadable,
    };
    Q_ENUM(ImportResult)

    static constexpr int PanelFileVersion = 1;

    /// Bumped whenever detection changes, so old cached results are redone.
    static constexpr int DetectorVersion = 5;

    /// Empty directories mean the default locations.
    explicit Panels(ComicBook *comic, const QString &cacheDir = {}, const QString &dataDir = {}, QObject *parent = nullptr);
    ~Panels() override;

    bool enabled() const;
    void setEnabled(bool enabled);

    /// The page the panels below belong to.
    int page() const;
    /// Index of the panel on screen, or -1 while the whole page is shown.
    int current() const;
    int count() const;
    QList<QRectF> panels() const;
    QVariantList panelList() const;
    /// The panel on screen, or the whole page.
    QRectF currentRect() const;

    /// Shows the whole page instead of the current panel, until the next move.
    bool wholePage() const;
    void setWholePage(bool whole);

    /// True while the current page's panels are being found.
    bool detecting() const;
    /// True if the current page's panels were corrected by hand.
    bool edited() const;
    bool canUndo() const;
    bool atStart() const;
    bool atEnd() const;
    int editedPages() const;

    /// Panels of @p page in reading order, if known yet.
    std::optional<QList<QRectF>> panelsFor(int page) const;

    QString cacheFile() const;
    QString editsFile() const;

    /// Moves to the next panel, turning the page after the last one. Turns
    /// pages as usual when panel mode is off.
    Q_INVOKABLE void next();
    Q_INVOKABLE void previous();

    /// Replaces the current page's panels with @p panels (rects, in reading
    /// order), as a correction that is saved and can be undone.
    Q_INVOKABLE void setPanels(const QVariantList &panels);
    void setPanels(const QList<QRectF> &panels);

    /// Drops the current page's corrections and goes back to detection.
    Q_INVOKABLE void resetPanels();
    Q_INVOKABLE void undo();

    /// Writes this book's corrections to a .gut file. Returns false (see
    /// lastError) if there are none or the file can't be written.
    Q_INVOKABLE bool exportPanels(const QUrl &file);
    /// Reads corrections from a .gut file, replacing the ones for the pages
    /// it covers; each page can be undone. A file made for another book is
    /// refused unless @p anyway. The book's name and how many pages were
    /// read are in lastImport afterwards.
    Q_INVOKABLE Panels::ImportResult importPanels(const QUrl &file, bool anyway = false);
    /// True for files that look like .gut panel files.
    Q_INVOKABLE bool isPanelFile(const QUrl &file) const;

    /// Why the last export or import failed, ready to show.
    Q_INVOKABLE QString lastError() const;
    /// Pages read by the last import.
    Q_INVOKABLE int lastImportCount() const;
    /// SHA-256 of the book's file, as hex; worked out the first time it's
    /// needed.
    QString contentHash();

Q_SIGNALS:
    void enabledChanged();
    void changed();
    /// Panels for @p page were found.
    void detected(int page);

private:
    void bookLoaded();
    void pageChanged();
    void enterPage();
    void detectAhead();
    void startDetection(int page);
    void finishDetection(int generation, int page, const QList<QRectF> &panels);
    void saveCache() const;
    void saveEdits() const;
    bool readFile(const QString &fileName, int version, QHash<int, QList<QRectF>> *pages) const;
    void writeFile(const QString &fileName, int version, const QHash<int, QList<QRectF>> &pages) const;

    struct Undo {
        int page;
        std::optional<QList<QRectF>> edited;
    };

    ComicBook *m_comic;
    QString m_cacheDir;
    QString m_dataDir;
    QThreadPool m_pool;

    bool m_enabled = false;
    QString m_bookKey;
    qint64 m_fileSize = 0;
    qint64 m_modified = 0;
    int m_generation = 0;

    QHash<int, QList<QRectF>> m_detected;
    QHash<int, QList<QRectF>> m_edited;
    QSet<int> m_running;
    QList<Undo> m_undo;
    QString m_contentHash;
    QString m_lastError;
    int m_lastImportCount = 0;

    int m_page = -1;
    int m_current = -1;
    bool m_wholePage = false;
    bool m_enterAtEnd = false;
};
