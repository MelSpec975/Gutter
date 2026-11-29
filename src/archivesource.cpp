// SPDX-License-Identifier: GPL-3.0-or-later
#include "archivesource.h"

#include "archivereader.h"
#include "imagedecoder.h"

#include <QSet>
#include <QXmlStreamReader>

namespace
{

// Enough of a file to hold the image header for practically every JPEG,
// PNG and WebP, including JPEGs with large embedded colour profiles.
constexpr qint64 HeaderBytes = 128 * 1024;

// Fallback for pages whose size can't be read: a standard US comic page.
const QSize DefaultPageSize(1988, 3056);

QString findComicInfo(const QStringList &entries)
{
    for (const QString &name : entries) {
        if (name.compare(QLatin1String("ComicInfo.xml"), Qt::CaseInsensitive) == 0) {
            return name;
        }
    }
    return {};
}

// ComicInfo.xml marks manga with <Manga>YesAndRightToLeft</Manga>.
bool comicInfoSaysRightToLeft(const QByteArray &xml)
{
    QXmlStreamReader reader(xml);
    while (!reader.atEnd()) {
        reader.readNext();
        if (reader.isStartElement() && reader.name() == QLatin1String("Manga")) {
            return reader.readElementText().trimmed().compare(QLatin1String("YesAndRightToLeft"), Qt::CaseInsensitive) == 0;
        }
    }
    return false;
}

} // namespace

ArchiveSource::ArchiveSource(const QString &path, const QStringList &entries)
    : m_path(path)
    , m_entries(entries)
{
}

std::shared_ptr<ArchiveSource> ArchiveSource::open(const QString &path, QString *error)
{
    const QStringList pages = ArchiveReader::listPages(path, error);
    if (pages.isEmpty()) {
        return nullptr;
    }
    std::shared_ptr<ArchiveSource> source(new ArchiveSource(path, pages));
    source->readPageSizes();

    const QString comicInfo = findComicInfo(ArchiveReader::listEntries(path));
    if (!comicInfo.isEmpty()) {
        source->m_rightToLeft = comicInfoSaysRightToLeft(ArchiveReader::readEntry(path, comicInfo));
    }
    return source;
}

std::shared_ptr<ArchiveSource> ArchiveSource::fromEntries(const QString &path, const QStringList &entries)
{
    std::shared_ptr<ArchiveSource> source(new ArchiveSource(path, entries));
    source->readPageSizes();
    return source;
}

void ArchiveSource::readPageSizes()
{
    // One pass reads just the start of every page to get its dimensions.
    const QSet<QString> names(m_entries.cbegin(), m_entries.cend());
    const QHash<QString, QByteArray> heads = ArchiveReader::readEntries(m_path, names, HeaderBytes);

    QSet<QString> missing;
    m_pageSizes.clear();
    m_pageSizes.reserve(m_entries.size());
    for (const QString &name : std::as_const(m_entries)) {
        const QSize size = ImageDecoder::probeSize(heads.value(name));
        m_pageSizes.append(size);
        if (!size.isValid()) {
            missing.insert(name);
        }
    }

    // Rare: the header is further in (huge metadata). Read those in full.
    if (!missing.isEmpty()) {
        const QHash<QString, QByteArray> whole = ArchiveReader::readEntries(m_path, missing);
        for (int i = 0; i < m_entries.size(); ++i) {
            if (!m_pageSizes.at(i).isValid()) {
                const QSize size = ImageDecoder::probeSize(whole.value(m_entries.at(i)));
                m_pageSizes[i] = size.isValid() ? size : DefaultPageSize;
            }
        }
    }
}

void ArchiveSource::setPrefersRightToLeft(bool rightToLeft)
{
    m_rightToLeft = rightToLeft;
}

QStringList ArchiveSource::entries() const
{
    return m_entries;
}

QImage ArchiveSource::image(int index, const QSize &requestedSize, QSize *fullSize) const
{
    if (index < 0 || index >= m_entries.size()) {
        return {};
    }
    const QString &entry = m_entries.at(index);
    return ImageDecoder::decode(ArchiveReader::readEntry(m_path, entry), requestedSize, fullSize, entry);
}
