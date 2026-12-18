#include "RecentHistory.h"

#include <QDir>
#include <algorithm>

int RecentHistory::boundedLimit(int limit)
{
    return qBound(MinimumLimit, limit, MaximumLimit);
}

int RecentHistory::boundedDisplayLimit(int displayLimit, int limit)
{
    return qBound(MinimumLimit, displayLimit, boundedLimit(limit));
}

RecentHistory::RecentHistory(int limit, QObject* parent)
    : QObject(parent), m_limit(limit), m_displayLimit(limit)
{
}

void RecentHistory::setLimits(int limit, int displayLimit)
{
    limit = boundedLimit(limit);
    displayLimit = boundedDisplayLimit(displayLimit, limit);
    if (limit == m_limit && displayLimit == m_displayLimit)
        return;
    m_limit = limit;
    m_displayLimit = displayLimit;
    const qsizetype before = m_entries.size();
    trim();
    // Before initialize() nothing shows the list, and a change signal would
    // persist it while it is still empty.
    if (m_initialized || m_entries.size() != before)
        emit changed();
}

QList<RecentHistory::Entry> RecentHistory::displayEntries() const
{
    QList<Entry> result;
    int unpinned = 0;
    for (bool pinned : {true, false}) {
        for (const Entry& entry : m_entries) {
            if (entry.pinned != pinned || (!pinned && ++unpinned > m_displayLimit))
                continue;
            result.append(entry);
        }
    }
    return result;
}

QString RecentHistory::normalized(const QString& path)
{
    return path.isEmpty() ? QString() : QDir::cleanPath(QDir::fromNativeSeparators(path));
}

QString RecentHistory::key(const QString& path)
{
    return normalized(path).toCaseFolded();
}

qsizetype RecentHistory::indexOf(const QString& path) const
{
    const QString match = key(path);
    for (qsizetype i = 0; i < m_entries.size(); ++i) {
        if (key(m_entries.at(i).path) == match)
            return i;
    }
    return -1;
}

void RecentHistory::initialize(const QStringList& paths, const QVariantMap& metadata)
{
    if (m_initialized)
        return;
    m_initialized = true;
    for (const QString& path : paths) {
        if (path.isEmpty() || indexOf(path) >= 0)
            continue;
        const QVariantMap values = metadata.value(key(path)).toMap();
        m_entries.append({normalized(path), values.value(QStringLiteral("accessed")).toDateTime(),
                          values.value(QStringLiteral("pinned")).toBool()});
    }
    // Legacy order is already MRU. Keep it when neither entry has a timestamp.
    std::stable_sort(m_entries.begin(), m_entries.end(), [](const Entry& a, const Entry& b) {
        return a.accessed.isValid() && (!b.accessed.isValid() || a.accessed > b.accessed);
    });
    trim();
}

QStringList RecentHistory::paths() const
{
    QStringList result;
    for (bool pinned : {true, false}) {
        for (const Entry& entry : m_entries) {
            if (entry.pinned == pinned)
                result.append(entry.path);
        }
    }
    return result;
}

QVariantMap RecentHistory::metadata() const
{
    QVariantMap result;
    for (const Entry& entry : m_entries) {
        if (entry.accessed.isValid() || entry.pinned)
            result.insert(key(entry.path), QVariantMap{
                {QStringLiteral("accessed"), entry.accessed},
                {QStringLiteral("pinned"), entry.pinned}
            });
    }
    return result;
}

bool RecentHistory::hasUnpinned() const
{
    return std::any_of(m_entries.cbegin(), m_entries.cend(), [](const Entry& entry) {
        return !entry.pinned;
    });
}

void RecentHistory::trim()
{
    int unpinned = 0;
    m_entries.removeIf([this, &unpinned](const Entry& entry) {
        return !entry.pinned && ++unpinned > m_limit;
    });
}

void RecentHistory::add(const QString& path)
{
    if (path.isEmpty())
        return;
    const qsizetype index = indexOf(path);
    const bool pinned = index >= 0 && m_entries.takeAt(index).pinned;
    m_entries.prepend({normalized(path), QDateTime::currentDateTimeUtc(), pinned});
    trim();
    emit changed();
}

void RecentHistory::rename(const QString& oldPath, const QString& newPath)
{
    qsizetype from = indexOf(oldPath);
    if (from < 0 || newPath.isEmpty())
        return;
    const qsizetype to = indexOf(newPath);
    if (to >= 0 && to != from) {
        const qsizetype first = qMin(to, from);
        const Entry duplicate = m_entries.takeAt(qMax(to, from));
        m_entries[first].pinned |= duplicate.pinned;
        from = first;
    }
    m_entries[from].path = normalized(newPath);
    emit changed();
}

void RecentHistory::setPinned(const QString& path, bool pinned)
{
    const qsizetype index = indexOf(path);
    if (index < 0 || m_entries.at(index).pinned == pinned)
        return;
    m_entries[index].pinned = pinned;
    trim();
    emit changed();
}

void RecentHistory::remove(const QString& path)
{
    const qsizetype index = indexOf(path);
    if (index < 0)
        return;
    m_entries.removeAt(index);
    emit changed();
}

void RecentHistory::clear()
{
    if (m_entries.removeIf([](const Entry& entry) { return !entry.pinned; }))
        emit changed();
}
