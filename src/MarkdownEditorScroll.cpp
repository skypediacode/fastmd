// Smooth scrolling for MarkdownEditor.
//
// QPlainTextEdit scrolls in whole visual lines and offers no pixel offset, so
// the fraction of a line is rendered by moving the viewport up by
// m_scrollOffsetPx: the editor's own top edge clips it, and everything painted
// in viewport coordinates (text, selections, code-block cards, hit testing)
// moves with it. Only the gutter, a sibling widget, is shifted by hand.
#include "MarkdownEditor.h"

#include <QApplication>
#include <QHideEvent>
#include <QScreen>
#include <QScrollBar>
#include <QTextLayout>
#include <QTimer>
#include <QWheelEvent>

#include <cmath>
#include <utility>

#ifdef Q_OS_WIN
#include <windows.h>
#endif

namespace {
constexpr int kWheelNotch = 120;
constexpr int kSmoothScrollDurationMs = 120;
// After a fine-grained delta, everything that follows within this window is
// treated as the same touchpad or free-spinning wheel gesture.
constexpr qint64 kFineInputWindowMs = 250;

// Windows "Show animations in Windows". Chromium reads the same setting for
// the Preview, so both panes stop animating together.
bool systemAnimationsEnabled()
{
#ifdef Q_OS_WIN
    BOOL enabled = TRUE;
    if (SystemParametersInfoW(SPI_GETCLIENTAREAANIMATION, 0, &enabled, 0))
        return enabled != FALSE;
#endif
    return true;
}
} // namespace

void MarkdownEditor::setSmoothScrollingEnabled(bool enabled)
{
    if (m_smoothScrolling == enabled)
        return;
    m_smoothScrolling = enabled;
    if (!enabled) {
        stopScrollAnimation();
        clearScrollOffset();
    }
}

bool MarkdownEditor::isScrollAnimating() const
{
    return m_scrollAnimTimer && m_scrollAnimTimer->isActive();
}

double MarkdownEditor::scrollPosition() const
{
    const int line = verticalScrollBar()->value();
    if (m_scrollOffsetPx <= 0)
        return line;
    return line + m_scrollOffsetPx / visualLineHeight(line);
}

void MarkdownEditor::setScrollPosition(double lines)
{
    stopScrollAnimation();
    applyScrollPosition(lines, m_smoothScrolling && isVisible());
}

// The distance QPlainTextEdit moves the view when its top visual line goes from
// `line` to `line + 1` (QPlainTextEditPrivate::verticalOffset()), so a full
// offset meets the next whole line without a jump.
qreal MarkdownEditor::visualLineHeight(int line) const
{
    const QTextBlock block = document()->findBlockByLineNumber(line);
    if (block.isValid()) {
        const qreal blockHeight = blockBoundingRect(block).height();
        const QTextLayout* layout = block.layout();
        const int count = layout ? layout->lineCount() : 0;
        const int index = line - block.firstLineNumber();
        if (count > 0 && index >= 0 && index < count) {
            const qreal top = index > 0 ? layout->lineAt(index - 1).naturalTextRect().bottom() : 0.0;
            const qreal bottom = index + 1 < count
                ? layout->lineAt(index).naturalTextRect().bottom()
                : blockHeight;
            if (bottom > top)
                return bottom - top;
        }
    }
    return qMax(1, fontMetrics().lineSpacing());
}

int MarkdownEditor::gutterContentTop() const
{
    return viewport()->geometry().top() - m_lineNumbers->geometry().top();
}

void MarkdownEditor::setScrollOffset(int pixels)
{
    if (pixels == m_scrollOffsetPx)
        return;
    const QMargins margins = viewportMargins();
    const int naturalTop = margins.top() + m_scrollOffsetPx;
    m_scrollOffsetPx = pixels;
    const bool wasApplying = std::exchange(m_applyingScroll, true);
    setViewportMargins(margins.left(), naturalTop - pixels, margins.right(), margins.bottom());
    m_applyingScroll = wasApplying;
    m_lineNumbers->update();
}

void MarkdownEditor::clearScrollOffset()
{
    stopScrollAnimation();
    if (m_scrollOffsetPx == 0)
        return;
    setScrollOffset(0);
    emit scrollPositionChanged();
}

void MarkdownEditor::applyScrollPosition(double lines, bool allowOffset)
{
    QScrollBar* bar = verticalScrollBar();
    const int maximum = bar->maximum();
    const double position = qBound(0.0, lines, double(qMax(0, maximum)));

    int line = 0;
    int offset = 0;
    if (allowOffset) {
        line = int(std::floor(position));
        if (line < maximum) {
            const qreal height = visualLineHeight(line);
            offset = qRound((position - line) * height);
            if (offset >= qRound(height)) {
                ++line;
                offset = 0;
            }
        } else {
            line = maximum;
        }
    } else {
        line = qRound(position);
    }

    const bool lineChanged = bar->value() != line;
    if (!lineChanged && offset == m_scrollOffsetPx)
        return;
    const bool wasApplying = std::exchange(m_applyingScroll, true);
    if (lineChanged)
        bar->setValue(line);
    setScrollOffset(offset);
    m_applyingScroll = wasApplying;
    emit scrollPositionChanged();
}

void MarkdownEditor::onVerticalScrollValueChanged()
{
    if (m_applyingScroll)
        return;
    // Someone else scrolled -- keyboard, scrollbar, Find, Go To, an edit, or
    // QPlainTextEdit's own wheel handling. Their line is the whole position.
    stopScrollAnimation();
    setScrollOffset(0);
    emit scrollPositionChanged();
}

// A caret moved into the partly hidden top line brings that line fully into
// view, as QPlainTextEdit does for any line it considers off-screen.
void MarkdownEditor::revealCursorFromScrollOffset()
{
    if (m_scrollOffsetPx > 0 && cursorRect().top() < m_scrollOffsetPx)
        setScrollPosition(verticalScrollBar()->value());
}

void MarkdownEditor::hideEvent(QHideEvent* event)
{
    // A hidden editor rests on a whole line, so a tab switch or a transfer
    // never leaves an animation running or a viewport offset behind.
    if (isScrollAnimating()) {
        stopScrollAnimation();
        applyScrollPosition(m_scrollAnimTo, false);
    } else if (m_scrollOffsetPx > 0) {
        applyScrollPosition(scrollPosition(), false);
    }
    QPlainTextEdit::hideEvent(event);
}

// The wheel over the vertical scrollbar scrolls the same way as over the text.
bool MarkdownEditor::eventFilter(QObject* watched, QEvent* event)
{
    if (event->type() == QEvent::Wheel && watched == verticalScrollBar() && m_smoothScrolling
        && handleSmoothWheel(static_cast<QWheelEvent*>(event)))
        return true;
    return QPlainTextEdit::eventFilter(watched, event);
}

bool MarkdownEditor::handleSmoothWheel(QWheelEvent* event)
{
    if (event->modifiers() != Qt::NoModifier || !isVisible())
        return false;
    const QPoint angle = event->angleDelta();
    if (angle.y() == 0 || qAbs(angle.x()) > qAbs(angle.y()))
        return false;
    QScrollBar* bar = verticalScrollBar();
    if (bar->maximum() <= bar->minimum())
        return false;

    const int delta = angle.y();
    const bool fineDelta = delta % kWheelNotch != 0 || !event->pixelDelta().isNull();
    const bool fine = fineDelta
        || (m_fineWheelClock.isValid() && m_fineWheelClock.elapsed() < kFineInputWindowMs);
    if (fine)
        m_fineWheelClock.start();

    // QAbstractSlider's rule: wheelScrollLines() per notch, at most one page
    // per event. A "one screen at a time" system setting reads as <= 0.
    const int pageStep = qMax(1, bar->pageStep());
    const int linesPerNotch = QApplication::wheelScrollLines() > 0
        ? QApplication::wheelScrollLines() : pageStep;
    const double lines = qBound(-double(pageStep),
                                -double(delta) / kWheelNotch * linesPerNotch,
                                double(pageStep));

    const double current = scrollPosition();
    const double base = isScrollAnimating() ? m_scrollAnimTo : current;
    if (qFuzzyCompare(qBound(0.0, base + lines, double(bar->maximum())) + 1.0, current + 1.0)
        && !isScrollAnimating())
        return false;

    if (fine || !systemAnimationsEnabled()) {
        // Touchpads and high-resolution wheels already arrive as many small
        // deltas carrying the system's own inertia; animating them again
        // would only add lag. They are applied at once, to the pixel.
        stopScrollAnimation();
        applyScrollPosition(base + lines, true);
        updateMicroFocus();
    } else {
        animateScrollBy(lines);
    }
    event->accept();
    return true;
}

void MarkdownEditor::animateScrollBy(double lines)
{
    const double current = scrollPosition();
    const double maximum = qMax(0, verticalScrollBar()->maximum());
    // Same direction extends the running target; a reversal, or a new
    // gesture, starts from where the view is now, so it turns at once.
    const bool extend = isScrollAnimating() && (m_scrollAnimTo - current) * lines > 0;
    const double target = qBound(0.0, (extend ? m_scrollAnimTo : current) + lines, maximum);
    if (qFuzzyCompare(target + 1.0, current + 1.0)) {
        stopScrollAnimation();
        return;
    }
    m_scrollAnimFrom = current;
    m_scrollAnimTo = target;
    m_scrollAnimClock.start();
    if (!m_scrollAnimTimer) {
        m_scrollAnimTimer = new QTimer(this);
        m_scrollAnimTimer->setTimerType(Qt::PreciseTimer);
        connect(m_scrollAnimTimer, &QTimer::timeout, this, &MarkdownEditor::stepScrollAnimation);
    }
    if (!m_scrollAnimTimer->isActive()) {
        const QScreen* s = screen();
        const qreal hz = s && s->refreshRate() > 1.0 ? s->refreshRate() : 60.0;
        m_scrollAnimTimer->setInterval(qBound(4, int(1000.0 / hz), 16));
        m_scrollAnimTimer->start();
    }
}

void MarkdownEditor::stepScrollAnimation()
{
    const double t = qMin(1.0, m_scrollAnimClock.elapsed() / double(kSmoothScrollDurationMs));
    if (t >= 1.0) {
        m_scrollAnimTimer->stop();
        applyScrollPosition(m_scrollAnimTo, true);
        updateMicroFocus();
        return;
    }
    const double eased = 1.0 - std::pow(1.0 - t, 3.0);
    applyScrollPosition(m_scrollAnimFrom + (m_scrollAnimTo - m_scrollAnimFrom) * eased, true);
}

void MarkdownEditor::stopScrollAnimation()
{
    if (m_scrollAnimTimer)
        m_scrollAnimTimer->stop();
}
