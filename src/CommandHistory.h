#pragma once

#include <QString>
#include <QStringList>

// Command Palette most-recently-used command ids, shared by every window.
// Read when the palette opens and written when a palette command runs; it is
// never part of readSettings()/writeSettings(), so it is not a startup key.
namespace CommandHistory {

constexpr int MaxEntries = 5;

QString settingsKey();

// `ids` with `id` moved to the front, duplicates removed, capped at MaxEntries.
QStringList pushed(QStringList ids, const QString& id);

QStringList load();
void save(const QStringList& ids);
// load() + pushed() + save(); returns the stored list.
QStringList record(const QString& id);

} // namespace CommandHistory
