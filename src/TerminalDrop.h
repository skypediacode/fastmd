#pragma once

// Turns files dropped on the Terminal into shell input. Qt Core only, so
// TerminalDropTest can check the quoting against real shells.

#include <QString>
#include <QStringList>

namespace TerminalDrop {

// The dropped paths that can safely be typed into a shell: absolute, and free
// of control characters (a newline would execute the line).
QStringList usablePaths(const QStringList& paths);

// `paths` as space-separated arguments, converted and quoted for the shell of
// TerminalProfile `profileId`. No trailing space or newline.
QString formatForShell(const QStringList& paths, const QString& profileId);

} // namespace TerminalDrop
