// SPDX-License-Identifier: GPL-3.0-or-later
#include "progressstore.h"

#include <QCryptographicHash>
#include <QDateTime>
#include <QFileInfo>
#include <QStandardPaths>

namespace
{

QString defaultFileName()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + QStringLiteral("/gutter/progress.ini");
}

} // namespace

ProgressStore::ProgressStore(const QString &fileName, QObject *parent)
    : QObject(parent)
    , m_settings(fileName.isEmpty() ? defaultFileName() : fileName, QSettings::IniFormat)
{
}

QString ProgressStore::fileName() const
{
    return m_settings.fileName();
}

QString ProgressStore::keyFor(const QString &bookPath)
{
    // Paths can contain characters QSettings treats specially, so key on a
    // hash and keep the readable path inside the group.
    const QString canonical = QFileInfo(bookPath).absoluteFilePath();
    return QString::fromLatin1(QCryptographicHash::hash(canonical.toUtf8(), QCryptographicHash::Sha1).toHex());
}

ProgressStore::Entry ProgressStore::load(const QString &bookPath) const
{
    Entry entry;
    m_settings.beginGroup(keyFor(bookPath));
    entry.page = qMax(0, m_settings.value(QStringLiteral("page"), 0).toInt());
    entry.pageCount = qMax(0, m_settings.value(QStringLiteral("pageCount"), 0).toInt());
    entry.read = m_settings.value(QStringLiteral("read"), false).toBool();
    entry.lastRead = QDateTime::fromString(m_settings.value(QStringLiteral("lastRead")).toString(), Qt::ISODate);
    if (m_settings.contains(QStringLiteral("rightToLeft"))) {
        entry.rightToLeft = m_settings.value(QStringLiteral("rightToLeft")).toBool();
    }
    m_settings.endGroup();
    return entry;
}

void ProgressStore::savePage(const QString &bookPath, int page, int pageCount)
{
    m_settings.beginGroup(keyFor(bookPath));
    m_settings.setValue(QStringLiteral("path"), QFileInfo(bookPath).absoluteFilePath());
    m_settings.setValue(QStringLiteral("page"), page);
    if (pageCount > 0) {
        m_settings.setValue(QStringLiteral("pageCount"), pageCount);
    }
    m_settings.setValue(QStringLiteral("lastRead"), QDateTime::currentDateTimeUtc().toString(Qt::ISODate));
    m_settings.endGroup();
    Q_EMIT changed(bookPath);
}

void ProgressStore::setRead(const QString &bookPath, bool read)
{
    m_settings.beginGroup(keyFor(bookPath));
    m_settings.setValue(QStringLiteral("path"), QFileInfo(bookPath).absoluteFilePath());
    m_settings.setValue(QStringLiteral("read"), read);
    if (!read) {
        m_settings.setValue(QStringLiteral("page"), 0);
    }
    m_settings.endGroup();
    Q_EMIT changed(bookPath);
}

void ProgressStore::saveRightToLeft(const QString &bookPath, bool rightToLeft)
{
    m_settings.beginGroup(keyFor(bookPath));
    m_settings.setValue(QStringLiteral("path"), QFileInfo(bookPath).absoluteFilePath());
    m_settings.setValue(QStringLiteral("rightToLeft"), rightToLeft);
    m_settings.endGroup();
    Q_EMIT changed(bookPath);
}
