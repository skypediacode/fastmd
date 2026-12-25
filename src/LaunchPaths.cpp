#include "LaunchPaths.h"

#include <QDir>
#include <QFileInfo>

// "-x" and "/x" are switches, also unknown ones; "//server/share" is a path.
static bool isSwitch(const QString& argument)
{
    return argument.startsWith(QLatin1Char('-'))
        || (argument.startsWith(QLatin1Char('/')) && !argument.startsWith(QLatin1String("//")));
}

QStringList launchPaths(const QStringList& arguments, const QString& workingDirectory)
{
    QStringList paths;
    for (int i = 1; i < arguments.size(); ++i) {
        const QString& argument = arguments.at(i);
        if (argument.isEmpty() || argument == QLatin1String("--new-window")
            || argument == QLatin1String("--notepad"))
            continue;

        const QFileInfo info(QDir(workingDirectory), argument);
        if (info.exists()) {
            paths.append(info.absoluteFilePath());
            continue;
        }

        if (!argument.contains(QLatin1Char('*')) && !argument.contains(QLatin1Char('?'))) {
            if (!isSwitch(argument) && !info.fileName().isEmpty() && info.absoluteDir().exists())
                paths.append(info.absoluteFilePath());
            continue;
        }

        const QFileInfoList matches = info.absoluteDir().entryInfoList(
            { info.fileName() }, QDir::Files | QDir::Dirs | QDir::NoDotAndDotDot,
            QDir::Name | QDir::IgnoreCase);
        for (const QFileInfo& match : matches)
            paths.append(match.absoluteFilePath());
    }
    return paths;
}
