// Dropped paths: which ones are accepted, and that each shell reads the quoted
// result back as exactly the files that were dropped.

#include "TerminalDrop.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QProcessEnvironment>
#include <QTemporaryDir>

#include <cstdio>

namespace {

int g_failures = 0;
int g_checks = 0;

void check(bool condition, const QString& what, int line)
{
    ++g_checks;
    if (!condition) {
        ++g_failures;
        std::printf("FAIL (line %d): %s\n", line, what.toUtf8().constData());
    }
}

#define CHECK(condition) check((condition), QStringLiteral(#condition), __LINE__)
#define CHECK_EQ(actual, expected) \
    check((actual) == (expected), QStringLiteral(#actual " -> ") + (actual), __LINE__)

QString format(const QString& path, const char* profile)
{
    return TerminalDrop::formatForShell({ path }, QString::fromLatin1(profile));
}

void testExtraction()
{
    const QStringList dropped{
        QStringLiteral("C:\\a.txt"), QString(), QStringLiteral("relative.txt"),
        QStringLiteral("https://example.com/x"), QStringLiteral("C:\\bad\nname"),
        QStringLiteral("\\\\server\\share\\b"), QStringLiteral("D:/c d"),
    };
    CHECK(TerminalDrop::usablePaths(dropped)
          == QStringList({ QStringLiteral("C:\\a.txt"), QStringLiteral("\\\\server\\share\\b"),
                           QStringLiteral("D:/c d") }));
    CHECK(TerminalDrop::usablePaths({}).isEmpty());
}

void testQuoting()
{
    for (const char* profile : { "pwsh", "powershell", "cmd" }) {
        CHECK_EQ(format(QStringLiteral("C:/dir/file.txt"), profile),
                 QStringLiteral("C:\\dir\\file.txt"));
        CHECK_EQ(format(QStringLiteral("C:\\"), profile), QStringLiteral("C:\\"));
    }
    CHECK_EQ(format(QStringLiteral("C:\\a b\\it's"), "pwsh"), QStringLiteral("'C:\\a b\\it''s'"));
    CHECK_EQ(format(QStringLiteral("C:\\x\u2019y"), "powershell"),
             QStringLiteral("'C:\\x\u2019\u2019y'"));
    CHECK_EQ(format(QStringLiteral("C:\\a b\\"), "cmd"), QStringLiteral("\"C:\\a b\""));
    CHECK_EQ(format(QStringLiteral("C:\\a b\\%x%"), "cmd"),
             QStringLiteral("\"C:\\a b\"\\^%\"x\"^%"));

    CHECK_EQ(format(QStringLiteral("C:\\Users\\me\\f.txt"), "gitbash"),
             QStringLiteral("/c/Users/me/f.txt"));
    CHECK_EQ(format(QStringLiteral("C:\\a b\\it's $x"), "gitbash"),
             QStringLiteral("'/c/a b/it'\\''s $x'"));
    CHECK_EQ(format(QStringLiteral("\\\\server\\share\\f"), "gitbash"),
             QStringLiteral("//server/share/f"));
    CHECK_EQ(format(QStringLiteral("D:\\"), "wsl:Ubuntu"), QStringLiteral("/mnt/d/"));
    CHECK_EQ(format(QStringLiteral("D:\\a b"), "wsl:Ubuntu"), QStringLiteral("'/mnt/d/a b'"));
    CHECK_EQ(format(QStringLiteral("\\\\wsl$\\Ubuntu\\home\\me"), "wsl:Ubuntu"),
             QStringLiteral("/home/me"));
    CHECK_EQ(format(QStringLiteral("\\\\wsl.localhost\\ubuntu\\etc"), "wsl:Ubuntu"),
             QStringLiteral("/etc"));
    CHECK_EQ(format(QStringLiteral("\\\\wsl$\\Debian\\etc"), "wsl:Ubuntu"),
             QStringLiteral("'\\\\wsl$\\Debian\\etc'"));

    CHECK_EQ(TerminalDrop::formatForShell(
                 { QStringLiteral("C:\\one"), QStringLiteral("C:\\two words") },
                 QStringLiteral("pwsh")),
             QStringLiteral("C:\\one 'C:\\two words'"));
}

// Names Windows allows that some shell would otherwise mangle.
QStringList createAwkwardFiles(const QString& root)
{
    const QStringList names{
        QStringLiteral("plain.txt"), QStringLiteral("with space.txt"),
        QStringLiteral("it's.txt"), QStringLiteral("curly\u2018\u2019\u201A\u201B.txt"),
        QStringLiteral("unicod\u00E9 \u6F22\u5B57 \U0001F600.txt"),
        QStringLiteral("a&b;c,d.txt"), QStringLiteral("$HOME `tick` $(x).txt"),
        QStringLiteral("(1) [2] {3}.txt"), QStringLiteral("100% %PATH% %.txt"),
        QStringLiteral("hat^ and ! bang.txt"), QStringLiteral("#hash @at =eq +.txt"),
    };
    QStringList paths;
    for (const QString& name : names) {
        const QString path = QDir(root).filePath(name);
        QFile file(path);
        CHECK(file.open(QIODevice::WriteOnly));
        paths.append(QDir::toNativeSeparators(path));
    }
    const QString folder = QDir(root).filePath(QStringLiteral("a folder\\%^ dir"));
    CHECK(QDir().mkpath(folder));
    paths.append(QDir::toNativeSeparators(folder));
    return paths;
}

int run(const QString& program, const QStringList& arguments, const QString& nativeArguments = {})
{
    QProcess process;
    process.setProgram(program);
    process.setArguments(arguments);
    if (!nativeArguments.isEmpty())
        process.setNativeArguments(nativeArguments);
    process.start();
    if (!process.waitForFinished(30000))
        return -1;
    if (process.exitCode() != 0)
        std::printf("%s\n", process.readAllStandardError().constData());
    return process.exitCode();
}

void testPowerShell(const QStringList& paths)
{
    const QString program = qEnvironmentVariable("SystemRoot")
        + QStringLiteral("/System32/WindowsPowerShell/v1.0/powershell.exe");
    const QString script = QStringLiteral(
        "function f{if($args.Count -ne %1){exit 2};"
        "foreach($p in $args){if(-not(Test-Path -LiteralPath $p)){exit 1}}};f ")
        .arg(paths.size())
        + TerminalDrop::formatForShell(paths, QStringLiteral("powershell"));
    const QByteArray utf16(reinterpret_cast<const char*>(script.utf16()), script.size() * 2);
    CHECK(run(program, { QStringLiteral("-NoProfile"), QStringLiteral("-EncodedCommand"),
                         QString::fromLatin1(utf16.toBase64()) }) == 0);
}

// cmd expands and unquotes the line; this executable then reports the argv a
// native program receives from it.
void testCmd(const QStringList& paths, const QString& report)
{
    const QString self = QDir::toNativeSeparators(QCoreApplication::applicationFilePath());
    CHECK(run(qEnvironmentVariable("ComSpec"), {},
              QStringLiteral("/d /s /c \"\"%1\" --report \"%2\" %3\"")
                  .arg(self, QDir::toNativeSeparators(report),
                       TerminalDrop::formatForShell(paths, QStringLiteral("cmd")))) == 0);
    QFile file(report);
    CHECK(file.open(QIODevice::ReadOnly));
    const QStringList received = QString::fromUtf8(file.readAll()).split(QLatin1Char('\n'));
    CHECK(received == paths);
    if (received != paths)
        std::printf("cmd received:\n%s\n", received.join(QLatin1Char('\n')).toUtf8().constData());
}

void testGitBash(const QStringList& paths, const QString& scriptPath)
{
    const QString program = qEnvironmentVariable("ProgramFiles") + QStringLiteral("/Git/bin/bash.exe");
    if (!QFileInfo::exists(program)) {
        std::printf("Git Bash not installed; skipped\n");
        return;
    }
    QFile script(scriptPath);
    CHECK(script.open(QIODevice::WriteOnly));
    script.write(QStringLiteral("set -- %1\n[ $# -eq %2 ] || exit 2\n"
                                "for p; do [ -e \"$p\" ] || { echo \"$p\" >&2; exit 1; }; done\n")
                     .arg(TerminalDrop::formatForShell(paths, QStringLiteral("gitbash")))
                     .arg(paths.size())
                     .toUtf8());
    script.close();
    CHECK(run(program, { scriptPath }) == 0);
}

} // namespace

int main(int argc, char** argv)
{
    QCoreApplication app(argc, argv);
    const QStringList args = app.arguments();
    if (args.size() > 2 && args.at(1) == QLatin1String("--report")) {
        QFile report(args.at(2));
        if (!report.open(QIODevice::WriteOnly))
            return 1;
        report.write(args.mid(3).join(QLatin1Char('\n')).toUtf8());
        return 0;
    }

    testExtraction();
    testQuoting();

    QTemporaryDir files;
    QTemporaryDir scratch;
    CHECK(files.isValid() && scratch.isValid());
    const QStringList paths = createAwkwardFiles(files.path());
    testPowerShell(paths);
    testCmd(paths, scratch.filePath(QStringLiteral("argv.txt")));
    testGitBash(paths, scratch.filePath(QStringLiteral("check.sh")));

    std::printf("%d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
