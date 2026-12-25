#include "LinkNavigation.h"

#include "TerminalLinks.h"

#include <QDir>
#include <QFileInfo>
#include <QHash>
#include <QRegularExpression>
#include <QStringList>

#include <windows.h>
#include <shlwapi.h>
#include <winioctl.h>

#include <cstring>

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
    // "..", after the '#', could otherwise lead away from the server asked about.
    if (serverOf(target.literalPath).compare(server, Qt::CaseInsensitive) != 0)
        target.literalPath.clear();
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

// Where a symbolic link or junction points, read without following it; empty
// for anything else. Not QFileInfo: resolving the link is what must not happen.
QString linkTarget(const QString& path)
{
    const QString native = QDir::toNativeSeparators(path);
    const auto* name = reinterpret_cast<LPCWSTR>(native.utf16());
    const DWORD attributes = GetFileAttributesW(name);
    if (attributes == INVALID_FILE_ATTRIBUTES || !(attributes & FILE_ATTRIBUTE_REPARSE_POINT))
        return {};
    const HANDLE handle = CreateFileW(name, 0, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
        nullptr, OPEN_EXISTING, FILE_FLAG_OPEN_REPARSE_POINT | FILE_FLAG_BACKUP_SEMANTICS, nullptr);
    if (handle == INVALID_HANDLE_VALUE)
        return {};
    QByteArray data(MAXIMUM_REPARSE_DATA_BUFFER_SIZE, '\0');
    DWORD size = 0;
    const BOOL ok = DeviceIoControl(handle, FSCTL_GET_REPARSE_POINT, nullptr, 0,
                                    data.data(), DWORD(data.size()), &size, nullptr);
    CloseHandle(handle);
    // REPARSE_DATA_BUFFER, which only the driver kit declares.
    ULONG tag = 0;
    USHORT offset = 0;
    USHORT length = 0;
    if (!ok || size < 16)
        return {};
    std::memcpy(&tag, data.constData(), sizeof tag);
    std::memcpy(&offset, data.constData() + 8, sizeof offset);
    std::memcpy(&length, data.constData() + 10, sizeof length);
    if (tag != IO_REPARSE_TAG_SYMLINK && tag != IO_REPARSE_TAG_MOUNT_POINT)
        return {};
    const DWORD start = (tag == IO_REPARSE_TAG_SYMLINK ? 20 : 16) + offset;
    if (start + length > size)
        return {};
    QString target(length / 2, Qt::Uninitialized);
    std::memcpy(target.data(), data.constData() + start, size_t(target.size()) * 2);
    if (target.startsWith(QLatin1String("\\??\\UNC\\"), Qt::CaseInsensitive)) {
        target.replace(0, 7, QLatin1Char('\\'));
    } else if (target.startsWith(QLatin1String("\\??\\"))) {
        target.remove(0, 4);
        // A disk mounted on a folder: its files are reached through this path.
        if (target.startsWith(QLatin1String("Volume{"), Qt::CaseInsensitive))
            return {};
        // Any other device name can lead to the network (GLOBALROOT\Device\Mup),
        // so it is asked about as if it were a server.
        if (!isDrivePath(QDir::fromNativeSeparators(target)))
            target.prepend(QLatin1String("\\\\"));
    }
    return QDir::fromNativeSeparators(target);
}

// The server a path ends up on, following local links by hand and stopping
// before anything that would contact it. Empty for a path that stays local.
QString serverReached(QString path)
{
    constexpr int kMaxLinks = 63;  // where Windows gives up too
    path = QDir::fromNativeSeparators(path);
    int links = 0;
    for (qsizetype end = 3; isDrivePath(path) && !isRemote(path) && end <= path.size();) {
        qsizetype slash = path.indexOf(QLatin1Char('/'), end);
        if (slash < 0)
            slash = path.size();
        QString target = linkTarget(path.left(slash));
        if (target.isEmpty()) {
            end = slash + 1;
            continue;
        }
        if (++links > kMaxLinks)
            return {};
        if (target.startsWith(QLatin1Char('/')) && !target.startsWith(QLatin1String("//")))
            target.prepend(path.left(2));
        else if (!isDrivePath(target) && !target.startsWith(QLatin1String("//")))
            target.prepend(path.left(path.lastIndexOf(QLatin1Char('/'), slash - 1) + 1));
        path = QDir::cleanPath(target + path.mid(slash));
        end = 3;
    }
    return serverOf(path);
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

Found probe(Target& target, const QString& sourcePath, const QString& confirmedServer)
{
    const auto isConfirmed = [&](const QString& server) {
        return server.isEmpty() || server.compare(confirmedServer, Qt::CaseInsensitive) == 0;
    };
    if (!isConfirmed(target.foreignServer))
        return Found::NeedsConfirmation;
    const auto look = [&](const QString& path) {
        const QString server = serverReached(path);
        if (!isConfirmed(server)
            && server.compare(serverReached(sourcePath), Qt::CaseInsensitive) != 0) {
            target.foreignServer = server;
            return Found::NeedsConfirmation;
        }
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
    // The two readings lead to different servers: one question is enough.
    if (literal == Found::NeedsConfirmation && !confirmedServer.isEmpty())
        return Found::Missing;
    if (literal == Found::File || literal == Found::Directory) {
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

int pdfPage(const QString& fragment)
{
    for (const QStringView part : QStringView(fragment).split(QLatin1Char('&'))) {
        if (!part.startsWith(QLatin1String("page="), Qt::CaseInsensitive))
            continue;
        const QStringView value = part.sliced(5);
        bool ok = !value.isEmpty() && value.front().isDigit();
        const int page = ok ? value.toInt(&ok) : 0;
        return ok && page > 0 ? page : -1;
    }
    return 0;
}

bool isProgram(const QString& path)
{
    const QString effective = withoutIgnoredTail(path);
    if (TerminalLinks::isShellShortcut(effective))
        return true;
    const QString suffix = QFileInfo(effective).suffix().toLower();
    if (suffix.isEmpty())
        return false;
    // What installers, interpreters and other launchers register for and
    // Windows' own list omits.
    static const QStringList extra{
        QStringLiteral("appinstaller"), QStringLiteral("application"), QStringLiteral("appx"),
        QStringLiteral("appxbundle"), QStringLiteral("accde"), QStringLiteral("ahk"),
        QStringLiteral("au3"), QStringLiteral("deskthemepack"), QStringLiteral("diagcab"),
        QStringLiteral("diagcfg"), QStringLiteral("diagpkg"), QStringLiteral("iqy"),
        QStringLiteral("lua"), QStringLiteral("osdx"), QStringLiteral("rdp"),
        QStringLiteral("search-ms"), QStringLiteral("slk"), QStringLiteral("themepack"),
        QStringLiteral("wcx"), QStringLiteral("xbap"), QStringLiteral("xla"),
        QStringLiteral("xlam"), QStringLiteral("jar"), QStringLiteral("jnlp"),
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

namespace {

// Character references, as far as they can spell a path or the markup around one.
QString decodedReferences(const QString& value)
{
    if (value.contains(QLatin1Char('&'))) {
        static const QRegularExpression reference(
            QStringLiteral("&(?:#(\\d{1,7})|#[xX]([0-9a-fA-F]{1,6})|(sol|bsol|colon|period|Tab|NewLine|quot|QUOT|apos"
                           "|amp|AMP|lpar|comma|lt|LT|gt|GT|equals|num|semi));?"));
        static const QHash<QString, QChar> named {
            { QStringLiteral("sol"), u'/' }, { QStringLiteral("bsol"), u'\\' }, { QStringLiteral("colon"), u':' },
            { QStringLiteral("period"), u'.' }, { QStringLiteral("Tab"), u'\t' }, { QStringLiteral("NewLine"), u'\n' },
            { QStringLiteral("quot"), u'"' }, { QStringLiteral("apos"), u'\'' }, { QStringLiteral("amp"), u'&' },
            { QStringLiteral("lpar"), u'(' }, { QStringLiteral("comma"), u',' }, { QStringLiteral("QUOT"), u'"' },
            { QStringLiteral("AMP"), u'&' }, { QStringLiteral("lt"), u'<' }, { QStringLiteral("LT"), u'<' },
            { QStringLiteral("gt"), u'>' }, { QStringLiteral("GT"), u'>' }, { QStringLiteral("equals"), u'=' },
            { QStringLiteral("num"), u'#' }, { QStringLiteral("semi"), u';' } };
        QString out;
        qsizetype last = 0;
        for (auto it = reference.globalMatch(value); it.hasNext();) {
            const QRegularExpressionMatch m = it.next();
            const uint code = m.hasCaptured(1) ? m.captured(1).toUInt() : m.captured(2).toUInt(nullptr, 16);
            out += QStringView(value).sliced(last, m.capturedStart() - last);
            out += m.hasCaptured(3) ? named.value(m.captured(3)) : QChar(code < 0x10000 ? char16_t(code) : u'?');
            last = m.capturedEnd();
        }
        return out + QStringView(value).sliced(last);
    }
    return value;
}

// An attribute value or style sheet as the browser reads it, CSS escapes included.
QString decodedValue(const QString& source, bool css)
{
    QString value = decodedReferences(source);
    if (css && value.contains(QLatin1Char('\\'))) {
        static const QRegularExpression escape(QStringLiteral("\\\\([0-9a-fA-F]{1,6})\\s?"));
        QString out;
        qsizetype last = 0;
        for (auto it = escape.globalMatch(value); it.hasNext();) {
            const QRegularExpressionMatch m = it.next();
            const uint code = m.captured(1).toUInt(nullptr, 16);
            out += QStringView(value).sliced(last, m.capturedStart() - last);
            out += code < 0x10000 ? QChar(char16_t(code)) : QChar(u'?');
            last = m.capturedEnd();
        }
        value = out + QStringView(value).sliced(last);
    }
    // URL parsers drop these wherever they stand.
    value.remove(QLatin1Char('\t')).remove(QLatin1Char('\n')).remove(QLatin1Char('\r'));
    // Other control characters are skipped at the start, as spaces are.
    for (QChar& c : value) {
        if (c < u' ')
            c = u' ';
    }
    return value;
}

void addServers(const QString& value, const QString& own, QStringList* servers)
{
    if (!value.contains(QLatin1String("//")) && !value.contains(QLatin1Char('\\')))
        return;
    static const QRegularExpression share(
        QStringLiteral(R"re((?:^|[\s("'])(?:file:)?[\\/]{2,}(?:[?.][\\/]UNC[\\/])?([^\\/\s?#"'):]+)(?=[\\/]))re"),
        QRegularExpression::CaseInsensitiveOption);
    for (auto it = share.globalMatch(value); it.hasNext();) {
        const QString server = it.next().captured(1);
        if (server != QLatin1String(".") && server.compare(QLatin1String("localhost"), Qt::CaseInsensitive) != 0
            && server.compare(own, Qt::CaseInsensitive) != 0
            && !servers->contains(server, Qt::CaseInsensitive))
            servers->append(server);
    }
}

void collectServers(const QString& html, const QString& own, QStringList* servers, int depth)
{
    static const QStringList loading { QStringLiteral("src"), QStringLiteral("srcset"), QStringLiteral("href"),
                                       QStringLiteral("xlink:href"), QStringLiteral("poster"),
                                       QStringLiteral("data"), QStringLiteral("background"),
                                       QStringLiteral("imagesrcset"),
                                       // An SVG animation can set an address.
                                       QStringLiteral("to"), QStringLiteral("from"), QStringLiteral("by"),
                                       QStringLiteral("values") };
    static const QStringList styling { QStringLiteral("style"), QStringLiteral("filter"), QStringLiteral("mask"),
                                       QStringLiteral("clip-path"), QStringLiteral("fill"), QStringLiteral("stroke"),
                                       QStringLiteral("cursor"), QStringLiteral("marker-start"),
                                       QStringLiteral("marker-mid"), QStringLiteral("marker-end") };
    constexpr int kMaxDepth = 4;
    const qsizetype size = html.size();
    const auto isSpace = [](QChar c) { return c == u' ' || c == u'\t' || c == u'\n' || c == u'\r' || c == u'\f'; };

    // The tag syntax browsers follow, malformed markup included.
    for (qsizetype i = html.indexOf(QLatin1Char('<')); i >= 0; i = html.indexOf(QLatin1Char('<'), i)) {
        if (++i >= size || !html.at(i).isLetter())
            continue;
        const qsizetype nameStart = i;
        while (i < size && !isSpace(html.at(i)) && html.at(i) != u'/' && html.at(i) != u'>')
            ++i;
        const QString tag = html.sliced(nameStart, i - nameStart).toLower();
        while (i < size && html.at(i) != u'>') {
            if (isSpace(html.at(i)) || html.at(i) == u'/') {
                ++i;
                continue;
            }
            const qsizetype attributeStart = i++;
            while (i < size && !isSpace(html.at(i)) && html.at(i) != u'=' && html.at(i) != u'>' && html.at(i) != u'/')
                ++i;
            const QString attribute = html.sliced(attributeStart, i - attributeStart).toLower();
            while (i < size && isSpace(html.at(i)))
                ++i;
            if (i >= size || html.at(i) != u'=')
                continue;
            for (++i; i < size && isSpace(html.at(i));)
                ++i;
            if (i >= size)
                break;
            const QChar quote = html.at(i);
            qsizetype valueStart = i;
            if (quote == u'"' || quote == u'\'') {
                valueStart = i + 1;
                i = html.indexOf(quote, valueStart);
                if (i < 0)
                    i = size;
            } else {
                while (i < size && !isSpace(html.at(i)) && html.at(i) != u'>')
                    ++i;
            }
            // A link is followed only by a click, which asks for itself.
            const bool link = attribute == QLatin1String("href")
                && (tag == QLatin1String("a") || tag == QLatin1String("area"));
            const bool style = styling.contains(attribute);
            if (attribute == QLatin1String("srcdoc")) {
                // A page of its own, written inside the attribute.
                const QString page = decodedReferences(html.sliced(valueStart, i - valueStart));
                if (depth < kMaxDepth)
                    collectServers(page, own, servers, depth + 1);
                else
                    addServers(decodedValue(page, true).replace(QLatin1Char('='), QLatin1Char(' ')), own, servers);
            } else if (!link && (style || loading.contains(attribute))) {
                QString value = decodedValue(html.sliced(valueStart, i - valueStart), style).trimmed();
                if (attribute.endsWith(QLatin1String("srcset")))
                    value.replace(QLatin1Char(','), QLatin1Char(' '));
                else if (attribute == QLatin1String("values"))
                    value.replace(QLatin1Char(';'), QLatin1Char(' '));
                addServers(value, own, servers);
            }
            if (i < size && html.at(i) == quote && valueStart <= i && (quote == u'"' || quote == u'\''))
                ++i;
        }
        if (tag == QLatin1String("style")) {
            const qsizetype end = html.indexOf(QLatin1String("</style"), i, Qt::CaseInsensitive);
            const qsizetype stop = end < 0 ? size : end;
            addServers(decodedValue(html.sliced(qMin(i, stop), stop - qMin(i, stop)), true), own, servers);
            i = stop;
        }
        if (i >= size)
            break;
    }
}

} // namespace

QStringList resourceServers(const QString& html, const QString& sourcePath)
{
    QStringList servers;
    collectServers(html, serverOf(QDir::fromNativeSeparators(sourcePath)), &servers, 0);
    return servers;
}

} // namespace LinkNavigation
