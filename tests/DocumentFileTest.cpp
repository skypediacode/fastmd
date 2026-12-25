// Opening and saving real files through a real MainWindow that is never shown,
// so no startup task, WebView2 or user setting is involved.
#include "DocumentModel.h"
#include "MainWindow.h"
#include "MainWindowTextIO.h"
#include "MarkdownEditor.h"
#include "TabWidget.h"

#include <QAbstractButton>
#include <QApplication>
#include <QDir>
#include <QFile>
#include <QMessageBox>
#include <QSettings>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTimer>
#include <cstdio>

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
    std::printf("%d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
