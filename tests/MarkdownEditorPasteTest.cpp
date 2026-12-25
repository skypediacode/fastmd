// Real MarkdownEditor and clipboard (offscreen, so the user's own clipboard is
// untouched). Guards Paste as Plain Text, and that Ctrl+V keeps Smart Paste.
#include "MainWindowTextIO.h"
#include "MarkdownEditor.h"

#include <QApplication>
#include <QClipboard>
#include <QDir>
#include <QImage>
#include <QKeyEvent>
#include <QMimeData>
#include <QTemporaryDir>
#include <QTest>
#include <QTextBlock>
#include <QTextCursor>
#include <QTextDocument>
#include <QUrl>
#include <cstdio>

namespace {
int failures = 0;
int checks = 0;
void check(bool ok, const char* expression, int line)
{
    ++checks;
    if (!ok) {
        ++failures;
        std::printf("FAIL line %d: %s\n", line, expression);
    }
}
#define CHECK(x) check((x), #x, __LINE__)

struct Editor {
    MarkdownEditor editor{ nullptr, 14 };

    explicit Editor(const QString& text = QString())
    {
        editor.setAttribute(Qt::WA_DontShowOnScreen);
        editor.resize(800, 400);
        editor.setPlainText(text);
        editor.show();
        QApplication::processEvents();
    }
    void select(int from, int to)
    {
        QTextCursor cursor = editor.textCursor();
        cursor.setPosition(from);
        cursor.setPosition(to, QTextCursor::KeepAnchor);
        editor.setTextCursor(cursor);
    }
    QString text() const { return editor.toPlainText(); }
    void smartPaste() { QTest::keyClick(&editor, Qt::Key_V, Qt::ControlModifier); }
};

const QString kUrl = QStringLiteral("https://example.com/a?b=1&c=2");

void copyText(const QString& text) { QApplication::clipboard()->setText(text); }

// Everything a document can hold must come back out of the editor unchanged,
// because this is what Save, Auto Save and recovery write.
void exactText()
{
    const QString exact = QStringLiteral("Prix\u00a0: 5\u202f000\u00a0\u20ac\n"
                                         "a\u2028b\u200bc\u00add\n\ttab \U0001F600\n");
    Editor e(exact);
    CHECK(e.text() == exact);
    CHECK(encodeWithLineEnding(e.text(), windowsLineEnding(), TextEncoding::Utf8)
          == QString(exact).replace(QLatin1Char('\n'), QStringLiteral("\r\n")).toUtf8());
    CHECK(e.text().size() == e.editor.document()->characterCount() - 1);

    // Cut and paste, and a formatting command that rewrites the text.
    e.editor.selectAll();
    e.editor.cut();
    CHECK(e.text().isEmpty());
    CHECK(QApplication::clipboard()->text() == exact);
    e.editor.pasteAsPlainText();
    CHECK(e.text() == exact);

    Editor math(QStringLiteral("x\u00a0y"));
    math.editor.selectAll();
    math.editor.fmtMathBlock();
    CHECK(math.text() == QStringLiteral("$$\nx\u00a0y\n$$"));
    Editor mark(QStringLiteral("x\u00a0y"));
    mark.editor.selectAll();
    mark.editor.fmtHighlight();
    CHECK(mark.text().contains(QStringLiteral("x\u00a0y")));
}

void urls()
{
    copyText(kUrl);
    Editor e;
    e.editor.pasteAsPlainText();
    CHECK(e.text() == kUrl);
    e.editor.undo();
    CHECK(e.text().isEmpty());
    e.editor.redo();
    CHECK(e.text() == kUrl);

    // Over a selection: replaces it instead of making a link, in one undo step.
    Editor s(QStringLiteral("see docs here"));
    s.select(4, 8);
    s.editor.pasteAsPlainText();
    CHECK(s.text() == QStringLiteral("see %1 here").arg(kUrl));
    CHECK(!s.editor.textCursor().hasSelection());
    CHECK(s.editor.textCursor().position() == 4 + kUrl.size());
    s.editor.undo();
    CHECK(s.text() == QStringLiteral("see docs here"));
    s.editor.redo();
    CHECK(s.text() == QStringLiteral("see %1 here").arg(kUrl));

    // Surrounding whitespace, which Smart Paste trims, is kept.
    copyText(QStringLiteral("  ") + kUrl + QStringLiteral("\n"));
    Editor w;
    w.editor.pasteAsPlainText();
    CHECK(w.text() == QStringLiteral("  ") + kUrl + QStringLiteral("\n"));
}

void content()
{
    const QString cases[] = {
        QStringLiteral("one\ntwo\n\n  three\tfour"),
        QString::fromUtf8("Ti\xE1\xBA\xBFng Vi\xE1\xBB\x87t \xE6\x97\xA5\xE6\x9C\xAC \xF0\x9F\x98\x80 e\xCC\x81"),
        QStringLiteral("# Title\n\n- [ ] **bold** [x](y) `code`\n\n| a | b |\n|---|---|\n"),
        QStringLiteral("<b>not html</b> &amp; $x$"),
    };
    for (const QString& text : cases) {
        copyText(text);
        Editor e(QStringLiteral("AB"));
        e.select(1, 1);
        e.editor.pasteAsPlainText();
        CHECK(e.text() == QLatin1Char('A') + text + QLatin1Char('B'));
        e.editor.undo();
        CHECK(e.text() == QStringLiteral("AB"));
    }

    copyText(QStringLiteral("one\r\ntwo\rthree"));
    Editor crlf;
    crlf.editor.pasteAsPlainText();
    CHECK(crlf.text() == QStringLiteral("one\ntwo\nthree"));

    copyText(QStringLiteral("1\n2"));
    Editor multi(QStringLiteral("a\nb\nc"));
    multi.select(0, 3);
    multi.editor.pasteAsPlainText();
    CHECK(multi.text() == QStringLiteral("1\n2\nc"));
    multi.editor.undo();
    CHECK(multi.text() == QStringLiteral("a\nb\nc"));
}

void otherFormats(const QTemporaryDir& dir)
{
    // Text wins over the HTML and image flavors copied beside it.
    auto* rich = new QMimeData;
    rich->setText(QStringLiteral("plain"));
    rich->setHtml(QStringLiteral("<b>rich</b>"));
    QImage image(4, 4, QImage::Format_RGB32);
    image.fill(Qt::red);
    rich->setImageData(image);
    QApplication::clipboard()->setMimeData(rich);
    Editor e;
    e.editor.setDocumentPath(dir.filePath(QStringLiteral("doc.md")));
    e.editor.pasteAsPlainText();
    CHECK(e.text() == QStringLiteral("plain"));
    CHECK(!QDir(dir.filePath(QStringLiteral("assets"))).exists());

    // No plain text: nothing happens, and a selection survives.
    const auto doesNothing = [](int line) {
        Editor n(QStringLiteral("keep"));
        n.select(0, 4);
        const int undoSteps = n.editor.document()->availableUndoSteps();
        n.editor.pasteAsPlainText();
        check(n.text() == QStringLiteral("keep"), "text unchanged", line);
        check(n.editor.textCursor().selectedText() == QStringLiteral("keep"), "selection kept", line);
        check(n.editor.document()->availableUndoSteps() == undoSteps, "no undo step", line);
    };
    QApplication::clipboard()->clear();
    doesNothing(__LINE__);
    copyText(QString());
    doesNothing(__LINE__);
    QApplication::clipboard()->setImage(image);
    doesNothing(__LINE__);
    auto* files = new QMimeData;
    files->setUrls({ QUrl::fromLocalFile(dir.filePath(QStringLiteral("a.png"))) });
    QApplication::clipboard()->setMimeData(files);
    doesNothing(__LINE__);
    auto* html = new QMimeData;
    html->setHtml(QStringLiteral("<b>rich</b>"));
    QApplication::clipboard()->setMimeData(html);
    doesNothing(__LINE__);

    copyText(QStringLiteral("text"));
    Editor readOnly(QStringLiteral("keep"));
    readOnly.editor.setReadOnly(true);
    readOnly.editor.pasteAsPlainText();
    CHECK(readOnly.text() == QStringLiteral("keep"));
}

void columnSelection()
{
    Editor e(QStringLiteral("abc\nabc"));
    const auto point = [&](int line) {
        QTextCursor cursor(e.editor.document()->findBlockByNumber(line));
        cursor.setPosition(cursor.block().position() + 1);
        const QRect rect = e.editor.cursorRect(cursor);
        return QPoint(rect.left() + 1, rect.center().y());
    };
    QWidget* viewport = e.editor.viewport();
    QTest::mousePress(viewport, Qt::LeftButton, Qt::AltModifier, point(0));
    QTest::mouseMove(viewport, point(1));
    QTest::mouseRelease(viewport, Qt::LeftButton, Qt::AltModifier, point(1));
    copyText(QStringLiteral("--"));
    e.editor.pasteAsPlainText();
    CHECK(e.text() == QStringLiteral("a--bc\na--bc"));
    e.editor.undo();
    CHECK(e.text() == QStringLiteral("abc\nabc"));
}

// Ctrl+Shift+V is the window's menu shortcut: the editor must neither claim the
// chord first nor treat it as Ctrl+V.
void editorLeavesChordToMenu()
{
    copyText(kUrl);
    Editor e;
    QKeyEvent claim(QEvent::ShortcutOverride, Qt::Key_V, Qt::ControlModifier | Qt::ShiftModifier);
    claim.ignore();
    QApplication::sendEvent(&e.editor, &claim);
    CHECK(!claim.isAccepted());
    QTest::keyClick(&e.editor, Qt::Key_V, Qt::ControlModifier | Qt::ShiftModifier);
    CHECK(e.text().isEmpty());
}

void smartPasteUnchanged(const QTemporaryDir& dir)
{
    copyText(kUrl);
    Editor e;
    e.smartPaste();
    CHECK(e.text() == QStringLiteral("[link text](%1)").arg(kUrl));
    CHECK(e.editor.textCursor().selectedText() == QStringLiteral("link text"));
    e.editor.undo();
    CHECK(e.text().isEmpty());

    Editor s(QStringLiteral("see docs here"));
    s.select(4, 8);
    s.smartPaste();
    CHECK(s.text() == QStringLiteral("see [docs](%1) here").arg(kUrl));

    Editor inside(QStringLiteral("[a](b)"));
    inside.select(4, 5);
    inside.smartPaste();
    CHECK(inside.text() == QStringLiteral("[a](%1)").arg(kUrl));

    Editor code;
    code.editor.setMarkdownMode(false);
    code.smartPaste();
    CHECK(code.text() == kUrl);

    copyText(QStringLiteral("plain\ntext"));
    Editor t;
    t.smartPaste();
    CHECK(t.text() == QStringLiteral("plain\ntext"));

    QImage image(4, 4, QImage::Format_RGB32);
    image.fill(Qt::red);
    QApplication::clipboard()->setImage(image);
    Editor i;
    i.editor.setDocumentPath(dir.filePath(QStringLiteral("doc.md")));
    i.smartPaste();
    CHECK(i.text().startsWith(QStringLiteral("![](assets/")));
    CHECK(QDir(dir.filePath(QStringLiteral("assets"))).entryList(QDir::Files).size() == 1);
}
} // namespace

int main(int argc, char** argv)
{
    // The offscreen platform is not deployed beside the test executables.
    if (QDir(QStringLiteral(FASTMD_QT_PLATFORMS_DIR)).exists(QStringLiteral("qoffscreen.dll")))
        qputenv("QT_QPA_PLATFORM_PLUGIN_PATH", QStringLiteral(FASTMD_QT_PLATFORMS_DIR).toLocal8Bit());
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QApplication app(argc, argv);
    QTemporaryDir dir;
    CHECK(dir.isValid());
    exactText();
    urls();
    content();
    otherFormats(dir);
    columnSelection();
    editorLeavesChordToMenu();
    smartPasteUnchanged(dir);
    std::printf("%d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
