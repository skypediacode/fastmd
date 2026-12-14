#include "Motion.h"
#include "RowHoverFade.h"

#include <QApplication>
#include <QCursor>
#include <QDir>
#include <QListWidget>
#include <QMouseEvent>
#include <QScrollBar>
#include <QTest>

#include <cstdio>

namespace {

int g_failures = 0;
int g_checks = 0;

void check(bool condition, const char* what, int line)
{
    ++g_checks;
    if (!condition) {
        ++g_failures;
        std::printf("FAIL (line %d): %s\n", line, what);
    }
}

#define CHECK(condition) check((condition), #condition, __LINE__)

// Longer than both fade durations, so every transition has settled.
constexpr int kSettleMs = 400;

struct List {
    QListWidget view;
    RowHoverFade* fade = nullptr;

    List()
    {
        for (int i = 0; i < 40; ++i)
            view.addItem(QStringLiteral("row %1").arg(i));
        view.setGeometry(-4000, -4000, 200, 200);
        fade = new RowHoverFade(&view);
        view.show();
        QApplication::processEvents();
        view.viewport()->setAttribute(Qt::WA_UnderMouse, true);
    }

    qreal level(int row) const { return fade->level(view.model()->index(row, 0)); }

    void hover(int row)
    {
        const QPointF pos = view.visualItemRect(view.item(row)).center();
        view.viewport()->setAttribute(Qt::WA_UnderMouse, true);
        QMouseEvent event(QEvent::MouseMove, pos, view.viewport()->mapToGlobal(pos),
                          Qt::NoButton, Qt::NoButton, Qt::NoModifier);
        QApplication::sendEvent(view.viewport(), &event);
    }

    void leave()
    {
        view.viewport()->setAttribute(Qt::WA_UnderMouse, false);
        QEvent event(QEvent::Leave);
        QApplication::sendEvent(view.viewport(), &event);
    }
};

void testFadesInAndOut()
{
    List list;
    list.hover(1);
    CHECK(list.level(1) == 0.0);
    QTest::qWait(kSettleMs);
    CHECK(list.level(1) == 1.0);
    list.leave();
    CHECK(list.level(1) == 1.0);
    QTest::qWait(kSettleMs);
    CHECK(list.level(1) == 0.0);
}

void testSweepLeavesOneRow()
{
    List list;
    for (int row = 0; row < 5; ++row)
        list.hover(row);
    QTest::qWait(kSettleMs);
    for (int row = 0; row < 4; ++row)
        CHECK(list.level(row) == 0.0);
    CHECK(list.level(4) == 1.0);
}

// Reversal before the first frame, in both directions.
void testImmediateReversal()
{
    List list;
    list.hover(1);
    list.leave();
    QTest::qWait(kSettleMs);
    CHECK(list.level(1) == 0.0);

    list.hover(1);
    QTest::qWait(kSettleMs);
    list.leave();
    list.hover(1);
    QTest::qWait(kSettleMs);
    CHECK(list.level(1) == 1.0);
}

void testRebuiltRowsSnap()
{
    List list;
    list.hover(1);
    QTest::qWait(kSettleMs);
    list.view.clear();
    for (int i = 0; i < 40; ++i)
        list.view.addItem(QStringLiteral("new %1").arg(i));
    QTest::qWait(kSettleMs);
    CHECK(list.level(1) == 1.0);
}

void testScrollingSnaps()
{
    List list;
    list.hover(1);
    QTest::qWait(kSettleMs);
    list.view.setVerticalScrollMode(QAbstractItemView::ScrollPerItem);
    list.view.verticalScrollBar()->setValue(3);
    list.view.viewport()->repaint();
    CHECK(list.level(1) == 0.0);
    CHECK(list.level(4) == 1.0);
}

// A scrolling page moves the view under a resting cursor, which sends the view
// no event: resync() must follow the cursor at once.
void testResyncFollowsCursor()
{
    List list;
    list.hover(1);
    QTest::qWait(kSettleMs);
    const QPoint third = list.view.visualItemRect(list.view.item(3)).center();
    QCursor::setPos(list.view.viewport()->mapToGlobal(third));
    list.view.viewport()->setAttribute(Qt::WA_UnderMouse, true);
    list.fade->resync();
    CHECK(list.level(1) == 0.0);
    CHECK(list.level(3) == 1.0);
    QCursor::setPos(list.view.viewport()->mapToGlobal(QPoint(-50, -50)));
    list.fade->resync();
    CHECK(list.level(3) == 0.0);
}

void testHideClears()
{
    List list;
    list.hover(1);
    QTest::qWait(kSettleMs);
    list.view.hide();
    CHECK(list.level(1) == 0.0);
}

void testReducedMotionIsInstant()
{
    Motion::setEnabledForTesting(false);
    List list;
    list.hover(1);
    CHECK(list.level(1) == 1.0);
    list.leave();
    CHECK(list.level(1) == 0.0);
    Motion::setEnabledForTesting(true);
}

} // namespace

int main(int argc, char** argv)
{
    // The offscreen platform is not deployed beside the test executables.
    if (QDir(QStringLiteral(FASTMD_QT_PLATFORMS_DIR)).exists(QStringLiteral("qoffscreen.dll"))) {
        qputenv("QT_QPA_PLATFORM_PLUGIN_PATH", QStringLiteral(FASTMD_QT_PLATFORMS_DIR).toLocal8Bit());
        qputenv("QT_QPA_PLATFORM", "offscreen");
    }
    QApplication app(argc, argv);
    // Independent of this machine's Animation effects setting.
    Motion::setEnabledForTesting(true);
    testFadesInAndOut();
    testSweepLeavesOneRow();
    testImmediateReversal();
    testRebuiltRowsSnap();
    testScrollingSnaps();
    testResyncFollowsCursor();
    testHideClears();
    testReducedMotionIsInstant();
    std::printf("%d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
