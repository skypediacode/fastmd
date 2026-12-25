// Opening and saving real files through a real MainWindow that is never shown,
// so no startup task, WebView2 or user setting is involved.
#include "DocumentModel.h"
#include "ExportManager.h"
#include "MainWindow.h"
#include "MainWindowTextIO.h"
#include "MarkdownEditor.h"
#include "RecoveryManager.h"
#include "SourceControlPanel.h"
#include "TabWidget.h"
#include "TemporaryPages.h"
#include "TerminalPanel.h"
#include "WorkspaceFileOps.h"
#include "WorkspaceRenameDelegate.h"
#include "WorkspacePanelController.h"

#include <QAbstractButton>
#include <QApplication>
#include <QDesktopServices>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFileSystemModel>
#include <QLineEdit>
#include <QMessageBox>
#include <QSettings>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTest>
#include <QTimer>
#include <cstdio>

#include <windows.h>

namespace {
int checks = 0;
int failures = 0;
void check(bool ok, const char* expression, int line)
{
    ++checks;
    if (!ok) {
        ++failures;
        std::printf("FAIL line %d: %s\n", line, expression);
    }
}
#define CHECK(x) check((x), #x, __LINE__)

QTemporaryDir* root = nullptr;

QString write(const QString& name, const QByteArray& bytes)
{
    const QString path = root->filePath(name);
    QFile file(path);
    CHECK(file.open(QIODevice::WriteOnly) && file.write(bytes) == bytes.size());
    return path;
}

QByteArray read(const QString& path)
{
    QFile file(path);
    CHECK(file.open(QIODevice::ReadOnly));
    return file.readAll();
}

struct Window {
    MainWindow window { nullptr, MainWindow::StartupMode::TransferTarget };
    TabPage* open(const QString& path)
    {
        window.openFilePaths({ path });
        TabPage* page = window.tabWidget()->currentPage();
        CHECK(page && page->model->filePath() == path);
        return page && page->model->filePath() == path ? page : nullptr;
    }
    void save() { CHECK(QMetaObject::invokeMethod(&window, "saveFile", Qt::DirectConnection)); }
    ~Window()
    {
        for (int i = 0; i < window.tabWidget()->count(); ++i)
            window.tabWidget()->pageAt(i)->editor->document()->setModified(false);
    }
};

// Answers the next message box, which would otherwise wait for a person.
int answered = 0;
void answerNext(QMessageBox::StandardButton button)
{
    auto* timer = new QTimer(qApp);
    timer->setInterval(20);
    QObject::connect(timer, &QTimer::timeout, qApp, [timer, button] {
        QWidget* modal = QApplication::activeModalWidget();
        if (!modal)
            return;
        timer->deleteLater();
        timer->stop();
        ++answered;
        if (auto* box = qobject_cast<QMessageBox*>(modal); box && box->button(button))
            box->button(button)->click();
        else
            modal->close();
    });
    timer->start();
}

void testCodePage()
{
    // Whatever this computer's code page is, 0xE9 alone is not UTF-8.
    const QByteArray bytes("# caf\xE9\r\n\r\ntext\r\n");
    QString text;
    TextEncoding encoding = TextEncoding::Utf8;
    if (!decodeExactText(bytes, &text, &encoding)) {
        std::printf("skipped: this code page has no single-byte 0xE9\n");
        return;
    }
    CHECK(encoding == TextEncoding::Ansi);

    const QString path = write(QStringLiteral("ansi.md"), bytes);
    Window w;
    TabPage* page = w.open(path);
    if (!page)
        return;
    CHECK(page->model->editorMode() == EditorMode::Markdown);
    CHECK(page->model->encoding() == TextEncoding::Ansi);
    CHECK(!page->editor->isReadOnly());
    CHECK(!page->editor->toPlainText().contains(QChar(0xFFFD)));
    w.save();
    CHECK(read(path) == bytes);
    page->editor->appendPlainText(QStringLiteral("more"));
    w.save();
    CHECK(read(path) == bytes + "\r\nmore" || read(path) == bytes + "more");

    // A character the code page lacks: nothing is written until the user agrees.
    const QByteArray before = read(path);
    page->editor->appendPlainText(QString::fromUtf8("🚀"));
    answerNext(QMessageBox::No);
    w.save();
    CHECK(answered == 1);
    CHECK(read(path) == before);
    CHECK(page->model->encoding() == TextEncoding::Ansi);
    answerNext(QMessageBox::Yes);
    w.save();
    CHECK(answered == 2);
    CHECK(page->model->encoding() == TextEncoding::Utf8);
    QString back = QString::fromUtf8(read(path));
    CHECK(normalizeLoadedText(back) == page->editor->toPlainText());
}

void testUtf16Markdown()
{
    const QByteArray bytes = encodeWithLineEnding(QStringLiteral("# Ti\u1EBFng\n"), windowsLineEnding(),
                                                  TextEncoding::Utf16Le);
    const QString path = write(QStringLiteral("utf16.md"), bytes);
    Window w;
    if (TabPage* page = w.open(path)) {
        CHECK(page->model->editorMode() == EditorMode::Markdown);
        CHECK(page->model->encoding() == TextEncoding::Utf16Le);
        w.save();
        CHECK(read(path) == bytes);
    }
}

void testBinary()
{
    const QByteArray bytes("MZ\0\xFF\xC3(\r\n\x81", 9);
    for (const QString& name : { QStringLiteral("binary.txt"), QStringLiteral("binary.xyz") }) {
        const QString path = write(name, bytes);
        Window w;
        TabPage* page = w.open(path);
        if (!page)
            continue;
        CHECK(page->model->isUndecodable());
        CHECK(page->editor->isReadOnly());
        w.save();
        CHECK(read(path) == bytes);
    }
}

void testDeletedFile()
{
    const QByteArray bytes("one\n");
    const QString path = write(QStringLiteral("deleted.md"), bytes);
    Window w;
    TabPage* page = w.open(path);
    if (!page)
        return;
    const auto becomes = [page](bool dirty) {
        return QTest::qWaitFor([&] { return page->model->isDirty() == dirty; }, 5000);
    };
    CHECK(QFile::remove(path));
    CHECK(becomes(true));
    CHECK(page->model->isFileMissing());
    CHECK(page->editor->toPlainText() == QStringLiteral("one\n"));

    // The same file comes back, then another version of it, as in a checkout.
    write(QStringLiteral("deleted.md"), bytes);
    CHECK(becomes(false));
    CHECK(QFile::remove(path));
    CHECK(becomes(true));
    write(QStringLiteral("deleted.md"), "two\n");
    CHECK(becomes(false));
    CHECK(QTest::qWaitFor([&] { return page->editor->toPlainText() == QStringLiteral("two\n"); }, 5000));

    // Typing after the deletion is not forgotten when the file returns, and
    // Auto Save does not bring the file back by itself.
    CHECK(QFile::remove(path));
    CHECK(becomes(true));
    page->editor->appendPlainText(QStringLiteral("three"));
    QTest::qWait(1500);
    CHECK(!QFile::exists(path));
    write(QStringLiteral("deleted.md"), "two\n");
    CHECK(QTest::qWaitFor([&] { return !page->model->isFileMissing(); }, 5000));
    CHECK(page->editor->toPlainText().contains(QStringLiteral("three")));

    // Saving makes the document an ordinary one again.
    CHECK(QFile::remove(path));
    CHECK(QTest::qWaitFor([&] { return page->model->isFileMissing(); }, 5000));
    w.save();
    CHECK(!page->model->isDirty() && !page->model->isFileMissing());
    CHECK(read(path).contains("three"));
}

void testWorkspaceDeletion()
{
    const QString saved = write(QStringLiteral("saved.md"), "saved");
    const QString edited = write(QStringLiteral("edited.md"), "edited");
    Window w;
    w.open(saved);
    TabPage* page = w.open(edited);
    if (!page)
        return;
    page->editor->appendPlainText(QStringLiteral("not saved"));
    CHECK(page->model->isDirty());
    CHECK(QFile::remove(saved) && QFile::remove(edited));
    auto* workspace = w.window.findChild<WorkspacePanelController*>();
    CHECK(workspace);
    emit workspace->pathsDeleted({ saved, edited });
    int left = 0;
    for (int i = 0; i < w.window.tabWidget()->count(); ++i) {
        const QString path = w.window.tabWidget()->pageAt(i)->model->filePath();
        CHECK(path != saved);
        left += path == edited;
    }
    CHECK(left == 1);
}

void testRecoveryOwner()
{
    RecoverySnapshot snapshot;
    snapshot.key = RecoveryManager::keyFor(QString(), QStringLiteral("owner-test"));
    snapshot.content = QStringLiteral("text");
    snapshot.encoding = TextEncoding::Ansi;
    CHECK(RecoveryManager::write(snapshot));
    const auto stored = [&snapshot] {
        for (const RecoverySnapshot& candidate : RecoveryManager::readAll()) {
            if (candidate.key == snapshot.key)
                return candidate;
        }
        return RecoverySnapshot();
    };
    CHECK(stored().content == snapshot.content);
    CHECK(stored().ownerRunning);

    const QString path = RecoveryManager::recoveryDirectory() + QLatin1Char('/') + snapshot.key
        + QStringLiteral(".recovery");
    const QByteArray bytes = read(path);
    const auto rewrite = [&path](const QByteArray& changed) {
        QFile file(path);
        CHECK(file.open(QIODevice::WriteOnly) && file.write(changed) == changed.size());
    };
    // The same process id, but started at another time.
    QByteArray reused = bytes;
    reused[reused.size() - 1] = char(reused.back() ^ 1);
    rewrite(reused);
    CHECK(stored().content == snapshot.content && !stored().ownerRunning);
    // Written by a release that did not record an owner.
    rewrite(bytes.chopped(12));
    CHECK(stored().content == snapshot.content && !stored().ownerRunning);
    CHECK(stored().encoding == TextEncoding::Ansi);
    RecoveryManager::remove(snapshot.key);
}

void testExportFailures()
{
    // An export that cannot replace its destination leaves it alone.
    const QString locked = write(QStringLiteral("locked.html"), "old");
    {
        const HANDLE file = CreateFileW(reinterpret_cast<LPCWSTR>(locked.utf16()), GENERIC_READ,
                                        FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
        CHECK(file != INVALID_HANDLE_VALUE);
        CHECK(!ExportManager::exportHtml(QStringLiteral("# New"), locked, false));
        CloseHandle(file);
    }
    CHECK(read(locked) == "old");
    CHECK(ExportManager::exportHtml(QStringLiteral("# New"), locked, false));
    CHECK(read(locked).contains("New") && read(locked).contains("\r\n"));

    // A failure is reported although a longer export is still running.
    Window w;
    const QString quick = write(QStringLiteral("small.md"), "small");
    const QString large = write(QStringLiteral("large.md"), QByteArray("Some *text* here.\n\n").repeated(120000));
    const QString good = root->filePath(QStringLiteral("good.html"));
    QStringList targets { good, locked };
    const HANDLE lock = CreateFileW(reinterpret_cast<LPCWSTR>(locked.utf16()), GENERIC_READ,
                                    FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    CHECK(lock != INVALID_HANDLE_VALUE);
    QStringList events;
    QTimer robot;
    robot.setInterval(5);
    QObject::connect(&robot, &QTimer::timeout, qApp, [&] {
        QWidget* modal = QApplication::activeModalWidget();
        if (!modal)
            return;
        if (auto* dialog = qobject_cast<QFileDialog*>(modal)) {
            if (auto* name = dialog->findChild<QLineEdit*>(QStringLiteral("fileNameEdit")); name && !targets.isEmpty()
                && !dialog->property("answered").toBool()) {
                dialog->setProperty("answered", true);
                name->setText(targets.takeFirst());
                // Queued: a question it asks would otherwise block this timer.
                QMetaObject::invokeMethod(dialog, "accept", Qt::QueuedConnection);
            }
        } else if (auto* box = qobject_cast<QMessageBox*>(modal); box && box->button(QMessageBox::Yes)) {
            box->button(QMessageBox::Yes)->click(); // Replace the existing file?
        } else {
            events << (qobject_cast<QMessageBox*>(modal) ? QStringLiteral("failure") : QStringLiteral("success"));
            modal->close();
        }
    });
    robot.start();
    w.open(large);
    CHECK(QMetaObject::invokeMethod(&w.window, "doExportHtml", Qt::DirectConnection));
    w.open(quick);
    CHECK(QMetaObject::invokeMethod(&w.window, "doExportHtml", Qt::DirectConnection));
    CHECK(QTest::qWaitFor([&] { return events.size() >= 2; }, 30000));
    CHECK(events == QStringList({ QStringLiteral("failure"), QStringLiteral("success") }));
    if (events.size() < 2)
        std::printf("events: %s\n", qPrintable(events.join(QLatin1Char(','))));
    CHECK(QFile::exists(good));
    CloseHandle(lock);
}

void testMissingFile()
{
    Window w;
    const QString path = root->filePath(QStringLiteral("not yet.md"));
    int before = answered;
    answerNext(QMessageBox::No);
    w.window.openFilePaths({ path });
    CHECK(answered == before + 1 && !QFile::exists(path));

    before = answered;
    answerNext(QMessageBox::Yes);
    TabPage* page = w.open(path);
    CHECK(answered == before + 1 && QFile::exists(path));
    CHECK(page && page->model->editorMode() == EditorMode::Markdown && !page->model->isDirty());

    // The open tab of a deleted file is shown, never replaced by an empty file.
    if (page) {
        w.open(write(QStringLiteral("kept.md"), "only copy"));
        w.window.tabWidget()->currentPage()->editor->document()->setModified(false);
        const QString kept = root->filePath(QStringLiteral("kept.md"));
        CHECK(QFile::remove(kept));
        w.window.openFilePaths({ path });
        before = answered;
        w.window.openFilePaths({ kept });
        CHECK(answered == before && !QFile::exists(kept));
        CHECK(w.window.tabWidget()->currentPage()->editor->toPlainText() == QStringLiteral("only copy"));
    }

    // Names Windows cannot store are ignored, not asked about.
    before = answered;
    w.window.openFilePaths({ root->filePath(QStringLiteral("NUL")), root->filePath(QStringLiteral("a.md:b")),
                             root->filePath(QStringLiteral("no folder/a.md")) });
    CHECK(answered == before);
}

struct UrlCatcher : QObject {
    Q_OBJECT
public:
    QStringList paths;
public slots:
    void open(const QUrl& url) { paths.append(url.toLocalFile()); }
};

void testBrowserPages()
{
    UrlCatcher browser;
    QDesktopServices::setUrlHandler(QStringLiteral("file"), &browser, "open");
    Window w;
    w.open(write(QStringLiteral("page.md"), "# One\n\n<img src=x onerror=alert(1)>\n"));
    CHECK(QMetaObject::invokeMethod(&w.window, "doPreviewBrowser", Qt::DirectConnection));
    CHECK(QMetaObject::invokeMethod(&w.window, "printDocument", Qt::DirectConnection));
    QDesktopServices::unsetUrlHandler(QStringLiteral("file"));
    CHECK(browser.paths.size() == 2 && browser.paths.value(0) != browser.paths.value(1));
    for (const QString& path : browser.paths) {
        const QByteArray page = read(path);
        CHECK(page.contains("One</h1>") && page.contains("script-src 'nonce-") && page.contains("<base href="));
    }
    CHECK(!read(browser.paths.value(0)).contains("window.print()"));
    CHECK(read(browser.paths.value(1)).contains("window.print()"));

    // Only pages older than a day go.
    QFile old(browser.paths.value(0));
    CHECK(old.open(QIODevice::ReadWrite)
          && old.setFileTime(QDateTime::currentDateTime().addDays(-2), QFileDevice::FileModificationTime));
    old.close();
    TemporaryPages::removeOld();
    CHECK(!old.exists() && QFile::exists(browser.paths.value(1)));
    QFile::remove(browser.paths.value(1));
}

void testRename()
{
    QDir(root->path()).mkpath(QStringLiteral("rename/sub"));
    const QString folder = root->filePath(QStringLiteral("rename"));
    const QString lower = write(QStringLiteral("rename/readme.md"), "text");
    write(QStringLiteral("rename/other.md"), "other");
    QFileSystemModel model;
    model.setRootPath(folder);
    CHECK(QTest::qWaitFor([&] { return model.rowCount(model.index(folder)) == 3; }, 5000));

    CHECK(WorkspaceFileOps::renamePath(lower, QStringLiteral("README.md")) == folder + QStringLiteral("/README.md"));
    CHECK(WorkspaceFileOps::renamePath(folder + QStringLiteral("/sub"), QStringLiteral("SUB"))
          == folder + QStringLiteral("/SUB"));
    CHECK(QDir(folder).entryList(QDir::AllEntries | QDir::NoDotAndDotDot, QDir::Name)
          == QStringList({ "README.md", "SUB", "other.md" }));
    CHECK(WorkspaceFileOps::renamePath(folder + QStringLiteral("/README.md"), QStringLiteral("other.md")).isEmpty());
    CHECK(read(folder + QStringLiteral("/other.md")) == "other");
    // The panel shows the new name.
    CHECK(QTest::qWaitFor([&] {
        return model.index(folder + QStringLiteral("/README.md")).data().toString() == QStringLiteral("README.md");
    }, 5000));

    // Through the panel's rename box.
    QString current = folder + QStringLiteral("/README.md");
    WorkspaceRenameDelegate delegate([&](const QModelIndex&) { return current; });
    QStringList renamed;
    QObject::connect(&delegate, &WorkspaceRenameDelegate::renamed, &delegate,
                     [&](const QString&, const QString& to) { renamed.append(to); });
    QLineEdit box;
    int before = answered;
    box.setText(QStringLiteral("Readme.md"));
    delegate.setModelData(&box, &model, {});
    CHECK(answered == before && renamed == QStringList({ folder + QStringLiteral("/Readme.md") }));
    current = renamed.value(0);

    const HANDLE lock = CreateFileW(reinterpret_cast<LPCWSTR>(current.utf16()), GENERIC_READ, FILE_SHARE_READ,
                                    nullptr, OPEN_EXISTING, 0, nullptr);
    CHECK(lock != INVALID_HANDLE_VALUE);
    for (const char* name : { "new.md", "a:b.md" }) {
        box.setText(QLatin1String(name));
        answerNext(QMessageBox::Ok);
        delegate.setModelData(&box, &model, {});
    }
    CloseHandle(lock);
    CHECK(answered == before + 2 && renamed.size() == 1);
}

// Screen readers announce an icon-only button by its accessible name.
void testButtonNames()
{
    Window w;
    CHECK(QMetaObject::invokeMethod(&w.window, "openFind", Qt::DirectConnection));
    CHECK(QMetaObject::invokeMethod(&w.window, "openWorkspaceSearch", Qt::DirectConnection, Q_ARG(bool, true)));
    SourceControlPanel git;
    TerminalPanel terminal;
    QList<QWidget*> parents { &w.window, &git, &terminal };
    int seen = 0;
    for (QWidget* parent : parents) {
        for (const QAbstractButton* button : parent->findChildren<QAbstractButton*>()) {
            if (button->objectName() == QLatin1String("qt_menubar_ext_button")
                || button->objectName() == QLatin1String("qt_toolbar_ext_button")
                || button->objectName() == QLatin1String("toolbarOverflowButton"))
                continue; // Qt's own
            ++seen;
            if (button->text().isEmpty() && button->accessibleName().isEmpty()) {
                CHECK(!"button without a name");
                std::printf("  %s %s\n", button->metaObject()->className(), qPrintable(button->objectName()));
            }
        }
    }
    CHECK(seen > 40);
}
} // namespace

int main(int argc, char* argv[])
{
    if (QDir(QStringLiteral(FASTMD_QT_PLATFORMS_DIR)).exists(QStringLiteral("qoffscreen.dll")))
        qputenv("QT_QPA_PLATFORM_PLUGIN_PATH", QStringLiteral(FASTMD_QT_PLATFORMS_DIR).toLocal8Bit());
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QApplication app(argc, argv);
    QCoreApplication::setOrganizationName(QStringLiteral("FastMDTests"));
    QCoreApplication::setApplicationName(QStringLiteral("DocumentFileTest"));
    QStandardPaths::setTestModeEnabled(true);
    QTemporaryDir files;
    QTemporaryDir settings;
    CHECK(files.isValid() && settings.isValid());
    root = &files;
    QSettings::setDefaultFormat(QSettings::IniFormat);
    QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, settings.path());
    testCodePage();
    testUtf16Markdown();
    testBinary();
    testDeletedFile();
    testWorkspaceDeletion();
    testRecoveryOwner();
    testExportFailures();
    testMissingFile();
    testBrowserPages();
    testRename();
    testButtonNames();
    std::printf("%d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}

#include "DocumentFileTest.moc"
