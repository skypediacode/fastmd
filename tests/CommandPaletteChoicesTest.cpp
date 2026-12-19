// Regression coverage for CommandPalettePopup::showChoices(): the palette's own
// search row and list present a transient set of choices (the Terminal's shell
// profiles), a picked choice runs after the popup hides, and the next ordinary
// open shows the commands again.

#include "CommandHistory.h"
#include "CommandPalettePopup.h"
#include "CommandRegistry.h"

#include <QApplication>
#include <QImage>
#include <QInputMethodEvent>
#include <QLineEdit>
#include <QListWidget>
#include <QPointer>
#include <QScrollBar>
#include <QSet>
#include <QSettings>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>
#include <QTransform>

namespace {

Command makeCommand(const QString& id, const QString& title, std::function<void()> run,
                    const QStringList& keywords = {})
{
    Command command;
    command.id = id;
    command.title = title;
    command.keywords = keywords;
    command.run = std::move(run);
    return command;
}

QStringList rowTitles(QListWidget* list)
{
    QStringList titles;
    for (int i = 0; i < list->count(); ++i)
        titles.append(list->item(i)->text());
    return titles;
}

} // namespace

class CommandPaletteChoicesTest : public QObject {
    Q_OBJECT

private slots:
    void initTestCase();
    void choicesReplaceCommandsUntilHidden();
    void emptyChoicesShowEmptyText();
    void placeholderHiddenWhileComposing();
    void historyOrderLimitAndDuplicates();
    void historyPersistsAndClears();
    void suggestedShownInOrder();
    void recentReplacesSuggested();
    void searchHidesSections();
    void keyboardAndMouseSkipHeaders();
    void onlyPaletteRunsReported();

private:
    QTemporaryDir m_settingsDir;
};

namespace {

// Ten commands "c0".."c9" titled "Command 0".."Command 9"; `disabled` ids are
// registered as disabled. `runs` collects the ids that actually ran.
void fillRegistry(CommandRegistry& registry, QStringList* runs,
                  const QSet<QString>& disabled = {})
{
    for (int i = 0; i < 10; ++i) {
        const QString id = QStringLiteral("c%1").arg(i);
        Command command = makeCommand(id, QStringLiteral("Command %1").arg(i),
                                      [runs, id] { if (runs) runs->append(id); });
        if (disabled.contains(id))
            command.enabled = [] { return false; };
        registry.registerCommand(std::move(command));
    }
}

bool isHeader(QListWidget* list, int row)
{
    QListWidgetItem* item = list->item(row);
    return item && item->flags() == Qt::NoItemFlags
        && item->data(Qt::UserRole + 1).toString().isEmpty();
}

QStringList allTitles(int except = -1, const QSet<int>& skip = {})
{
    QStringList titles;
    for (int i = 0; i < 10; ++i) {
        if (i != except && !skip.contains(i))
            titles.append(QStringLiteral("Command %1").arg(i));
    }
    return titles;
}

} // namespace

void CommandPaletteChoicesTest::initTestCase()
{
    QVERIFY(m_settingsDir.isValid());
    QCoreApplication::setOrganizationName(QStringLiteral("FastMDTests"));
    QCoreApplication::setApplicationName(QStringLiteral("CommandPaletteChoicesTest"));
    QSettings::setDefaultFormat(QSettings::IniFormat);
    QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, m_settingsDir.path());
    QSettings().clear();
}

void CommandPaletteChoicesTest::choicesReplaceCommandsUntilHidden()
{
    CommandRegistry commands;
    int commandRuns = 0;
    commands.registerCommand(makeCommand(QStringLiteral("terminal.new-terminal"),
                                         QStringLiteral("New Terminal"),
                                         [&commandRuns] { ++commandRuns; }));

    CommandPalettePopup popup(&commands);
    auto* search = popup.findChild<QLineEdit*>(QStringLiteral("commandPaletteSearchEdit"));
    auto* list = popup.findChild<QListWidget*>(QStringLiteral("commandPaletteList"));
    QVERIFY(search && list);

    QString picked;
    auto* choices = new CommandRegistry;
    choices->registerCommand(makeCommand(QStringLiteral("pwsh"), QStringLiteral("PowerShell (Default)"),
                                         [&picked] { picked = QStringLiteral("pwsh"); },
                                         { QStringLiteral("pwsh") }));
    choices->registerCommand(makeCommand(QStringLiteral("cmd"), QStringLiteral("Command Prompt"),
                                         [&picked] { picked = QStringLiteral("cmd"); },
                                         { QStringLiteral("cmd") }));
    QPointer<CommandRegistry> choicesGuard(choices);

    popup.showChoices(nullptr, choices, QStringLiteral("Select a profile"),
                      QStringLiteral("No shells"));
    QVERIFY(popup.isVisible());
    QCOMPARE(choices->parent(), &popup);
    QCOMPARE(rowTitles(list), QStringList({ QStringLiteral("PowerShell (Default)"),
                                            QStringLiteral("Command Prompt") }));

    search->setText(QStringLiteral("command"));
    QCOMPARE(rowTitles(list), QStringList({ QStringLiteral("Command Prompt") }));

    QTest::keyClick(search, Qt::Key_Return);
    QVERIFY(!popup.isVisible());
    QTRY_COMPARE(picked, QStringLiteral("cmd"));
    QCOMPARE(commandRuns, 0);
    // Retained after hiding, so a pick can still run from it.
    QVERIFY(choicesGuard);

    popup.showForAnchor(nullptr);
    QCOMPARE(rowTitles(list), QStringList({ QStringLiteral("New Terminal") }));
    QTest::keyClick(search, Qt::Key_Return);
    QTRY_COMPARE(commandRuns, 1);

    // A later choice list retires the previous one.
    popup.showChoices(nullptr, new CommandRegistry, QStringLiteral("Select a profile"),
                      QStringLiteral("No shells"));
    QTRY_VERIFY(!choicesGuard);
    popup.hide();
}

void CommandPaletteChoicesTest::emptyChoicesShowEmptyText()
{
    CommandRegistry commands;
    CommandPalettePopup popup(&commands);
    auto* search = popup.findChild<QLineEdit*>(QStringLiteral("commandPaletteSearchEdit"));
    auto* list = popup.findChild<QListWidget*>(QStringLiteral("commandPaletteList"));
    QVERIFY(search && list);

    popup.showChoices(nullptr, new CommandRegistry, QStringLiteral("Select a profile"),
                      QStringLiteral("No supported shell was found on this system."));
    QCOMPARE(list->count(), 1);
    QCOMPARE(list->item(0)->text(),
             QStringLiteral("No supported shell was found on this system."));
    QVERIFY(!(list->item(0)->flags() & Qt::ItemIsSelectable));
    // Nothing to run: Return leaves the popup open rather than acting.
    QTest::keyClick(search, Qt::Key_Return);
    QVERIFY(popup.isVisible());
    popup.hide();

    popup.showForAnchor(nullptr);
    QCOMPARE(list->item(0)->text(), QStringLiteral("No matching commands"));
    popup.hide();
}

// An IME composition (e.g. Vietnamese Telex) shows preedit text while text()
// is still empty; the painted placeholder must not stay underneath it.
void CommandPaletteChoicesTest::placeholderHiddenWhileComposing()
{
    // The app stylesheet makes the edit transparent over the painted row
    // (AppStyle, QLineEdit#commandPaletteSearchEdit); a native panel would
    // cover the placeholder.
    qApp->setStyleSheet(QStringLiteral(
        "QLineEdit#commandPaletteSearchEdit { background: transparent; border: none;"
        " padding: 0px; font-family: \"Segoe UI\"; }"));
    CommandRegistry commands;
    CommandPalettePopup popup(&commands);
    auto* search = popup.findChild<QLineEdit*>(QStringLiteral("commandPaletteSearchEdit"));
    auto* row = popup.findChild<QWidget*>(QStringLiteral("commandPaletteSearchRow"));
    QVERIFY(search && row);
    popup.showForAnchor(nullptr);

    // The edit's area past the first typed glyph: only the placeholder's
    // tail can be drawn there (the caret and the clear button lie outside).
    const QRect edit = search->geometry().intersected(row->rect());
    const QRect probe = edit.adjusted(40, 0, 0, 0);
    QVERIFY(probe.width() > 40);
    const auto tail = [&] {
        const qreal dpr = row->devicePixelRatioF();
        return row->grab().toImage().copy(QTransform::fromScale(dpr, dpr).mapRect(probe));
    };

    search->setText(QStringLiteral("x"));
    const QImage committed = tail();
    search->clear();
    const QImage empty = tail();
    QVERIFY(empty != committed);

    QInputMethodEvent compose(QStringLiteral("x"), {});
    QApplication::sendEvent(search, &compose);
    QVERIFY(search->text().isEmpty());
    QCOMPARE(tail(), committed);

    QInputMethodEvent cancel(QString(), {});
    QApplication::sendEvent(search, &cancel);
    QCOMPARE(tail(), empty);
    popup.hide();
    qApp->setStyleSheet(QString());
}

void CommandPaletteChoicesTest::historyOrderLimitAndDuplicates()
{
    using CommandHistory::pushed;
    QStringList ids;
    for (const char* id : { "a", "b", "c", "d", "e" })
        ids = pushed(ids, QString::fromLatin1(id));
    QCOMPARE(ids, QStringList({ "e", "d", "c", "b", "a" }));

    // Re-running moves to the front without duplicating.
    ids = pushed(ids, QStringLiteral("c"));
    QCOMPARE(ids, QStringList({ "c", "e", "d", "b", "a" }));

    // A sixth distinct id drops the oldest.
    ids = pushed(ids, QStringLiteral("f"));
    QCOMPARE(ids.size(), CommandHistory::MaxEntries);
    QCOMPARE(ids, QStringList({ "f", "c", "e", "d", "b" }));

    QCOMPARE(pushed(ids, QString()), ids);
    QCOMPARE(pushed({ "x", "x", "y" }, QStringLiteral("y")), QStringList({ "y", "x" }));
}

void CommandPaletteChoicesTest::historyPersistsAndClears()
{
    QSettings().clear();
    QVERIFY(CommandHistory::load().isEmpty());

    CommandHistory::record(QStringLiteral("file.print"));
    CommandHistory::record(QStringLiteral("edit.find"));
    QCOMPARE(CommandHistory::record(QStringLiteral("file.print")),
             QStringList({ "file.print", "edit.find" }));

    // Stored by id under one key, read back by a fresh QSettings.
    QSettings().sync();
    QCOMPARE(QSettings().value(CommandHistory::settingsKey()).toStringList(),
             QStringList({ "file.print", "edit.find" }));
    QCOMPARE(CommandHistory::load(), QStringList({ "file.print", "edit.find" }));

    // A hand-edited or older list is cleaned on load.
    QSettings().setValue(CommandHistory::settingsKey(),
                         QStringList({ "a", "a", "", "b", "c", "d", "e", "f", "g" }));
    QCOMPARE(CommandHistory::load(), QStringList({ "a", "b", "c", "d", "e" }));

    // Restore Defaults clears every QSettings key.
    QSettings().clear();
    QVERIFY(CommandHistory::load().isEmpty());
}

void CommandPaletteChoicesTest::suggestedShownInOrder()
{
    CommandRegistry commands;
    fillRegistry(commands, nullptr, { QStringLiteral("c5") });
    CommandPalettePopup popup(&commands);
    auto* list = popup.findChild<QListWidget*>(QStringLiteral("commandPaletteList"));
    QVERIFY(list);

    // Missing ids are skipped; the given order wins over registration order.
    popup.setSuggestedCommandIds({ QStringLiteral("c7"), QStringLiteral("missing"),
                                   QStringLiteral("c2"), QStringLiteral("c5") });
    popup.showForAnchor(nullptr);

    QStringList expected = { QStringLiteral("Suggested"), QStringLiteral("Command 7"),
                             QStringLiteral("Command 2"), QStringLiteral("Command 5"),
                             QStringLiteral("All Commands") };
    expected += allTitles(-1, { 2, 5, 7 });
    QCOMPARE(rowTitles(list), expected);
    QVERIFY(isHeader(list, 0));
    QVERIFY(isHeader(list, 4));
    // The disabled suggestion stays visible but cannot be selected.
    QVERIFY(!(list->item(3)->flags() & Qt::ItemIsSelectable));
    QCOMPARE(list->currentRow(), 1);
    popup.hide();

    // No suggestions and no history: the plain list, no headers.
    popup.setSuggestedCommandIds({});
    popup.showForAnchor(nullptr);
    QCOMPARE(rowTitles(list), allTitles());
    popup.hide();
}

void CommandPaletteChoicesTest::recentReplacesSuggested()
{
    CommandRegistry commands;
    fillRegistry(commands, nullptr);
    CommandPalettePopup popup(&commands);
    auto* list = popup.findChild<QListWidget*>(QStringLiteral("commandPaletteList"));
    QVERIFY(list);
    popup.setSuggestedCommandIds({ QStringLiteral("c0"), QStringLiteral("c1") });

    // Removed commands drop out; the rest keep their MRU order.
    popup.setRecentCommandIds({ QStringLiteral("c9"), QStringLiteral("gone"),
                                QStringLiteral("c3") });
    popup.showForAnchor(nullptr);
    QStringList expected = { QStringLiteral("Recently Used"), QStringLiteral("Command 9"),
                             QStringLiteral("Command 3"), QStringLiteral("All Commands") };
    expected += allTitles(-1, { 3, 9 });
    QCOMPARE(rowTitles(list), expected);
    QVERIFY(!rowTitles(list).contains(QStringLiteral("Suggested")));

    // Updating while open (a command just ran in another window) refreshes.
    popup.setRecentCommandIds({ QStringLiteral("c4") });
    QCOMPARE(list->item(1)->text(), QStringLiteral("Command 4"));
    popup.hide();

    // History made only of removed commands falls back to Suggested.
    popup.setRecentCommandIds({ QStringLiteral("gone") });
    popup.showForAnchor(nullptr);
    QCOMPARE(list->item(0)->text(), QStringLiteral("Suggested"));
    QCOMPARE(list->item(1)->text(), QStringLiteral("Command 0"));
    popup.hide();
}

void CommandPaletteChoicesTest::searchHidesSections()
{
    CommandRegistry commands;
    fillRegistry(commands, nullptr);
    CommandPalettePopup popup(&commands);
    auto* search = popup.findChild<QLineEdit*>(QStringLiteral("commandPaletteSearchEdit"));
    auto* list = popup.findChild<QListWidget*>(QStringLiteral("commandPaletteList"));
    QVERIFY(search && list);
    popup.setRecentCommandIds({ QStringLiteral("c3"), QStringLiteral("c1") });
    popup.showForAnchor(nullptr);
    const QStringList sectioned = rowTitles(list);

    // Search covers recent commands too, once each, with no headers.
    search->setText(QStringLiteral("command 3"));
    QCOMPARE(rowTitles(list), QStringList({ QStringLiteral("Command 3") }));
    search->setText(QStringLiteral("command"));
    QCOMPARE(list->count(), 10);
    const QStringList found = rowTitles(list);
    QCOMPARE(QSet<QString>(found.cbegin(), found.cend()).size(), 10);
    for (int row = 0; row < list->count(); ++row)
        QVERIFY(list->item(row)->flags() & Qt::ItemIsSelectable);

    search->clear();
    QCOMPARE(rowTitles(list), sectioned);
    QCOMPARE(list->currentRow(), 1);

    // Whitespace alone is still an empty query.
    search->setText(QStringLiteral("   "));
    QCOMPARE(rowTitles(list), sectioned);
    popup.hide();
}

void CommandPaletteChoicesTest::keyboardAndMouseSkipHeaders()
{
    CommandRegistry commands;
    QStringList runs;
    fillRegistry(commands, &runs);
    CommandPalettePopup popup(&commands);
    auto* search = popup.findChild<QLineEdit*>(QStringLiteral("commandPaletteSearchEdit"));
    auto* list = popup.findChild<QListWidget*>(QStringLiteral("commandPaletteList"));
    QVERIFY(search && list);
    popup.setRecentCommandIds({ QStringLiteral("c3"), QStringLiteral("c1") });
    popup.showForAnchor(nullptr);
    // 0 header, 1 Command 3, 2 Command 1, 3 header, 4.. the other eight.
    QCOMPARE(list->count(), 12);
    QCOMPARE(list->currentRow(), 1);

    QTest::keyClick(search, Qt::Key_Down);
    QCOMPARE(list->currentRow(), 2);
    QTest::keyClick(search, Qt::Key_Down);
    QCOMPARE(list->currentRow(), 4);
    QTest::keyClick(search, Qt::Key_Up);
    QCOMPARE(list->currentRow(), 2);
    QTest::keyClick(search, Qt::Key_Up);
    QCOMPARE(list->currentRow(), 1);
    // Wraps past the leading header in both directions.
    QTest::keyClick(search, Qt::Key_Up);
    QCOMPARE(list->currentRow(), 11);
    QTest::keyClick(search, Qt::Key_Down);
    QCOMPARE(list->currentRow(), 1);
    QCOMPARE(list->verticalScrollBar()->value(), 0);
    QTest::keyClick(search, Qt::Key_PageUp);
    QVERIFY(!isHeader(list, list->currentRow()));
    QTest::keyClick(search, Qt::Key_PageDown);
    QVERIFY(!isHeader(list, list->currentRow()));

    // Clicking a header neither runs the selected command nor closes.
    QTest::keyClick(search, Qt::Key_Down);
    const int selected = list->currentRow();
    emit list->itemClicked(list->item(3));
    QVERIFY(popup.isVisible());
    QCOMPARE(list->currentRow(), selected);
    QTest::qWait(20);
    QVERIFY(runs.isEmpty());

    // Clicking a command runs that command, not the selected one.
    emit list->itemClicked(list->item(2));
    QVERIFY(!popup.isVisible());
    QTRY_COMPARE(runs, QStringList({ QStringLiteral("c1") }));

    // Enter on a sectioned list runs the selected recent command.
    popup.showForAnchor(nullptr);
    QTest::keyClick(search, Qt::Key_Return);
    QTRY_COMPARE(runs, QStringList({ QStringLiteral("c1"), QStringLiteral("c3") }));
}

void CommandPaletteChoicesTest::onlyPaletteRunsReported()
{
    CommandRegistry commands;
    QStringList runs;
    bool c2Enabled = true;
    fillRegistry(commands, &runs);
    Command toggled = makeCommand(QStringLiteral("c2"), QStringLiteral("Command 2"),
                                  [&runs] { runs.append(QStringLiteral("c2")); });
    toggled.enabled = [&c2Enabled] { return c2Enabled; };
    commands.registerCommand(std::move(toggled));

    CommandPalettePopup popup(&commands);
    auto* search = popup.findChild<QLineEdit*>(QStringLiteral("commandPaletteSearchEdit"));
    QVERIFY(search);
    QSignalSpy spy(&popup, &CommandPalettePopup::commandRun);

    // Escape and click-outside-style hides report nothing.
    popup.showForAnchor(nullptr);
    QTest::keyClick(search, Qt::Key_Escape);
    QVERIFY(!popup.isVisible());
    popup.showForAnchor(nullptr);
    popup.hide();
    QTest::qWait(20);
    QCOMPARE(spy.count(), 0);

    // A palette run reports its id.
    popup.showForAnchor(nullptr);
    search->setText(QStringLiteral("command 4"));
    QTest::keyClick(search, Qt::Key_Return);
    QTRY_COMPARE(spy.count(), 1);
    QCOMPARE(spy.at(0).at(0).toString(), QStringLiteral("c4"));

    // A command that became disabled before it could run is not recorded.
    popup.showForAnchor(nullptr);
    search->setText(QStringLiteral("command 2"));
    QTest::keyClick(search, Qt::Key_Return);
    c2Enabled = false;
    QTest::qWait(20);
    QCOMPARE(spy.count(), 1);
    QVERIFY(!runs.contains(QStringLiteral("c2")));

    // Choice-list picks are not commands.
    auto* choices = new CommandRegistry;
    choices->registerCommand(makeCommand(QStringLiteral("pwsh"), QStringLiteral("PowerShell"),
                                         [&runs] { runs.append(QStringLiteral("pwsh")); }));
    popup.showChoices(nullptr, choices, QStringLiteral("Select"), QStringLiteral("None"));
    QTest::keyClick(search, Qt::Key_Return);
    QTRY_VERIFY(runs.contains(QStringLiteral("pwsh")));
    QCOMPARE(spy.count(), 1);
}

QTEST_MAIN(CommandPaletteChoicesTest)
#include "CommandPaletteChoicesTest.moc"
