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

    // A partial clone with an object missing: Git would fetch it, with a command
    // of the repository's choice. "status" reads it to recognize the rename.
    QTemporaryDir partial;
    const QString fetched = partial.filePath(QStringLiteral("fetched.txt"));
    const auto inPartial = [&partial](const QStringList& args) { return GitRunner::run(partial.path(), args); };
    check(inPartial({ "init", "-q" }).ok(), "init partial");
    QByteArray lines;
    for (int i = 0; i < 200; ++i)
        lines += QByteArray::number(i) + '\n';
    check(write(partial.filePath(QStringLiteral("a.txt")), lines), "partial fixture");
    check(inPartial({ "add", "a.txt" }).ok(), "partial add");
    check(inPartial({ "-c", "user.name=t", "-c", "user.email=t@example.com", "commit", "-qm", "one" }).ok(),
          "partial commit");
    const QString object = QString::fromLatin1(inPartial({ "rev-parse", "HEAD:a.txt" }).out.trimmed());
    check(inPartial({ "mv", "a.txt", "b.txt" }).ok(), "partial rename");
    check(write(partial.filePath(QStringLiteral("b.txt")), lines + "more\n"), "partial edit");
    check(inPartial({ "add", "b.txt" }).ok(), "partial stage");
    const QStringList settings[] = {
        { "core.repositoryformatversion", "1" }, { "extensions.partialClone", "origin" },
        { "remote.origin.url", "ssh://x.invalid/y" }, { "remote.origin.promisor", "true" },
        { "core.sshCommand", QStringLiteral("echo ran >> '%1' #").arg(fetched) } };
    for (const QStringList& setting : settings)
        check(inPartial(QStringList { "config" } + setting).ok(), "partial config");
    const QString objectPath = partial.filePath(QStringLiteral(".git/objects/") + object.left(2) + u'/' + object.mid(2));
    QFile::setPermissions(objectPath, QFile::ReadOwner | QFile::WriteOwner);
    check(object.size() >= 40 && QFile::remove(objectPath), "remove the object");
    inPartial({ "status", "--porcelain=v1", "-z", "--untracked-files=all" });
    inPartial({ "diff", "--no-ext-diff", "--no-textconv", "--cached" });
    inPartial({ "show", "--format=", "HEAD" });
    check(!QFile::exists(fetched), "showing a partial clone ran a command from its configuration");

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
