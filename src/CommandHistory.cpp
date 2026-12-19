#include "CommandHistory.h"

#include <QSettings>

namespace CommandHistory {

QString settingsKey()
{
    return QStringLiteral("commandPalette/recentCommands");
}

QStringList pushed(QStringList ids, const QString& id)
{
    if (id.isEmpty())
        return ids;
    ids.removeAll(id);
    ids.prepend(id);
    ids.removeDuplicates();
    ids.removeAll(QString());
    while (ids.size() > MaxEntries)
        ids.removeLast();
    return ids;
}

QStringList load()
{
    QStringList ids = QSettings().value(settingsKey()).toStringList();
    ids.removeAll(QString());
    ids.removeDuplicates();
    while (ids.size() > MaxEntries)
        ids.removeLast();
    return ids;
}

void save(const QStringList& ids)
{
    QSettings settings;
    if (ids.isEmpty())
        settings.remove(settingsKey());
    else
        settings.setValue(settingsKey(), ids);
}

QStringList record(const QString& id)
{
    const QStringList ids = pushed(load(), id);
    save(ids);
    return ids;
}

} // namespace CommandHistory
