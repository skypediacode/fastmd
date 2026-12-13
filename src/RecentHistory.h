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

    explicit RecentHistory(int limit, QObject* parent = nullptr);
    void initialize(const QStringList& paths, const QVariantMap& metadata);
    const QList<Entry>& entries() const { return m_entries; }
    QStringList paths() const;
    QVariantMap metadata() const;
    bool hasUnpinned() const;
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
    bool m_initialized = false;
};
