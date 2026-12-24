#include "TerminalDrop.h"

#include <QDir>

namespace TerminalDrop {

namespace {

bool isDrivePath(const QString& path)
{
    return path.size() >= 3 && path.at(0).isLetter() && path.at(1) == QLatin1Char(':')
        && (path.at(2) == QLatin1Char('\\') || path.at(2) == QLatin1Char('/'));
}

bool isUncPath(const QString& path)
{
    return path.startsWith(QLatin1String("\\\\")) || path.startsWith(QLatin1String("//"));
}

bool needsQuoting(const QString& text, QLatin1String punctuation)
{
    for (const QChar c : text) {
        if (!c.isLetterOrNumber() && !punctuation.contains(c))
            return true;
    }
    return false;
}

// PowerShell treats the typographic single quotes as quote characters too.
QString quotePowerShell(const QString& path)
{
    if (!needsQuoting(path, QLatin1String("\\:._-~")))
        return path;
    QString quoted(QLatin1Char('\''));
    for (const QChar c : path) {
        const ushort code = c.unicode();
        if (code == '\'' || (code >= 0x2018 && code <= 0x201B))
            quoted += c;
        quoted += c;
    }
    return quoted + QLatin1Char('\'');
}

// cmd expands %NAME% even inside double quotes, and an interactive prompt has no
// %% escape: each percent sign goes outside the quotes behind a caret. So do the
// backslashes before it, which would otherwise escape the closing quote.
QString quoteCmd(const QString& path)
{
    if (!needsQuoting(path, QLatin1String("\\:._-~")))
        return path;
    QStringList pieces = path.split(QLatin1Char('%'));
    for (QString& piece : pieces) {
        qsizetype end = piece.size();
        while (end > 0 && piece.at(end - 1) == QLatin1Char('\\'))
            --end;
        if (end > 0)
            piece = QLatin1Char('"') + piece.left(end) + QLatin1Char('"') + piece.mid(end);
    }
    return pieces.join(QLatin1String("^%"));
}

QString quotePosix(const QString& path)
{
    if (!needsQuoting(path, QLatin1String("/:._-~")))
        return path;
    QString escaped = path;
    escaped.replace(QLatin1Char('\''), QLatin1String("'\\''"));
    return QLatin1Char('\'') + escaped + QLatin1Char('\'');
}

QString driveToPosix(const QString& path, const QString& mountRoot)
{
    return mountRoot + path.at(0).toLower() + QDir::fromNativeSeparators(path.mid(2));
}

QString toGitBash(const QString& path)
{
    return isDrivePath(path) ? driveToPosix(path, QStringLiteral("/"))
                             : QDir::fromNativeSeparators(path);
}

// A network share has no name inside WSL, so it is left as Windows wrote it.
QString toWsl(const QString& path, const QString& distribution)
{
    if (isDrivePath(path))
        return driveToPosix(path, QStringLiteral("/mnt/"));
    const QString forward = QDir::fromNativeSeparators(path);
    const QString server = forward.section(QLatin1Char('/'), 2, 2);
    if ((server.compare(QLatin1String("wsl$"), Qt::CaseInsensitive) == 0
         || server.compare(QLatin1String("wsl.localhost"), Qt::CaseInsensitive) == 0)
        && forward.section(QLatin1Char('/'), 3, 3).compare(distribution, Qt::CaseInsensitive) == 0) {
        return QLatin1Char('/') + forward.section(QLatin1Char('/'), 4);
    }
    return path;
}

QString formatOne(const QString& path, const QString& profileId)
{
    // Also drops a trailing separator, which would escape a closing quote.
    const QString native = QDir::toNativeSeparators(QDir::cleanPath(path));
    if (profileId == QLatin1String("pwsh") || profileId == QLatin1String("powershell"))
        return quotePowerShell(native);
    if (profileId == QLatin1String("gitbash"))
        return quotePosix(toGitBash(native));
    if (profileId.startsWith(QLatin1String("wsl:")))
        return quotePosix(toWsl(native, profileId.mid(4)));
    return quoteCmd(native);
}

} // namespace

QStringList usablePaths(const QStringList& paths)
{
    QStringList usable;
    for (const QString& path : paths) {
        if (!isDrivePath(path) && !isUncPath(path))
            continue;
        bool hasControl = false;
        for (const QChar c : path)
            hasControl = hasControl || c.category() == QChar::Other_Control;
        if (!hasControl)
            usable.append(path);
    }
    return usable;
}

QString formatForShell(const QStringList& paths, const QString& profileId)
{
    QStringList arguments;
    arguments.reserve(paths.size());
    for (const QString& path : paths)
        arguments.append(formatOne(path, profileId));
    return arguments.join(QLatin1Char(' '));
}

} // namespace TerminalDrop
