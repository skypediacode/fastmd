#include "LaunchPaths.h"

#include <QDir>
#include <QFile>
#include <QTemporaryDir>

#include <cstdio>

static int g_checks = 0;
static int g_failures = 0;

static void check(bool condition, const char* what, int line)
{
    ++g_checks;
    if (!condition) {
        ++g_failures;
        std::printf("FAIL (line %d): %s\n", line, what);
    }
}

#define CHECK(cond) check((cond), #cond, __LINE__)

int main()
{
    QTemporaryDir dir;
    const QString root = dir.path();
    QDir(root).mkpath(QStringLiteral("docs"));
    for (const char* name : { "/a.md", "/docs/b.md", "/docs/c.md" })
        CHECK(QFile(root + QLatin1String(name)).open(QIODevice::WriteOnly));

    const auto paths = [&](QStringList arguments) {
        arguments.prepend(QStringLiteral("FastMD.exe"));
        QStringList result = launchPaths(arguments, root);
        for (QString& path : result) {
            CHECK(path.startsWith(root + QLatin1Char('/')));
            path.remove(0, root.size() + 1);
        }
        return result;
    };

    CHECK(paths({}).isEmpty());
    CHECK(paths({ "a.md", "docs" }) == QStringList({ "a.md", "docs" }));
    CHECK(paths({ "--new-window", "a.md", "--notepad" }) == QStringList({ "a.md" }));
    CHECK(paths({ "docs\\*.md" }) == QStringList({ "docs/b.md", "docs/c.md" }));

    // Missing files are kept when their folder exists.
    CHECK(paths({ "new.md", "docs/new file.md" }) == QStringList({ "new.md", "docs/new file.md" }));
    CHECK(paths({ root + "/new.md" }) == QStringList({ "new.md" }));
    CHECK(paths({ "missing/new.md", "missing/", "" }).isEmpty());
    CHECK(paths({ "--nwe-window", "-x", "/help", "--restart" }).isEmpty());
    CHECK(paths({ "none*.md", "missing/*.md", "new?.md" }).isEmpty());

    std::printf("%d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
