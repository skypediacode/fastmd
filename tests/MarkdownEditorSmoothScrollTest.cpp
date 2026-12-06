// Real MarkdownEditor driven by synthetic wheel events. Guards smooth
// scrolling: the disabled path stays QPlainTextEdit's whole-line scrolling, a
// notch animates to an exact whole-line target with sub-line steps between,
// rapid notches accumulate, a reversal turns at once, boundaries hold, any
// foreign scroll cancels, touchpad deltas apply immediately to the pixel, no
// timer outlives an animation, and a step stays cheap on a large document.
#include "MarkdownEditor.h"

#include <QApplication>
#include <QElapsedTimer>
#include <QKeyEvent>
#include <QScrollBar>
#include <QTest>
#include <QTimer>
#include <QWheelEvent>
#include <cmath>
#include <cstdio>
#include <functional>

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

bool near(double a, double b, double tolerance = 1e-6) { return std::abs(a - b) <= tolerance; }

QString lines(int count)
{
    QStringList list;
    list.reserve(count);
    for (int i = 0; i < count; ++i)
        list.append(QStringLiteral("Line %1 of the smooth scrolling fixture").arg(i + 1));
    return list.join(u'\n');
}

struct Editor {
    MarkdownEditor editor{ nullptr, 14 };

    explicit Editor(const QString& text, bool smooth = true)
    {
        editor.setAttribute(Qt::WA_DontShowOnScreen);
        editor.resize(800, 400);
        editor.setPlainText(text);
        editor.setSmoothScrollingEnabled(smooth);
        editor.show();
        QApplication::processEvents();
    }

    QScrollBar* bar() const { return editor.verticalScrollBar(); }
    // The viewport's top at no offset (the frame width when no stylesheet
    // removes the border, as in this test).
    int naturalTop() const { return editor.viewport()->geometry().top() + editor.scrollOffsetPixels(); }
    bool viewportAtNaturalTop(int natural) const { return editor.viewport()->geometry().top() == natural; }

    void wheel(int angleY, Qt::KeyboardModifiers modifiers = Qt::NoModifier)
    {
        const QPointF pos(100, 100);
        QWheelEvent event(pos, editor.viewport()->mapToGlobal(pos), QPoint(), QPoint(0, angleY),
                          Qt::NoButton, modifiers, Qt::NoScrollPhase, false);
        QApplication::sendEvent(editor.viewport(), &event);
    }

    bool settle(int timeoutMs = 1000)
    {
        QElapsedTimer clock;
        clock.start();
        while (editor.isScrollAnimating() && clock.elapsed() < timeoutMs)
            QTest::qWait(5);
        QApplication::processEvents();
        return !editor.isScrollAnimating();
    }
};

void disabledPathIsWholeLines()
{
    Editor e(lines(400), false);
    QApplication::setWheelScrollLines(3);
    e.wheel(-120);
    CHECK(e.bar()->value() == 3);
    CHECK(!e.editor.isScrollAnimating());
    CHECK(e.editor.scrollOffsetPixels() == 0);
    e.wheel(-30);  // a touchpad delta accumulates in QScrollBar, whole lines only
    CHECK(e.editor.scrollOffsetPixels() == 0);
    // Sync reaches a disabled editor as whole lines, rounded as before.
    e.editor.setScrollPosition(10.5);
    CHECK(e.bar()->value() == qRound(10.5));
    CHECK(e.editor.scrollOffsetPixels() == 0);
    CHECK(near(e.editor.scrollPosition(), e.bar()->value()));
}

void notchAnimatesToExactTarget()
{
    Editor e(lines(400));
    QApplication::setWheelScrollLines(3);
    const int maximum = e.bar()->maximum();
    const int natural = e.naturalTop();
    int signals_ = 0;
    QObject::connect(&e.editor, &MarkdownEditor::scrollPositionChanged, [&]() { ++signals_; });

    e.wheel(-120);
    CHECK(e.editor.isScrollAnimating());
    bool sawFraction = false;
    bool monotonic = true;
    bool viewportTracksOffset = true;
    double last = 0.0;
    QElapsedTimer clock;
    clock.start();
    while (e.editor.isScrollAnimating() && clock.elapsed() < 1000) {
        QTest::qWait(4);
        const double position = e.editor.scrollPosition();
        monotonic = monotonic && position >= last - 1e-9;
        last = position;
        sawFraction = sawFraction || e.editor.scrollOffsetPixels() > 0;
        viewportTracksOffset = viewportTracksOffset
            && e.editor.viewport()->geometry().top() == natural - e.editor.scrollOffsetPixels();
        CHECK(e.bar()->maximum() == maximum);  // range never flickers with the offset
    }
    CHECK(!e.editor.isScrollAnimating());
    CHECK(clock.elapsed() < 400);
    CHECK(sawFraction);
    CHECK(monotonic);
    CHECK(viewportTracksOffset);
    CHECK(near(e.editor.scrollPosition(), 3.0));
    CHECK(e.bar()->value() == 3);
    CHECK(e.editor.scrollOffsetPixels() == 0);
    CHECK(e.viewportAtNaturalTop(natural));
    CHECK(signals_ >= 3);
    std::printf("  notch: %d position signals in one 3-line animation\n", signals_);
}

void scrollbarWheelIsSmooth()
{
    Editor e(lines(400));
    QApplication::setWheelScrollLines(3);
    QScrollBar* bar = e.bar();
    const QPointF pos(bar->width() / 2.0, bar->height() / 2.0);
    QWheelEvent event(pos, bar->mapToGlobal(pos), QPoint(), QPoint(0, -120),
                      Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false);
    QApplication::sendEvent(bar, &event);
    CHECK(e.editor.isScrollAnimating());
    CHECK(e.settle());
    CHECK(near(e.editor.scrollPosition(), 3.0));
}

void rapidNotchesAccumulate()
{
    Editor e(lines(400));
    QApplication::setWheelScrollLines(3);
    e.wheel(-120);
    e.wheel(-120);
    QTest::qWait(10);
    e.wheel(-120);
    CHECK(e.settle());
    CHECK(near(e.editor.scrollPosition(), 9.0));
    CHECK(e.editor.scrollOffsetPixels() == 0);
}

void reversalTurnsAtOnce()
{
    Editor e(lines(400));
    QApplication::setWheelScrollLines(3);
    e.editor.setScrollPosition(20);
    e.wheel(-120);
    QTest::qWait(40);
    const double atReversal = e.editor.scrollPosition();
    CHECK(atReversal > 20.0 && atReversal < 23.0);
    e.wheel(120);
    QTest::qWait(20);
    CHECK(e.editor.scrollPosition() <= atReversal + 1e-9);
    CHECK(e.settle());
    // Target is the reversal point minus one notch, not the old target minus it.
    const double expected = atReversal - 3.0;
    CHECK(std::abs(e.editor.scrollPosition() - expected) < 0.1);
}

void boundaries()
{
    Editor e(lines(400));
    QApplication::setWheelScrollLines(3);
    e.wheel(120);  // already at the top
    CHECK(!e.editor.isScrollAnimating());
    CHECK(e.bar()->value() == 0);

    for (int i = 0; i < 400; ++i)
        e.wheel(-120);
    CHECK(e.settle(3000));
    CHECK(e.bar()->value() == e.bar()->maximum());
    CHECK(e.editor.scrollOffsetPixels() == 0);
    e.wheel(-120);  // already at the bottom
    CHECK(!e.editor.isScrollAnimating());
    e.wheel(-40);
    CHECK(e.editor.scrollOffsetPixels() == 0);
    CHECK(near(e.editor.scrollPosition(), e.bar()->maximum()));

    // A touchpad stop just above the end, then the document shrinks to it.
    e.editor.setScrollPosition(e.bar()->maximum() - 0.5);
    CHECK(e.editor.scrollOffsetPixels() > 0);
    QTextCursor cursor(e.editor.document());
    cursor.movePosition(QTextCursor::End);
    cursor.movePosition(QTextCursor::Up, QTextCursor::KeepAnchor, 3);
    cursor.removeSelectedText();
    QApplication::processEvents();
    CHECK(e.editor.scrollPosition() <= e.bar()->maximum() + 1e-9);

    Editor shortDoc(lines(5));
    shortDoc.wheel(-120);
    CHECK(!shortDoc.editor.isScrollAnimating());
    CHECK(shortDoc.bar()->value() == 0);
    CHECK(shortDoc.editor.scrollOffsetPixels() == 0);
}

void foreignScrollsCancel()
{
    QApplication::setWheelScrollLines(3);
    {
        Editor e(lines(400));
        e.wheel(-120);
        QTest::qWait(30);
        e.bar()->setValue(50);  // scrollbar drag, Find, Go To ...
        CHECK(!e.editor.isScrollAnimating());
        CHECK(e.editor.scrollOffsetPixels() == 0);
        QTest::qWait(200);
        CHECK(e.bar()->value() == 50);
    }
    {
        Editor e(lines(400));
        e.editor.setScrollPosition(40);
        e.wheel(-120);
        QTest::qWait(30);
        QKeyEvent press(QEvent::KeyPress, Qt::Key_Home, Qt::ControlModifier);
        QApplication::sendEvent(&e.editor, &press);
        CHECK(!e.editor.isScrollAnimating());
        CHECK(e.bar()->value() == 0);
        CHECK(e.editor.scrollOffsetPixels() == 0);
    }
    {
        Editor e(lines(400));
        e.wheel(-120);
        QTest::qWait(30);
        e.editor.setScrollPosition(12.25);  // sync from the preview
        CHECK(!e.editor.isScrollAnimating());
        CHECK(std::abs(e.editor.scrollPosition() - 12.25) < 0.1);
        CHECK(e.editor.scrollOffsetPixels() > 0);
    }
    {
        Editor e(lines(400));
        e.wheel(-120);
        QTest::qWait(30);
        e.editor.hide();  // tab switch
        CHECK(!e.editor.isScrollAnimating());
        CHECK(e.bar()->value() == 3);
        CHECK(e.editor.scrollOffsetPixels() == 0);
    }
    {
        Editor e(lines(400));
        const int natural = e.naturalTop();
        e.editor.setScrollPosition(30.5);
        e.editor.resize(700, 380);  // viewport change
        QApplication::processEvents();
        CHECK(e.editor.scrollOffsetPixels() == 0);
        e.editor.setScrollPosition(30.5);
        e.editor.setSmoothScrollingEnabled(false);  // setting turned off
        CHECK(e.editor.scrollOffsetPixels() == 0);
        CHECK(e.viewportAtNaturalTop(natural));
    }
}

void touchpadIsImmediateAndPixelPrecise()
{
    Editor e(lines(400));
    QApplication::setWheelScrollLines(3);
    e.wheel(-30);  // a quarter notch: 0.75 lines
    CHECK(!e.editor.isScrollAnimating());
    CHECK(e.bar()->value() == 0);
    CHECK(e.editor.scrollOffsetPixels() > 0);
    CHECK(std::abs(e.editor.scrollPosition() - 0.75) < 0.1);
    e.wheel(-30);
    CHECK(std::abs(e.editor.scrollPosition() - 1.5) < 0.1);
    // A whole-notch delta inside the same gesture is not animated again.
    e.wheel(-120);
    CHECK(!e.editor.isScrollAnimating());
    CHECK(std::abs(e.editor.scrollPosition() - 4.5) < 0.1);

    // A caret placed on the partly hidden top line brings it into view.
    QTextCursor cursor(e.editor.document()->findBlockByNumber(e.bar()->value()));
    e.editor.setTextCursor(cursor);
    CHECK(e.editor.scrollOffsetPixels() == 0);
}

void noTimerOutlivesAnimation()
{
    Editor e(lines(400));
    QApplication::setWheelScrollLines(3);
    e.wheel(-120);
    CHECK(e.settle());
    QTest::qWait(300);  // let the content debounce run out
    int active = 0;
    for (QTimer* timer : e.editor.findChildren<QTimer*>())
        active += timer->isActive() ? 1 : 0;
    CHECK(active == 0);
}

// Best of several batches, so a busy machine measures the editor rather than
// its neighbours. The whole-line baseline is QPlainTextEdit's own scroll step.
double bestStepMs(MarkdownEditor& editor, double start, double increment)
{
    double best = 1e9;
    for (int batch = 0; batch < 5; ++batch) {
        QElapsedTimer clock;
        clock.start();
        const int steps = 60;
        for (int i = 1; i <= steps; ++i) {
            editor.setScrollPosition(start + (batch * steps + i) * increment);
            editor.viewport()->repaint();
        }
        best = qMin(best, double(clock.nsecsElapsed()) / 1e6 / steps);
    }
    return best;
}

void largeDocumentStepCost()
{
    Editor smooth(lines(200000));
    const double smoothMs = bestStepMs(smooth.editor, 100000.0, 0.137);
    CHECK(smooth.editor.scrollOffsetPixels() > 0);
    Editor whole(lines(200000), false);
    const double wholeMs = bestStepMs(whole.editor, 100000.0, 1.0);
    std::printf("  200k-line document, per step incl. repaint: smooth %.3f ms, whole-line %.3f ms\n",
                smoothMs, wholeMs);
    CHECK(smoothMs < 8.0);
}
} // namespace

int main(int argc, char** argv)
{
    QApplication app(argc, argv);
    disabledPathIsWholeLines();
    notchAnimatesToExactTarget();
    scrollbarWheelIsSmooth();
    rapidNotchesAccumulate();
    reversalTurnsAtOnce();
    boundaries();
    foreignScrollsCancel();
    touchpadIsImmediateAndPixelPrecise();
    noTimerOutlivesAnimation();
    largeDocumentStepCost();
    std::printf("%d checks, %d failures\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
