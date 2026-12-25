#pragma once

#include <QStringList>

// The files and folders named on the command line, as absolute paths. A file
// that does not exist is included when its folder does, so that the window can
// offer to create it. `arguments` includes argv[0].
QStringList launchPaths(const QStringList& arguments, const QString& workingDirectory);
