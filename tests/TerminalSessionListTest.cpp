// Session ordering and identity, drag reordering, and context-menu routing.

#include "TerminalController.h"
#include "TerminalSession.h"
#include "TerminalSessionList.h"

#include <QAction>
#include <QApplication>
#include <QContextMenuEvent>
#include <QDir>
#include <QMenu>
#include <QMouseEvent>
#include <QSignalSpy>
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

class Row : public QWidget {
protected:
    void mousePressEvent(QMouseEvent* event) override { event->accept(); }
};

// Ids 10, 11, 12, 13 in rows 0..3.
struct List {
    TerminalSessionList view;
    QSignalSpy moves{ &view, &TerminalSessionList::reorderRequested };

    List()
    {
        view.setGeometry(-4000, -4000, 200, 200);
        for (int i = 0; i < 4; ++i) {
            auto* item = new QListWidgetItem(&view);
            item->setData(TerminalSessionList::SessionIdRole, 10 + i);
            item->setSizeHint(QSize(0, 24));
            view.setSessionRow(item, new Row);
        }
        view.setCurrentRow(0);
        view.show();
        QApplication::processEvents();
    }

    QWidget* row(int i) { return view.itemWidget(view.item(i)); }

    // A point in row `i`, `dy` pixels from its centre.
    QPoint at(int i, int dy = 0)
    {
        return view.viewport()->mapToGlobal(view.visualItemRect(view.item(i)).center())
            + QPoint(0, dy);
    }

    void mouse(QWidget* target, QEvent::Type type, const QPoint& global,
               Qt::MouseButton button = Qt::LeftButton)
    {
        const Qt::MouseButtons held = type == QEvent::MouseButtonRelease ? Qt::NoButton : button;
        QMouseEvent event(type, target->mapFromGlobal(global), global,
                          type == QEvent::MouseMove ? Qt::NoButton : button, held, Qt::NoModifier);
        QApplication::sendEvent(target, &event);
    }

    void drag(int from, const QPoint& to)
    {
        QWidget* source = row(from);
        mouse(source, QEvent::MouseButtonPress, at(from));
        mouse(source, QEvent::MouseMove, to);
        mouse(source, QEvent::MouseButtonRelease, to);
    }

    bool lineVisible()
    {
        return view.findChild<QWidget*>(QStringLiteral("terminalSessionDropLine"))->isVisible();
    }
};

void testDrag()
{
    {
        List list;
        list.drag(0, list.at(2, 6)); // below the middle of row 2
        CHECK(list.moves.count() == 1);
        CHECK(list.moves.at(0).at(0).toInt() == 10);
        CHECK(list.moves.at(0).at(1).toInt() == 2);
        CHECK(!list.view.isDragging());
        CHECK(!list.lineVisible());
        CHECK(list.view.currentRow() == 0);
    }
    {
        List list;
        list.drag(3, list.at(0, -6));
        CHECK(list.moves.count() == 1);
        CHECK(list.moves.at(0).at(0).toInt() == 13);
        CHECK(list.moves.at(0).at(1).toInt() == 0);
    }
    {
        List list; // onto its own two gaps
        list.drag(1, list.at(1, 8));
        list.drag(1, list.at(0, 6));
        CHECK(list.moves.count() == 0);
    }
    {
        List list; // released outside the list
        list.drag(0, list.at(2) - QPoint(500, 0));
        CHECK(list.moves.count() == 0);
    }
    {
        List list; // a press that barely moves is a click
        list.drag(0, list.at(0, 2));
        CHECK(list.moves.count() == 0);
    }
    {
        List list; // dragging never drags the selection along; Esc cancels
        QWidget* source = list.row(1);
        list.mouse(source, QEvent::MouseButtonPress, list.at(1));
        list.mouse(source, QEvent::MouseMove, list.at(3));
        CHECK(list.view.isDragging());
        CHECK(list.lineVisible());
        CHECK(list.view.currentRow() == 0);
        QTest::keyClick(&list.view, Qt::Key_Escape);
        CHECK(!list.view.isDragging());
        list.mouse(source, QEvent::MouseButtonRelease, list.at(3));
        CHECK(list.moves.count() == 0);
    }
    {
        List list; // a rebuild mid-drag abandons it
        QWidget* source = list.row(1);
        list.mouse(source, QEvent::MouseButtonPress, list.at(1));
        list.mouse(source, QEvent::MouseMove, list.at(3));
        list.view.cancelDrag();
        list.mouse(source, QEvent::MouseButtonRelease, list.at(3));
        CHECK(list.moves.count() == 0);
    }
    {
        List list; // keyboard navigation
        QTest::keyClick(&list.view, Qt::Key_Down);
        CHECK(list.view.currentRow() == 1);
    }
}

void testContextRequest()
{
    List list;
    QSignalSpy requests(&list.view, &TerminalSessionList::sessionMenuRequested);
    list.mouse(list.row(2), QEvent::MouseButtonPress, list.at(2), Qt::RightButton);
    QContextMenuEvent event(QContextMenuEvent::Mouse, list.row(2)->mapFromGlobal(list.at(2)),
                            list.at(2));
    QApplication::sendEvent(list.row(2), &event);
    CHECK(requests.count() == 1);
    CHECK(requests.count() == 1 && requests.at(0).at(0).toInt() == 12);
    CHECK(list.view.currentRow() == 0);

    QContextMenuEvent keyboard(QContextMenuEvent::Keyboard, QPoint(), QPoint());
    QApplication::sendEvent(&list.view, &keyboard);
    CHECK(requests.count() == 2 && requests.at(1).at(0).toInt() == 10);
}

void testMenuRouting()
{
    QStringList calls;
    const auto record = [&calls](const char* name) {
        return [&calls, name](int id) {
            calls.append(QStringLiteral("%1:%2").arg(QLatin1String(name)).arg(id));
        };
    };
    const TerminalSessionMenu::Actions actions{
        record("copy"), record("paste"), record("selectAll"),
        record("clear"), record("rename"), record("close"),
    };
    QMenu menu;
    TerminalSessionMenu::populate(menu, 7, actions, QKeySequence(Qt::Key_F2), QIcon());
    QStringList titles;
    for (QAction* action : menu.actions()) {
        titles.append(action->isSeparator() ? QStringLiteral("-") : action->text());
        if (!action->isSeparator())
            action->trigger();
    }
    CHECK(titles == QStringList({ QStringLiteral("Copy"), QStringLiteral("Paste"),
                                  QStringLiteral("Select All"), QStringLiteral("-"),
                                  QStringLiteral("Clear"), QStringLiteral("-"),
                                  QStringLiteral("Rename Terminal"), QStringLiteral("-"),
                                  QStringLiteral("Close Terminal") }));
    CHECK(calls == QStringList({ QStringLiteral("copy:7"), QStringLiteral("paste:7"),
                                 QStringLiteral("selectAll:7"), QStringLiteral("clear:7"),
                                 QStringLiteral("rename:7"), QStringLiteral("close:7") }));
}

// Real shells: reordering must leave each session object and process alone.
void testSessionOrder()
{
    TerminalController controller;
    const TerminalProfile cmd =
        TerminalProfiles::findById(controller.profiles(), QStringLiteral("cmd"));
    CHECK(cmd.isValid());
    QList<TerminalSession*> created;
    for (int i = 0; i < 3; ++i) {
        created.append(controller.createSession(cmd, QDir::tempPath(), 80, 24));
        CHECK(created.last() != nullptr);
        if (!created.last())
            return;
    }
    controller.renameSession(created[0]->id(), QStringLiteral("first"));
    controller.setActiveSession(created[1]->id());

    QSignalSpy changed(&controller, &TerminalController::sessionsChanged);
    QSignalSpy activated(&controller, &TerminalController::activeSessionChanged);
    controller.moveSession(created[0]->id(), 2);
    CHECK(controller.sessions()
          == QList<TerminalSession*>({ created[1], created[2], created[0] }));
    CHECK(controller.activeSession() == created[1]);
    CHECK(created[0]->title() == QStringLiteral("first"));
    for (TerminalSession* session : std::as_const(created))
        CHECK(session->isRunning());
    CHECK(changed.count() == 1);
    CHECK(activated.count() == 0);

    controller.moveSession(created[0]->id(), 99); // already last
    controller.moveSession(12345, 0);
    CHECK(changed.count() == 1);
    controller.moveSession(created[0]->id(), -5);
    CHECK(controller.sessions().first() == created[0]);

    // Closing picks the neighbour in the new order.
    controller.setActiveSession(created[0]->id());
    controller.closeSession(created[0]->id());
    CHECK(controller.activeSession() == created[1]);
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
    app.setOrganizationName(QStringLiteral("FastMDTests"));
    app.setApplicationName(QStringLiteral("TerminalSessionListTest"));

    testDrag();
    testContextRequest();
    testMenuRouting();
    testSessionOrder();

    std::printf("%d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
