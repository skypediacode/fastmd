// Ctrl+hover and Ctrl+Click on Markdown links. MarkdownLinks finds the link,
// LinkNavigation says where it leads, MainWindow::followLink() opens it.
#include "MarkdownEditor.h"

#include "ExportManager.h"
#include "LinkNavigation.h"
#include "ThemePalette.h"

#include <QCursor>
#include <QGuiApplication>
#include <QKeyEvent>
#include <QTextBlock>
#include <QTimer>
#include <QToolTip>

namespace {
// Long enough that Ctrl+C and friends, pressed with the pointer resting on a
// link, are over before anything is looked up.
constexpr int kCtrlHoverDelayMs = 120;
constexpr int kUnfocusedPollMs = 100;
}

MarkdownEditor::LinkRange MarkdownEditor::linkAt(const QPoint& viewportPos)
{
    if (!m_markdownMode)
        return {};
    // cursorForPosition() snaps to the nearest character, so make sure the
    // pointer is really on one.
    const QTextCursor cursor = cursorForPosition(viewportPos);
    const QRect caret = cursorRect(cursor);
    const int slack = caret.height() / 2;
    if (viewportPos.y() < caret.top() - slack || viewportPos.y() > caret.bottom() + slack)
        return {};
    const QTextBlock block = cursor.block();
    const int column = cursor.positionInBlock() - (viewportPos.x() < caret.left() ? 1 : 0);
    const QString text = block.text();
    if (column < 0 || column >= text.size())
        return {};

    // A label can continue from or onto a neighboring line.
    const auto mayHoldLink = [](const QString& line) {
        return line.contains(QLatin1Char('[')) || line.contains(QLatin1Char(']'))
            || line.contains(QLatin1Char('<')) || line.contains(QLatin1Char(')'));
    };
    if (!mayHoldLink(text) && !(mayHoldLink(block.previous().text()) && mayHoldLink(block.next().text())))
        return {};

    if (m_linkIndexRevision != document()->revision()) {
        const QString source = toPlainText();
        m_linkIndex = MarkdownLinks::buildIndex(source,
                                                ExportManager::findYamlFrontMatter(source).lineCount);
        m_linkIndexRevision = document()->revision();
    }
    const MarkdownLinks::Link link = MarkdownLinks::linkAt(
        [this](int line) { return document()->findBlockByNumber(line).text(); },
        document()->blockCount(), block.blockNumber(), column, m_linkIndex);
    if (!link.isValid())
        return {};
    const int origin = document()->findBlockByNumber(link.firstLine).position();
    return { link.href, origin + link.start, origin + link.end };
}

void MarkdownEditor::updateLinkHover(const QPoint& viewportPos, Qt::KeyboardModifiers modifiers)
{
    if (modifiers != Qt::ControlModifier) {
        clearLinkHover();
        return;
    }
    const LinkRange link = linkAt(viewportPos);
    using Kind = LinkNavigation::Target::Kind;
    const LinkNavigation::Target target = link.isValid()
        ? LinkNavigation::classify(link.href, m_documentPath) : LinkNavigation::Target{};
    if (target.kind == Kind::Invalid || target.kind == Kind::Blocked) {
        clearLinkHover();
        return;
    }
    if (link.start == m_hoveredLink.start && link.end == m_hoveredLink.end)
        return;

    m_hoveredLink = link;
    viewport()->setCursor(Qt::PointingHandCursor);
    updateLineHighlight();
    const QString destination = LinkNavigation::describe(target);
    QToolTip::showText(viewport()->mapToGlobal(viewportPos),
                       destination.isEmpty() ? tr("Ctrl+Click to follow link")
                           : tr("Ctrl+Click to follow link\n%1").arg(destination), viewport());
    // Without focus the release of Ctrl is never delivered here.
    if (!hasFocus()) {
        auto* poll = new QTimer(this);
        connect(poll, &QTimer::timeout, this, [this, poll] {
            if (m_hoveredLink.isValid()
                && (hasFocus() || (QGuiApplication::queryKeyboardModifiers() & Qt::ControlModifier)))
                return;
            clearLinkHover();
            poll->deleteLater();
        });
        poll->start(kUnfocusedPollMs);
    }
}

void MarkdownEditor::clearLinkHover()
{
    if (!m_hoveredLink.isValid())
        return;
    m_hoveredLink = {};
    viewport()->setCursor(Qt::IBeamCursor);
    QToolTip::hideText();
    updateLineHighlight();
}

void MarkdownEditor::appendLinkHoverSelection(QList<QTextEdit::ExtraSelection>& selections) const
{
    if (!m_hoveredLink.isValid() || m_hoveredLink.end >= document()->characterCount())
        return;
    QTextEdit::ExtraSelection selection;
    selection.cursor = QTextCursor(document());
    selection.cursor.setPosition(m_hoveredLink.start);
    selection.cursor.setPosition(m_hoveredLink.end, QTextCursor::KeepAnchor);
    const QColor accent = ThemePalette::color(ThemePalette::Accent, m_dark);
    selection.format.setForeground(accent);
    selection.format.setUnderlineStyle(QTextCharFormat::SingleUnderline);
    selection.format.setUnderlineColor(accent);
    selections.append(selection);
}

bool MarkdownEditor::viewportEvent(QEvent* event)
{
    if (event->type() == QEvent::Leave)
        clearLinkHover();
    return QPlainTextEdit::viewportEvent(event);
}

void MarkdownEditor::keyReleaseEvent(QKeyEvent* event)
{
    if (event->key() == Qt::Key_Control)
        clearLinkHover();
    QPlainTextEdit::keyReleaseEvent(event);
}

void MarkdownEditor::scheduleLinkHover()
{
    if (!m_markdownMode || !viewport()->underMouse())
        return;
    QTimer::singleShot(kCtrlHoverDelayMs, this, [this] {
        if (viewport()->underMouse() && QGuiApplication::mouseButtons() == Qt::NoButton)
            updateLinkHover(viewport()->mapFromGlobal(QCursor::pos()),
                            QGuiApplication::queryKeyboardModifiers());
    });
}
