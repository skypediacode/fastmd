#include "TypstCompiler.h"

#include "ConverterProcess.h"

#include <QDir>
#include <QDirIterator>
#include <QFileInfo>
#include <QObject>
#include <QProcess>
#include <QProcessEnvironment>
#include <QRegularExpression>
#include <QSet>
#include <QSettings>
#include <QStandardPaths>

#ifdef Q_OS_WIN
#include <qt_windows.h>
#endif

namespace {

const QString kPathKey = QStringLiteral("typst/compilerPath");
const QString kVersionKey = QStringLiteral("typst/compilerVersion");

#ifdef Q_OS_WIN
QString registryString(HKEY root, const wchar_t* subKey, const wchar_t* name)
{
    DWORD size = 0;
    const DWORD flags = RRF_RT_REG_SZ | RRF_RT_REG_EXPAND_SZ;
    if (RegGetValueW(root, subKey, name, flags, nullptr, nullptr, &size) != ERROR_SUCCESS || size == 0)
        return {};
    std::wstring buffer(size / sizeof(wchar_t) + 1, L'\0');
    if (RegGetValueW(root, subKey, name, flags, nullptr, buffer.data(), &size) != ERROR_SUCCESS)
        return {};
    return QString::fromWCharArray(buffer.c_str());
}
#endif

QStringList pathDirectories()
{
    QStringList entries = qEnvironmentVariable("PATH").split(QLatin1Char(';'), Qt::SkipEmptyParts);
#ifdef Q_OS_WIN
    // A WinGet install updates the user PATH in the registry, which this
    // process's environment (inherited at launch) does not see.
    entries += registryString(HKEY_CURRENT_USER, L"Environment", L"Path")
                   .split(QLatin1Char(';'), Qt::SkipEmptyParts);
    entries += registryString(HKEY_LOCAL_MACHINE,
                              L"SYSTEM\\CurrentControlSet\\Control\\Session Manager\\Environment", L"Path")
                   .split(QLatin1Char(';'), Qt::SkipEmptyParts);
#endif
    return entries;
}

void appendIfFile(QStringList& out, QSet<QString>& seen, const QString& path)
{
    if (path.isEmpty())
        return;
    const QString clean = QDir::cleanPath(QDir::fromNativeSeparators(path));
    const QString key = clean.toCaseFolded();
    if (seen.contains(key))
        return;
    seen.insert(key);
    if (QFileInfo(clean).isFile())
        out << clean;
}

} // namespace

namespace TypstCompiler {

QString minimumVersion()
{
    return QStringLiteral("%1.%2.%3").arg(MinimumMajor).arg(MinimumMinor).arg(MinimumPatch);
}

QString parseVersion(const QString& versionOutput)
{
    static const QRegularExpression re(QStringLiteral(R"(^\s*typst\s+(\d+)\.(\d+)\.(\d+))"),
                                       QRegularExpression::CaseInsensitiveOption);
    const QRegularExpressionMatch m = re.match(versionOutput);
    if (!m.hasMatch())
        return {};
    return m.captured(1) + QLatin1Char('.') + m.captured(2) + QLatin1Char('.') + m.captured(3);
}

bool isSupportedVersion(const QString& version)
{
    const QStringList parts = version.split(QLatin1Char('.'));
    if (parts.size() != 3)
        return false;
    bool okMajor = false, okMinor = false, okPatch = false;
    const int major = parts.at(0).toInt(&okMajor);
    const int minor = parts.at(1).toInt(&okMinor);
    const int patch = parts.at(2).toInt(&okPatch);
    if (!okMajor || !okMinor || !okPatch)
        return false;
    if (major != MinimumMajor)
        return major > MinimumMajor;
    if (minor != MinimumMinor)
        return minor > MinimumMinor;
    return patch >= MinimumPatch;
}

QString probe(const QString& path, QString* error)
{
    const auto fail = [error](const QString& message) {
        if (error)
            *error = message;
        return QString();
    };
    if (!QFileInfo(path).isFile())
        return fail(QObject::tr("The file does not exist."));
    QProcess process;
    process.setProcessChannelMode(QProcess::MergedChannels);
    process.start(path, { QStringLiteral("--version") });
    if (!ConverterProcess::waitForProcessBounded(process, 5000, 10000)
        || process.exitStatus() != QProcess::NormalExit || process.exitCode() != 0)
        return fail(QObject::tr("It could not be run as a Typst compiler."));
    const QString version = parseVersion(QString::fromUtf8(process.readAll()));
    if (version.isEmpty())
        return fail(QObject::tr("It is not a Typst compiler."));
    if (!isSupportedVersion(version))
        return fail(QObject::tr("Typst %1 is too old. FastMD needs Typst %2 or later.")
                        .arg(version, minimumVersion()));
    return version;
}

QStringList candidatePaths()
{
    QStringList out;
    QSet<QString> seen;
    for (const QString& dir : pathDirectories())
        appendIfFile(out, seen, QDir(dir.trimmed()).filePath(QStringLiteral("typst.exe")));

    const QString localAppData = qEnvironmentVariable("LOCALAPPDATA");
    const QString userProfile = qEnvironmentVariable("USERPROFILE");
    const QString programFiles = qEnvironmentVariable("ProgramFiles");
    if (!localAppData.isEmpty()) {
        appendIfFile(out, seen, localAppData + QStringLiteral("/Microsoft/WinGet/Links/typst.exe"));
        const QDir packages(localAppData + QStringLiteral("/Microsoft/WinGet/Packages"));
        for (const QString& package : packages.entryList({ QStringLiteral("Typst.Typst_*") }, QDir::Dirs)) {
            QDirIterator it(packages.filePath(package), { QStringLiteral("typst.exe") }, QDir::Files,
                            QDirIterator::Subdirectories);
            while (it.hasNext())
                appendIfFile(out, seen, it.next());
        }
    }
    if (!programFiles.isEmpty())
        appendIfFile(out, seen, programFiles + QStringLiteral("/WinGet/Links/typst.exe"));
    if (!userProfile.isEmpty()) {
        appendIfFile(out, seen, userProfile + QStringLiteral("/.cargo/bin/typst.exe"));
        appendIfFile(out, seen, userProfile + QStringLiteral("/scoop/shims/typst.exe"));
    }
    return out;
}

Info discover(const QString& preferred)
{
    QStringList paths;
    if (!preferred.isEmpty())
        paths << preferred;
    for (const QString& path : candidatePaths()) {
        if (path.compare(preferred, Qt::CaseInsensitive) != 0)
            paths << path;
    }
    for (const QString& path : paths) {
        const QString version = probe(path);
        if (!version.isEmpty())
            return { path, version };
    }
    return {};
}

Info cached()
{
    QSettings settings;
    const QString version = settings.value(kVersionKey).toString();
    // A Typst older than the minimum (e.g. cached before the minimum was
    // raised) is dropped so the next export rediscovers one.
    if (!isSupportedVersion(version))
        return {};
    return { settings.value(kPathKey).toString(), version };
}

void store(const Info& info)
{
    QSettings settings;
    if (info.isValid()) {
        settings.setValue(kPathKey, info.path);
        settings.setValue(kVersionKey, info.version);
    } else {
        settings.remove(kPathKey);
        settings.remove(kVersionKey);
    }
}

QString wingetExecutable()
{
    const QString onPath = QStandardPaths::findExecutable(QStringLiteral("winget"));
    if (!onPath.isEmpty())
        return onPath;
    const QString alias = qEnvironmentVariable("LOCALAPPDATA")
        + QStringLiteral("/Microsoft/WindowsApps/winget.exe");
    // An app execution alias is a reparse point that QFileInfo may not report
    // as a regular file, so test for existence only.
    return QFileInfo::exists(alias) ? alias : QString();
}

}
