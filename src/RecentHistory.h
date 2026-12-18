#pragma once

#include <QDateTime>
#include <QObject>
#include <QStringList>
#include <QVariantMap>
#include <QList>

class RecentHistory : public QObject {
    Q_OBJECT
public:
    struct Entry {
        QString path;
        QDateTime accessed;
        bool pinned = false;
    };

    static constexpr int DefaultLimit = 12;
    static constexpr int MinimumLimit = 1;
    static constexpr int MaximumLimit = 50;
    // Clamps a history limit, and a Start Page limit to that history limit.
    static int boundedLimit(int limit);
    static int boundedDisplayLimit(int displayLimit, int limit);

    explicit RecentHistory(int limit, QObject* parent = nullptr);
    void initialize(const QStringList& paths, const QVariantMap& metadata);
    const QList<Entry>& entries() const { return m_entries; }
    QStringList paths() const;
    QVariantMap metadata() const;
    bool hasUnpinned() const;
    // Both limits count unpinned entries only; pinned entries are always kept
    // and always shown. The display limit only hides entries on the Start Page.
    int limit() const { return m_limit; }
    int displayLimit() const { return m_displayLimit; }
    void setLimits(int limit, int displayLimit);
    QList<Entry> displayEntries() const;
    void add(const QString& path);
    void rename(const QString& oldPath, const QString& newPath);
    void setPinned(const QString& path, bool pinned);
    void remove(const QString& path);
    void clear();

signals:
    void changed();

private:
    static QString normalized(const QString& path);
    static QString key(const QString& path);
    qsizetype indexOf(const QString& path) const;
    void trim();

    QList<Entry> m_entries;
    int m_limit;
    int m_displayLimit;
    bool m_initialized = false;
};
