#include "LinkNavigation.h"

#include "TerminalLinks.h"

#include <QDir>
#include <QFileInfo>
#include <QRegularExpression>
#include <QStringList>

#include <windows.h>
#include <shlwapi.h>

namespace LinkNavigation {
namespace {

int hexValue(QChar c)
{
    const char16_t u = c.unicode();
    if (u >= u'0' && u <= u'9') return u - u'0';
    if (u >= u'a' && u <= u'f') return u - u'a' + 10;
    if (u >= u'A' && u <= u'F') return u - u'A' + 10;
    return -1;
}

// One pass, and only over well-formed %XX: "100%.md" is a legal file name.
QString percentDecoded(const QString& text)
{
    if (!text.contains(QLatin1Char('%')))
        return text;
    QByteArray bytes;
    bytes.reserve(text.size());
    qsizetype literalFrom = 0;
    for (qsizetype i = 0; i + 2 < text.size(); ++i) {
        if (text.at(i) != QLatin1Char('%'))
            continue;
        const int high = hexValue(text.at(i + 1));
        const int low = hexValue(text.at(i + 2));
        if (high < 0 || low < 0)
            continue;
        bytes += QStringView(text).sliced(literalFrom, i - literalFrom).toUtf8();
        bytes += char(high * 16 + low);
        i += 2;
        literalFrom = i + 1;
    }
    bytes += QStringView(text).sliced(literalFrom).toUtf8();
    return QString::fromUtf8(bytes);
}

bool isDrivePath(const QString& path)
{
    return path.size() >= 3 && path.at(0).unicode() < 0x80 && path.at(0).isLetter()
        && path.at(1) == QLatin1Char(':') && path.at(2) == QLatin1Char('/');
}

QString serverOf(const QString& path)
{
    return path.startsWith(QLatin1String("//")) ? path.section(QLatin1Char('/'), 2, 2) : QString();
}

// Win32 ignores trailing dots and spaces, so "setup.exe." opens setup.exe.
QString withoutIgnoredTail(QString path)
{
    qsizetype end = path.size();
    while (end > 0 && (path.at(end - 1) == QLatin1Char('.') || path.at(end - 1) == QLatin1Char(' ')))
        --end;
    if (end > 0 && path.at(end - 1) != QLatin1Char('/'))
        path.truncate(end);
    return path;
}

bool isSafePath(const QString& path)
{
    if (!path.startsWith(QLatin1String("//")))
        return isDrivePath(path) && TerminalLinks::isSafeLocalPath(path);
    // TerminalLinks refuses every network path; past the slashes, the rest of
    // its rules apply unchanged. It refuses '?', and '.' is the other device
    // namespace.
    const QStringList parts = path.mid(2).split(QLatin1Char('/'));
    return parts.size() >= 2 && !parts.at(0).isEmpty() && parts.at(0) != QLatin1String(".")
        && !parts.at(1).isEmpty() && TerminalLinks::isSafeLocalPath(path.mid(2));
}

// Decoded path with '/' separators -> absolute path. Empty when it is unsafe;
// *needsSource when only a saved document could settle it.
QString absolutePath(QString path, const QString& sourcePath, bool* needsSource)
{
    static const QRegularExpression slashDrive(QStringLiteral("^/[A-Za-z]:/"));
    if (path.startsWith(QLatin1Char('/')) && slashDrive.match(path).hasMatch())
        path.remove(0, 1);

    if (!isDrivePath(path) && !path.startsWith(QLatin1String("//"))) {
        if (path.contains(QLatin1Char(':')))
            return {};
        const QString source = QDir::fromNativeSeparators(sourcePath);
        if (!isDrivePath(source) && !source.startsWith(QLatin1String("//"))) {
            *needsSource = true;
            return {};
        }
        if (path.startsWith(QLatin1Char('/'))) {
            path = (isDrivePath(source) ? source.left(2) : source.section(QLatin1Char('/'), 0, 3))
                + path;
        } else {
            path = source.left(source.lastIndexOf(QLatin1Char('/')) + 1) + path;
        }
    }
    path = withoutIgnoredTail(QDir::cleanPath(path));
    return isSafePath(path) ? path : QString();
}

Target localTarget(const QString& href, const QString& sourcePath)
{
    Target target;
    QString text = href;
    text.replace(QLatin1String("%5C"), QLatin1String("/"), Qt::CaseInsensitive);
    text.replace(QLatin1Char('\\'), QLatin1Char('/'));

    QString pathPart = text;
    const qsizetype hash = text.indexOf(QLatin1Char('#'));
    if (hash >= 0) {
        pathPart.truncate(hash);
        target.fragment = percentDecoded(href.mid(href.indexOf(QLatin1Char('#')) + 1));
    }
    // '?' cannot appear in a Windows file name, so a raw one starts a query.
    if (const qsizetype query = pathPart.indexOf(QLatin1Char('?')); query >= 0)
        pathPart.truncate(query);
    if (pathPart.isEmpty())
        return target;

    bool needsSource = false;
    target.path = absolutePath(percentDecoded(pathPart), sourcePath, &needsSource);
    if (needsSource) {
        target.kind = Target::Kind::NeedsSource;
        return target;
    }
    if (target.path.isEmpty())
        return target;
    if (hash >= 0)
        target.literalPath = absolutePath(percentDecoded(text), sourcePath, &needsSource);

    const QString server = serverOf(target.path);
    if (server.compare(serverOf(QDir::fromNativeSeparators(sourcePath)), Qt::CaseInsensitive) != 0)
        target.foreignServer = server;
    target.kind = Target::Kind::Local;
    return target;
}

// file:///C:/x, file:/C:/x, file://localhost/C:/x, file://server/share/x and
// the common file://C:/x mistake, reduced to a still-encoded path.
QString pathOfFileUrl(QString rest)
{
    rest.replace(QLatin1Char('\\'), QLatin1Char('/'));
    if (!rest.startsWith(QLatin1String("//")))
        return rest;
    const qsizetype slash = rest.indexOf(QLatin1Char('/'), 2);
    const QString host = rest.mid(2, slash < 0 ? -1 : slash - 2);
    if (host.isEmpty() || host.compare(QLatin1String("localhost"), Qt::CaseInsensitive) == 0)
        return slash < 0 ? QString() : rest.mid(slash);
    return host.endsWith(QLatin1Char(':')) ? rest.mid(2) : rest;
}

// CommonMark turns the "\\" of \\server\share into one backslash, so a single
// leading one followed by two components is still a UNC path.
bool isUnescapedUnc(QString text)
{
    text.replace(QLatin1String("%5C"), QLatin1String("\\"), Qt::CaseInsensitive);
    return text.size() > 2 && text.at(0) == QLatin1Char('\\') && text.at(1) != QLatin1Char('\\')
        && text.indexOf(QLatin1Char('\\'), 2) > 0;
}

Target webTarget(const QUrl& url)
{
    Target target;
    if (TerminalLinks::isAllowedWebUrl(url)) {
        target.kind = Target::Kind::Web;
        target.url = url;
    }
    return target;
}

} // namespace

Target classify(const QString& href, const QString& sourcePath)
{
    Target target;
    const QString text = href.trimmed();
    if (text.isEmpty())
        return target;
    for (const QChar c : text) {
        if (c.unicode() < 0x20 || c.unicode() == 0x7f)
            return target;
    }

    if (text.startsWith(QLatin1Char('#'))) {
        target.fragment = percentDecoded(text.mid(1));
        if (!target.fragment.isEmpty())
            target.kind = Target::Kind::Anchor;
        return target;
    }
    if (text.startsWith(QLatin1String("//")))
        return webTarget(QUrl(QStringLiteral("https:") + text));

    // Two or more characters: a one-letter "scheme" is a drive.
    static const QRegularExpression schemeRe(QStringLiteral("^([A-Za-z][A-Za-z0-9+.-]+):"));
    if (const QRegularExpressionMatch match = schemeRe.match(text); match.hasMatch()) {
        const QString scheme = match.captured(1).toLower();
        if (scheme == QLatin1String("file"))
            return localTarget(pathOfFileUrl(text.mid(match.capturedEnd())), sourcePath);
        if (scheme == QLatin1String("http") || scheme == QLatin1String("https")
            || scheme == QLatin1String("mailto"))
            return webTarget(QUrl(text));
        target.kind = Target::Kind::Blocked;
        return target;
    }
    return localTarget(isUnescapedUnc(text) ? QLatin1Char('\\') + text : text, sourcePath);
}

QString describe(const Target& target)
{
    switch (target.kind) {
    case Target::Kind::Web:
        return target.url.toDisplayString();
    case Target::Kind::Anchor:
        return QLatin1Char('#') + target.fragment;
    case Target::Kind::Local:
        return QDir::toNativeSeparators(target.path)
            + (target.fragment.isEmpty() ? QString() : QLatin1Char('#') + target.fragment);
    default:
        return {};
    }
}

Found probe(Target& target)
{
    const auto look = [](const QString& path) {
        const QFileInfo info(path);
        // QFileInfo follows .lnk files; the shortcut itself is the target here.
        if (TerminalLinks::isShellShortcut(path))
            return info.exists() || info.isSymLink() ? Found::File : Found::Missing;
        return info.isDir() ? Found::Directory : info.exists() ? Found::File : Found::Missing;
    };
    const Found found = look(target.path);
    if (found != Found::Missing || target.literalPath.isEmpty())
        return found;
    const Found literal = look(target.literalPath);
    if (literal != Found::Missing) {
        target.path = target.literalPath;
        target.fragment.clear();
    }
    return literal;
}

bool isRemote(const QString& path)
{
    if (!isDrivePath(path))
        return true;
    const QString root = QDir::toNativeSeparators(path.left(3));
    return GetDriveTypeW(reinterpret_cast<LPCWSTR>(root.utf16())) == DRIVE_REMOTE;
}

bool isProgram(const QString& path)
{
    const QString effective = withoutIgnoredTail(path);
    if (TerminalLinks::isShellShortcut(effective))
        return true;
    const QString suffix = QFileInfo(effective).suffix().toLower();
    if (suffix.isEmpty())
        return false;
    // What installers and interpreters register for and Windows' list omits.
    static const QStringList extra{
        QStringLiteral("appinstaller"), QStringLiteral("application"), QStringLiteral("appx"),
        QStringLiteral("appxbundle"), QStringLiteral("jar"), QStringLiteral("jnlp"),
        QStringLiteral("msix"), QStringLiteral("msixbundle"), QStringLiteral("pl"),
        QStringLiteral("ps1"), QStringLiteral("psm1"), QStringLiteral("py"),
        QStringLiteral("pyc"), QStringLiteral("pyw"), QStringLiteral("pyz"),
        QStringLiteral("rb"), QStringLiteral("sh"), QStringLiteral("wsb"),
        QStringLiteral("xll"),
    };
    const QString dotted = QLatin1Char('.') + suffix;
    return extra.contains(suffix)
        || AssocIsDangerous(reinterpret_cast<LPCWSTR>(dotted.utf16()))
        || qEnvironmentVariable("PATHEXT").split(QLatin1Char(';'))
               .contains(dotted, Qt::CaseInsensitive);
}

FileAction fileAction(const QString& path, bool nativelySupported, bool preferDefaultApplication)
{
    if (TerminalLinks::isShellShortcut(path))
        return FileAction::RevealInExplorer;
    if (nativelySupported && !preferDefaultApplication)
        return FileAction::OpenInFastMD;
    return isProgram(path) ? FileAction::RevealInExplorer : FileAction::OpenWithDefaultApplication;
}

} // namespace LinkNavigation
