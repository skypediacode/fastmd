// Ctrl+hover and Ctrl+Click in a real MarkdownEditor, and agreement between the
// links the Editor finds and the ones the Preview renders for the same source.
#include "ExportManager.h"
#include "LinkNavigation.h"
#include "MarkdownEditor.h"
#include "MarkdownLinks.h"

#include <QApplication>
#include <QMenu>
#include <QRegularExpression>
#include <QSignalSpy>
#include <QTest>
#include <QTextBlock>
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
    QSignalSpy activated{ &editor, &MarkdownEditor::linkActivated };

    explicit Editor(const QString& text)
    {
        editor.setAttribute(Qt::WA_DontShowOnScreen);
        editor.resize(800, 400);
        editor.setPlainText(text);
        editor.show();
        QApplication::processEvents();
    }
    QPoint point(int line, int column)
    {
        const QTextBlock block = editor.document()->findBlockByNumber(line);
        QTextCursor cursor(block);
        cursor.setPosition(block.position() + column);
        const QRect rect = editor.cursorRect(cursor);
        return QPoint(rect.left() + 3, rect.center().y());
    }
    void hover(const QPoint& pos, Qt::KeyboardModifiers modifiers)
    {
        QMouseEvent move(QEvent::MouseMove, pos, editor.viewport()->mapToGlobal(pos),
                         Qt::NoButton, Qt::NoButton, modifiers);
        QApplication::sendEvent(editor.viewport(), &move);
    }
    void drag(const QPoint& from, const QPoint& to)
    {
        QTest::mousePress(editor.viewport(), Qt::LeftButton, Qt::ControlModifier, from);
        QMouseEvent move(QEvent::MouseMove, to, editor.viewport()->mapToGlobal(to),
                         Qt::NoButton, Qt::LeftButton, Qt::ControlModifier);
        QApplication::sendEvent(editor.viewport(), &move);
        QTest::mouseRelease(editor.viewport(), Qt::LeftButton, Qt::ControlModifier, to);
    }
    bool hovering() const
    {
        return editor.viewport()->cursor().shape() == Qt::PointingHandCursor;
    }
    bool underlined() const
    {
        for (const auto& selection : editor.extraSelections()) {
            if (selection.format.underlineStyle() == QTextCharFormat::SingleUnderline)
                return true;
        }
        return false;
    }
};

const QString kText = QStringLiteral("see [notes](a.md) now\nplain text\n[bad](javascript:x)\n[r]\n\n[r]: b.md\n");

void testClicks()
{
    Editor e(kText);
    // Loading leaves its own block formatting behind; links must add nothing.
    const int undoSteps = e.editor.document()->availableUndoSteps();
    const int revision = e.editor.document()->revision();
    const QPoint link = e.point(0, 6);
    QTest::mouseClick(e.editor.viewport(), Qt::LeftButton, Qt::NoModifier, link);
    CHECK(e.activated.isEmpty());
    CHECK(e.editor.textCursor().position() == 6);

    QTest::mouseClick(e.editor.viewport(), Qt::LeftButton, Qt::ControlModifier, link);
    CHECK(e.activated.size() == 1);
    CHECK(!e.activated.isEmpty() && e.activated.takeFirst().at(0).toString() == QStringLiteral("a.md"));

    QTest::mouseClick(e.editor.viewport(), Qt::LeftButton, Qt::ControlModifier, e.point(3, 1));
    CHECK(!e.activated.isEmpty() && e.activated.takeFirst().at(0).toString() == QStringLiteral("b.md"));

    QTest::mouseClick(e.editor.viewport(), Qt::LeftButton, Qt::ControlModifier, e.point(1, 3));
    QTest::mouseClick(e.editor.viewport(), Qt::LeftButton, Qt::ControlModifier | Qt::ShiftModifier, link);
    QTest::mouseClick(e.editor.viewport(), Qt::RightButton, Qt::ControlModifier, link);
    // Past the end of a line that ends in a link, and below the last line.
    const QPoint end = e.point(2, 19);
    QTest::mouseClick(e.editor.viewport(), Qt::LeftButton, Qt::ControlModifier, end + QPoint(120, 0));
    QTest::mouseClick(e.editor.viewport(), Qt::LeftButton, Qt::ControlModifier, QPoint(link.x(), 380));
    CHECK(e.activated.isEmpty());

    e.drag(e.point(0, 5), e.point(0, 14));
    CHECK(e.activated.isEmpty());
    CHECK(e.editor.textCursor().selectedText() == QStringLiteral("notes](a."));

    CHECK(e.editor.toPlainText() == kText);
    CHECK(e.editor.document()->availableUndoSteps() == undoSteps);
    CHECK(e.editor.document()->revision() == revision);
}

void testHover()
{
    Editor e(kText);
    const QPoint link = e.point(0, 6);
    e.hover(link, Qt::NoModifier);
    CHECK(!e.hovering() && !e.underlined());
    e.hover(link, Qt::ControlModifier);
    CHECK(e.hovering() && e.underlined());
    e.hover(e.point(1, 3), Qt::ControlModifier);
    CHECK(!e.hovering() && !e.underlined());
    e.hover(e.point(2, 2), Qt::ControlModifier);
    CHECK(!e.hovering());

    e.hover(link, Qt::ControlModifier);
    QTest::keyRelease(&e.editor, Qt::Key_Control);
    CHECK(!e.hovering() && !e.underlined());

    e.hover(link, Qt::ControlModifier);
    QEvent leave(QEvent::Leave);
    QApplication::sendEvent(e.editor.viewport(), &leave);
    CHECK(!e.hovering() && !e.underlined());

    e.hover(link, Qt::ControlModifier);
    CHECK(e.hovering());
    e.editor.textCursor().insertText(QStringLiteral("x"));
    CHECK(!e.hovering() && !e.underlined());

    // The cached index follows edits: this removes the definition of [r].
    e.editor.setPlainText(QStringLiteral("[r]\n"));
    e.hover(e.point(0, 1), Qt::ControlModifier);
    CHECK(!e.hovering());

    e.editor.setPlainText(kText);
    e.editor.setMarkdownMode(false);
    e.hover(link, Qt::ControlModifier);
    CHECK(!e.hovering());
}

void testPreviewAgreement()
{
    const QString source = QStringLiteral("D:/notes/source.md");
    const QString text = QStringLiteral(R"MD(---
title: "[no](front.md)"
---
# Heading [h](head.md)

[a](a.md) [b](../b%20c.md#x) [c](<c d.md>) [d](d e.md) [e](ghi%20chú.md) [f](C%23.md)
[g](C:\docs\g.md) [h](C:/docs/a_b.md) [i](\\server\share\i.md) [j](50%2525.md) [k](100%.md)
[l](#liên-kết) [m](a(1).md) [n](n.md "title") [o](x.md?a=1&b=2) ![img](img.png)

[full][ref] [ref][] [ref] [none] text[^1] <https://example.com/x> <me@example.com> https://bare.example

[![badge](b.png)](badge.md) `[code](code.md)` \[esc](esc.md)

- [list](list.md)
  - [nested](nested.md)

| T |
|---|
| [cell](cell.md) |

> [quote](quote.md)

```
[fence](fence.md)
```

    [indented](indented.md)

<!-- [comment](comment.md) -->

[ref]: ref%20file.md "Title"
[^1]: Footnote
)MD");

    QStringList rendered;
    static const QRegularExpression hrefRe(QStringLiteral("<a\\b[^>]*\\bhref=\"([^\"]*)\""));
    auto it = hrefRe.globalMatch(ExportManager::markdownToPreviewHtml(text));
    while (it.hasNext()) {
        QString href = it.next().captured(1);
        href.replace(QStringLiteral("&amp;"), QStringLiteral("&"));
        if (href.startsWith(QLatin1String("#fn")))
            continue;
        rendered << LinkNavigation::describe(LinkNavigation::classify(href, source));
    }

    const QStringList lines = text.split(u'\n');
    const MarkdownLinks::Index index = MarkdownLinks::buildIndex(
        text, ExportManager::findYamlFrontMatter(text).lineCount);
    QStringList found;
    for (int line = 0; line < lines.size(); ++line) {
        if (lines.at(line).startsWith(QLatin1String("[ref]:")))
            continue;  // clickable in the Editor, invisible in the Preview
        for (int column = 0; column < lines.at(line).size();) {
            const MarkdownLinks::Link link = MarkdownLinks::linkAt(
                [&](int n) { return lines.at(n); }, int(lines.size()), line, column, index);
            if (!link.isValid()) {
                ++column;
                continue;
            }
            found << LinkNavigation::describe(LinkNavigation::classify(link.href, source));
            int end = link.end;
            for (int n = link.firstLine; n < line; ++n)
                end -= int(lines.at(n).size()) + 1;
            column = end;
        }
    }
    CHECK(rendered.size() > 20);
    CHECK(found == rendered);
    if (found != rendered) {
        for (qsizetype i = 0; i < qMax(found.size(), rendered.size()); ++i)
            std::printf("  editor: %-50s preview: %s\n", qPrintable(found.value(i)),
                        qPrintable(rendered.value(i)));
    }
}
} // namespace

int main(int argc, char** argv)
{
    QApplication app(argc, argv);
    testClicks();
    testHover();
    testPreviewAgreement();
    std::printf("MarkdownEditorLinkTest: %d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
