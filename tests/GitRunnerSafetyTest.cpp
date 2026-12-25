// A repository unpacked from someone else's archive can name programs in its
// configuration, and a git.exe can lie next to the document. FastMD's own Git
// commands must start neither.

#include "GitRunner.h"

#include <QCoreApplication>
#include <QDebug>
#include <QDir>
#include <QFile>
#include <QTemporaryDir>

namespace {

int failures = 0;

void check(bool condition, const char* message)
{
    if (condition)
        return;
    ++failures;
    qCritical("FAIL %s", message);
}

bool write(const QString& path, const QByteArray& data)
{
    QFile file(path);
    return file.open(QIODevice::WriteOnly) && file.write(data) == data.size();
}

} // namespace

int main(int argc, char** argv)
{
    QCoreApplication app(argc, argv);
    if (!GitRunner::isAvailable()) {
        qInfo("git is not installed");
        return 77;
    }

    QTemporaryDir dir;
    const QString root = dir.path();
    const QString marker = dir.filePath(QStringLiteral("ran.txt"));
    const auto git = [&root](const QStringList& args) { return GitRunner::run(root, args); };
    check(git({ "init", "-q" }).ok(), "init");
    check(write(dir.filePath(QStringLiteral("a.txt")), "one\n"), "fixture");
    check(git({ "add", "a.txt" }).ok(), "add");
    check(git({ "-c", "user.name=t", "-c", "user.email=t@example.com", "commit", "-qm", "first" }).ok(), "commit");

    const QString command = QStringLiteral("echo ran >> '%1' #").arg(marker);
    check(git({ "config", "core.fsmonitor", command }).ok(), "config fsmonitor");
    check(git({ "config", "diff.external", command }).ok(), "config external");
    check(git({ "config", "diff.t.textconv", command }).ok(), "config textconv");
    check(write(dir.filePath(QStringLiteral(".gitattributes")), "*.txt diff=t\n"), "attributes");
    check(write(dir.filePath(QStringLiteral("a.txt")), "one\ntwo\n"), "edit");

    const QByteArray status = git({ "status", "--porcelain=v1" }).out;
    check(status.contains(" M a.txt"), "status reports the change");
    const QByteArray diff = git({ "diff", "--no-color", "--no-ext-diff", "--no-textconv", "--", "a.txt" }).out;
    check(diff.contains("+two"), "diff shows the change");
    check(!QFile::exists(marker), "a command from the repository ran");

    // A planted git.exe: this program itself, so running it would not be Git.
    QTemporaryDir planted;
    check(QFile::copy(QCoreApplication::applicationFilePath(), planted.filePath(QStringLiteral("git.exe"))), "plant");
    QDir::setCurrent(planted.path());
    check(git({ "--version" }).out.startsWith("git version"), "git comes from PATH, not the current folder");
    QDir::setCurrent(QDir::homePath());

    if (failures == 0)
        qInfo("PASS");
    return failures ? 1 : 0;
}
