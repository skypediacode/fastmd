#include "ToolbarHoverAnimation.h"
#include "Motion.h"

#include <QApplication>
#include <QDir>
#include <QEnterEvent>
#include <QHBoxLayout>
#include <QImage>
#include <QTest>
#include <QToolButton>
#include <QWidget>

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

struct Strip {
    QWidget container;
    QToolButton* first = nullptr;
    QToolButton* second = nullptr;

    Strip()
    {
        container.setGeometry(-4000, -4000, 120, 40);
        auto* layout = new QHBoxLayout(&container);
        first = new QToolButton(&container);
        second = new QToolButton(&container);
        layout->addWidget(first);
        layout->addWidget(second);
        container.show();
        ToolbarHoverAnimation::install(&container);
    }

    QWidget* overlayFor(QToolButton* button) const
    {
        for (QWidget* child : container.findChildren<QWidget*>(Qt::FindDirectChildrenOnly)) {
            if (child != first && child != second
                && child->testAttribute(Qt::WA_TransparentForMouseEvents)
                && child->geometry() == button->geometry())
                return child;
        }
        return nullptr;
    }

    // Alpha the overlay paints at its centre: its own paint only, no background.
    int highlightAlpha(QToolButton* button) const
    {
        QWidget* overlay = overlayFor(button);
        if (!overlay)
            return -1;
        QImage image(overlay->size(), QImage::Format_ARGB32_Premultiplied);
        image.fill(Qt::transparent);
        overlay->render(&image, QPoint(), QRegion(), QWidget::RenderFlags());
        return qAlpha(image.pixel(image.width() / 2, image.height() / 2));
    }
};

void enter(QToolButton* button)
{
    const QPointF local(button->width() / 2.0, button->height() / 2.0);
    QEnterEvent event(local, local, button->mapToGlobal(local));
    QApplication::sendEvent(button, &event);
}

void leave(QToolButton* button)
{
    QEvent event(QEvent::Leave);
    QApplication::sendEvent(button, &event);
}

void testHoverFadesInAndOut()
{
    Strip strip;
    CHECK(strip.overlayFor(strip.first) != nullptr);
    CHECK(strip.highlightAlpha(strip.first) == 0);

    enter(strip.first);
    QTest::qWait(kSettleMs);
    CHECK(strip.highlightAlpha(strip.first) > 0);

    leave(strip.first);
    QTest::qWait(kSettleMs);
    CHECK(strip.highlightAlpha(strip.first) == 0);
}

// The reported bug: a fast pass delivers Leave before the fade-in has produced
// a frame. The value then still equals the hover-out target, and the fade-in
// must not be left running to full opacity.
void testLeaveBeforeFirstFrameClears()
{
    Strip strip;
    enter(strip.first);
    QTest::qWait(kSettleMs);
    leave(strip.first);
    QTest::qWait(kSettleMs);

    for (int pass = 0; pass < 3; ++pass) {
        enter(strip.first);
        leave(strip.first);
        QTest::qWait(kSettleMs);
        CHECK(strip.highlightAlpha(strip.first) == 0);
    }
}

// The mirror case: re-entering before the fade-out's first frame must keep the
// highlight on a button that is still hovered.
void testReenterBeforeFirstFrameKeepsHighlight()
{
    Strip strip;
    enter(strip.first);
    QTest::qWait(kSettleMs);
    const int hovered = strip.highlightAlpha(strip.first);
    CHECK(hovered > 0);

    leave(strip.first);
    enter(strip.first);
    QTest::qWait(kSettleMs);
    CHECK(strip.highlightAlpha(strip.first) == hovered);
}

void testFastSweepLeavesNoHighlight()
{
    Strip strip;
    for (QToolButton* button : { strip.first, strip.second }) {
        enter(button);
        QTest::qWait(kSettleMs);
        leave(button);
        QTest::qWait(kSettleMs);
    }

    for (int pass = 0; pass < 3; ++pass) {
        enter(strip.first);
        leave(strip.first);
        enter(strip.second);
        leave(strip.second);
    }
    QTest::qWait(kSettleMs);
    CHECK(strip.highlightAlpha(strip.first) == 0);
    CHECK(strip.highlightAlpha(strip.second) == 0);
}

void testSingleHoverOwner()
{
    Strip strip;
    enter(strip.first);
    QTest::qWait(kSettleMs);
    enter(strip.second);
    QTest::qWait(kSettleMs);
    CHECK(strip.highlightAlpha(strip.first) == 0);
    CHECK(strip.highlightAlpha(strip.second) > 0);
}

void testReducedMotionIsInstant()
{
    Motion::setEnabledForTesting(false);
    Strip strip;
    enter(strip.first);
    CHECK(strip.highlightAlpha(strip.first) > 0);
    leave(strip.first);
    CHECK(strip.highlightAlpha(strip.first) == 0);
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
    testHoverFadesInAndOut();
    testLeaveBeforeFirstFrameClears();
    testReenterBeforeFirstFrameKeepsHighlight();
    testFastSweepLeavesNoHighlight();
    testSingleHoverOwner();
    testReducedMotionIsInstant();
    std::printf("%d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
