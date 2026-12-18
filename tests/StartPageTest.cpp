#include "RecentHistory.h"
#include "StartPage.h"
#include "StartupSettings.h"
#include "ThemePalette.h"

#include <QAbstractButton>
#include <QAction>
#include <QCheckBox>
#include <QLabel>
#include <QScrollArea>
#include <QScrollBar>
#include <QListWidget>
#include <QToolButton>
#include <QSignalSpy>
#include <QtTest>
#include <algorithm>

class StartPageTest : public QObject {
    Q_OBJECT

    static QList<QAbstractButton*> quickActions(const QWidget& page)
    {
        QList<QAbstractButton*> buttons;
        for (auto* button : page.findChildren<QAbstractButton*>())
            if (button->objectName() == QStringLiteral("startPageAction"))
                buttons.append(button);
        return buttons;
    }

private slots:
    void migratesAndPersistsHistory()
    {
        QVERIFY(StartupSettings::preloads(QStringLiteral("showHomeTab")));
        RecentHistory files(3);
        files.initialize({QStringLiteral("C:\\Notes\\one.md"), QStringLiteral("c:/notes/./ONE.md"),
                          QStringLiteral("C:/Notes/two.md"), QStringLiteral("C:/missing.md")}, {});
        QCOMPARE(files.paths().size(), 3);
        QVERIFY(!files.entries().first().accessed.isValid());
        files.setPinned(QStringLiteral("c:/notes/ONE.md"), true);
        files.add(QStringLiteral("C:/three.md"));
        files.add(QStringLiteral("C:/four.md"));
        QCOMPARE(files.paths().first(), QStringLiteral("C:/Notes/one.md"));
        QCOMPARE(files.paths().at(1), QStringLiteral("C:/four.md"));
        QVERIFY(!files.paths().contains(QStringLiteral("C:/missing.md")));

        RecentHistory restored(3);
        restored.initialize(files.paths(), files.metadata());
        QCOMPARE(restored.paths(), files.paths());
        QVERIFY(restored.entries().first().accessed.isValid());
        restored.clear();
        QCOMPARE(restored.paths(), QStringList{QStringLiteral("C:/Notes/one.md")});
        restored.setPinned(restored.paths().first(), false);
        restored.clear();
        QVERIFY(restored.paths().isEmpty());
    }

    void mergeKeepsPinAndRecency()
    {
        RecentHistory files(3);
        files.initialize({QStringLiteral("C:/current.md"), QStringLiteral("C:/middle.md"),
                          QStringLiteral("C:/old.md")}, {});
        files.setPinned(QStringLiteral("C:/old.md"), true);
        files.rename(QStringLiteral("C:/old.md"), QStringLiteral("C:/current.md"));
        QCOMPARE(files.paths(), (QStringList{QStringLiteral("C:/current.md"), QStringLiteral("C:/middle.md")}));
        QVERIFY(files.entries().first().pinned);
    }

    void responsiveAndInteractive()
    {
        RecentHistory files(12);
        RecentHistory folders(12);
        files.initialize({QStringLiteral("C:/missing/notes.md")}, {});
        folders.initialize({QStringLiteral("C:/missing/folder")}, {});
        StartPageWidget page(&files, &folders);
        page.resize(1050, 650);
        page.show();

        const auto lists = page.findChildren<QListWidget*>();
        QCOMPARE(lists.size(), 2);
        auto* fileList = lists.at(0);
        auto* folderList = lists.at(1);
        QTRY_COMPARE(fileList->mapTo(&page, QPoint()).y(), folderList->mapTo(&page, QPoint()).y());
        page.resize(620, 650);
        QTRY_VERIFY(fileList->mapTo(&page, QPoint()).y() < folderList->mapTo(&page, QPoint()).y());
        // Short lists in a tall page must not push the checkbox down.
        page.resize(620, 1400);
        auto* startup = page.findChild<QCheckBox*>();
        QTRY_VERIFY(startup->mapTo(&page, QPoint()).y()
                    - (folderList->mapTo(&page, QPoint()).y() + folderList->height()) < 64);

        QSignalSpy openFile(&page, &StartPageWidget::fileRequested);
        fileList->setCurrentRow(0);
        QTest::keyClick(fileList, Qt::Key_Return);
        QCOMPARE(openFile.takeFirst().at(0).toString(), QStringLiteral("C:/missing/notes.md"));
        const QRect row = fileList->visualItemRect(fileList->item(0));
        QTest::mouseClick(fileList->viewport(), Qt::LeftButton, {}, QPoint(row.right() - 12, row.center().y()));
        QVERIFY(files.entries().first().pinned);
        QVERIFY(openFile.isEmpty());

        const auto clearButtons = page.findChildren<QToolButton*>();
        QCOMPARE(clearButtons.size(), 2);
        QVERIFY(!clearButtons.at(0)->isEnabled());
        clearButtons.at(1)->click();
        QVERIFY(folders.paths().isEmpty());
        QCOMPARE(files.paths().size(), 1);

        QSignalSpy settingChanged(&page, &StartPageWidget::showOnStartupChanged);
        page.setShowOnStartup(true);
        QVERIFY(settingChanged.isEmpty());
        auto* check = page.findChild<QCheckBox*>();
        QVERIFY(check->isChecked());
        check->click();
        QCOMPARE(settingChanged.takeFirst().at(0).toBool(), false);
        QVERIFY(StartupSettings::preloads(QStringLiteral("showStartPageOnStartup")));
        QVERIFY(StartupSettings::preloads(QStringLiteral("recentFilesMetadata")));
        QVERIFY(StartupSettings::preloads(QStringLiteral("workspace/recentFoldersMetadata")));
    }
    void quickActionsTriggerExistingActions()
    {
        RecentHistory files(12);
        RecentHistory folders(12);
        QAction newFile(QStringLiteral("&New"));
        newFile.setShortcut(QKeySequence(Qt::CTRL | Qt::Key_N));
        QAction openFile(QStringLiteral("&Open..."));
        QAction openFolder(QStringLiteral("Open &Folder..."));
        QAction importFile(QStringLiteral("From &File…"));
        importFile.setShortcut(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_I));
        QAction importUrl(QStringLiteral("From &URL…"));
        importUrl.setShortcut(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_U));
        StartPageWidget page(&files, &folders, {&newFile, &openFile, &openFolder, &importFile, &importUrl});
        page.resize(1100, 650);
        page.show();

        const auto buttons = quickActions(page);
        QCOMPARE(buttons.size(), 5);
        const QStringList names{QStringLiteral("New File"), QStringLiteral("Open File"),
                                QStringLiteral("Open Folder"), QStringLiteral("Import File"),
                                QStringLiteral("Import URL")};
        for (int i = 0; i < 5; ++i)
            QCOMPARE(buttons.at(i)->accessibleName(), names.at(i));
        const auto keys = [](const QAction& action) {
            return action.shortcut().toString(QKeySequence::NativeText);
        };
        QCOMPARE(buttons.at(0)->accessibleDescription(), keys(newFile));
        QVERIFY(buttons.at(1)->accessibleDescription().isEmpty());
        // The shortcut lives in the tooltip, not on the button face.
        QCOMPARE(buttons.at(0)->toolTip(), QStringLiteral("New File (%1)").arg(keys(newFile)));
        QVERIFY(buttons.at(1)->toolTip().isEmpty());
        QCOMPARE(buttons.at(3)->toolTip(), QStringLiteral("Import File as Markdown (%1)").arg(keys(importFile)));
        QCOMPARE(buttons.at(4)->toolTip(), QStringLiteral("Import URL as Markdown (%1)").arg(keys(importUrl)));

        QSignalSpy newSpy(&newFile, &QAction::triggered);
        QSignalSpy openSpy(&openFile, &QAction::triggered);
        QSignalSpy folderSpy(&openFolder, &QAction::triggered);
        QSignalSpy fileSpy(&importFile, &QAction::triggered);
        QSignalSpy urlSpy(&importUrl, &QAction::triggered);
        buttons.at(0)->click();
        buttons.at(1)->click();
        QTest::keyClick(buttons.at(2), Qt::Key_Return);
        QTest::keyClick(buttons.at(3), Qt::Key_Space);
        buttons.at(4)->click();
        QCOMPARE(newSpy.size(), 1);
        QCOMPARE(openSpy.size(), 1);
        QCOMPARE(folderSpy.size(), 1);
        QCOMPARE(fileSpy.size(), 1);
        QCOMPARE(urlSpy.size(), 1);
        importUrl.setEnabled(false);
        QVERIFY(!buttons.at(4)->isEnabled());
        QVERIFY(buttons.at(3)->isEnabled());
        importUrl.setEnabled(true);
        QVERIFY(buttons.at(4)->isEnabled());
    }

    void actionColumnsFollowNaturalWidth()
    {
        // Five 100px buttons with 10px gaps: 540 for one row, 320 for three.
        QCOMPARE(StartPageWidget::actionColumnsFor(540, 100, 10, 5), 5);
        QCOMPARE(StartPageWidget::actionColumnsFor(539, 100, 10, 5), 3);
        QCOMPARE(StartPageWidget::actionColumnsFor(320, 100, 10, 5), 3);
        QCOMPARE(StartPageWidget::actionColumnsFor(319, 100, 10, 5), 1);
        QCOMPARE(StartPageWidget::actionColumnsFor(430, 100, 10, 4), 4);
        QCOMPARE(StartPageWidget::actionColumnsFor(210, 100, 10, 4), 2);
        QCOMPARE(StartPageWidget::actionColumnsFor(209, 100, 10, 4), 1);
        QCOMPARE(StartPageWidget::actionColumnsFor(10, 100, 10, 1), 1);
    }

    void quickActionsLayOutInFiveThreeTwoOrOneColumn()
    {
        RecentHistory files(12);
        RecentHistory folders(12);
        files.initialize({QStringLiteral("C:/missing/notes.md")}, {});
        folders.initialize({QStringLiteral("C:/missing/folder")}, {});
        QAction newFile, openFile, openFolder, importFile, importUrl;
        newFile.setShortcut(QKeySequence(Qt::CTRL | Qt::Key_N));
        StartPageWidget page(&files, &folders, {&newFile, &openFile, &openFolder, &importFile, &importUrl});
        page.resize(1100, 650);
        page.show();
        const auto buttons = quickActions(page);
        QCOMPARE(buttons.size(), 5);
        auto* list = page.findChildren<QListWidget*>().constFirst();
        auto* scroll = page.findChild<QScrollArea*>();

        const auto columns = [&] {
            int count = 0;
            for (auto* button : buttons)
                count += button->y() == buttons.at(0)->y();
            return count;
        };
        const auto rightOf = [&](const QAbstractButton* button) {
            return button->mapTo(&page, QPoint(button->width(), 0)).x();
        };
        // Equal widths within each row, one height, and every row spanning the
        // row-highlight edges of the content below.
        const auto equalAndAligned = [&] {
            const bool stacked = scroll->viewport()->width() < 760;
            const auto lists = page.findChildren<QListWidget*>();
            const auto* edge = stacked ? list : lists.at(1);
            const int left = list->mapTo(&page, QPoint()).x() + ThemeCard::RowInset;
            const int right = edge->mapTo(&page, QPoint(edge->width(), 0)).x() - ThemeCard::RowInset;
            for (auto* button : buttons) {
                if (button->height() != buttons.at(0)->height())
                    return false;
                for (auto* other : buttons) {
                    if (other->y() == button->y() && qAbs(other->width() - button->width()) > 1)
                        return false;
                }
                const bool rowStart = std::none_of(buttons.cbegin(), buttons.cend(), [&](auto* other) {
                    return other->y() == button->y() && other->x() < button->x();
                });
                const bool rowEnd = std::none_of(buttons.cbegin(), buttons.cend(), [&](auto* other) {
                    return other->y() == button->y() && other->x() > button->x();
                });
                if (rowStart && button->mapTo(&page, QPoint()).x() != left)
                    return false;
                if (rowEnd && qAbs(rightOf(button) - right) > 1)
                    return false;
            }
            return true;
        };

        QTRY_COMPARE(columns(), 5);
        QTRY_VERIFY(equalAndAligned());
        page.resize(600, 650);
        QTRY_COMPARE(columns(), 3);
        QTRY_VERIFY(equalAndAligned());
        QCOMPARE(buttons.at(3)->x(), buttons.at(0)->x());
        QCOMPARE(buttons.at(4)->y(), buttons.at(3)->y());
        QVERIFY(buttons.at(3)->y() > buttons.at(0)->y());
        QCOMPARE(rightOf(buttons.at(4)), rightOf(buttons.at(2)));
        page.resize(320, 650);
        QTRY_COMPARE(columns(), 1);
        QTRY_VERIFY(equalAndAligned());
        const int singleLine = buttons.at(0)->height();

        // Zoom moves the breakpoints: the same width holds fewer columns.
        page.resize(1100, 650);
        page.setZoomPercent(200);
        QTRY_VERIFY(columns() < 5);
        QTRY_VERIFY(equalAndAligned());
        page.setZoomPercent(50);
        QTRY_COMPARE(columns(), 5);

        // Narrowest window at the largest zoom: labels wrap, nothing overflows.
        page.setZoomPercent(200);
        page.resize(320, 650);
        QTRY_COMPARE(columns(), 1);
        QTRY_VERIFY(buttons.at(2)->sizeHint().width() > buttons.at(2)->width());
        QTRY_VERIFY(buttons.at(0)->height() >= 2 * singleLine);
        QTRY_VERIFY(equalAndAligned());
        QVERIFY(scroll->widget()->width() <= scroll->viewport()->width());
        auto* startup = page.findChild<QCheckBox*>();
        QVERIFY(startup->text().contains(QLatin1Char('\n')));
        QVERIFY(startup->mapTo(&page, QPoint(startup->width(), 0)).x() <= page.width());
        for (auto* clear : page.findChildren<QToolButton*>())
            QTRY_VERIFY(clear->mapTo(&page, QPoint(clear->width(), 0)).x() <= page.width());
        page.setZoomPercent(100);
        page.resize(1100, 650);
        QTRY_VERIFY(!startup->text().contains(QLatin1Char('\n')));
        QTRY_COMPARE(columns(), 5);
    }

    void historyLimitTrimsOnlyUnpinned()
    {
        RecentHistory files(RecentHistory::DefaultLimit);
        QStringList paths;
        for (int i = 0; i < 6; ++i)
            paths.append(QStringLiteral("C:/n%1.md").arg(i));
        files.initialize(paths, {});
        files.setPinned(QStringLiteral("C:/n5.md"), true);
        QSignalSpy changed(&files, &RecentHistory::changed);
        files.setLimits(2, 2);
        QCOMPARE(changed.size(), 1);
        // The oldest unpinned entries go; the pinned one stays whatever its age.
        QCOMPARE(files.paths(), (QStringList{QStringLiteral("C:/n5.md"), QStringLiteral("C:/n0.md"),
                                             QStringLiteral("C:/n1.md")}));
        files.setLimits(2, 2);
        QCOMPARE(changed.size(), 1);
        // Raising the limit does not bring trimmed entries back.
        files.setLimits(10, 10);
        QCOMPARE(files.paths().size(), 3);
        files.add(QStringLiteral("C:/new.md"));
        QCOMPARE(files.paths().size(), 4);
    }

    void startPageLimitHidesWithoutDeleting()
    {
        RecentHistory files(RecentHistory::DefaultLimit);
        RecentHistory folders(RecentHistory::DefaultLimit);
        QStringList paths;
        for (int i = 0; i < 8; ++i)
            paths.append(QStringLiteral("C:/missing/n%1.md").arg(i));
        files.initialize(paths, {});
        files.setPinned(QStringLiteral("C:/missing/n7.md"), true);
        files.setPinned(QStringLiteral("C:/missing/n6.md"), true);
        StartPageWidget page(&files, &folders);
        page.resize(1000, 650);
        page.show();
        auto* fileList = page.findChildren<QListWidget*>().constFirst();
        QCOMPARE(fileList->count(), 8);

        files.setLimits(RecentHistory::DefaultLimit, 3);
        // Both pinned entries plus the three most recent unpinned ones.
        QCOMPARE(fileList->count(), 5);
        QVERIFY(fileList->item(0)->data(Qt::UserRole + 3).toBool());
        QVERIFY(fileList->item(1)->data(Qt::UserRole + 3).toBool());
        QCOMPARE(fileList->item(2)->data(Qt::UserRole).toString(), QStringLiteral("C:/missing/n0.md"));
        QCOMPARE(fileList->item(4)->data(Qt::UserRole).toString(), QStringLiteral("C:/missing/n2.md"));
        QCOMPARE(files.paths().size(), 8);
        QCOMPARE(files.displayEntries().size(), 5);

        // Removing a shown entry reveals the next hidden one.
        files.remove(QStringLiteral("C:/missing/n0.md"));
        QCOMPARE(fileList->count(), 5);
        QCOMPARE(fileList->item(4)->data(Qt::UserRole).toString(), QStringLiteral("C:/missing/n3.md"));
        files.setLimits(RecentHistory::DefaultLimit, RecentHistory::DefaultLimit);
        QCOMPARE(fileList->count(), 7);
    }

    void limitsAreClampedAndPersisted()
    {
        QCOMPARE(RecentHistory::DefaultLimit, 12);
        QCOMPARE(RecentHistory::boundedLimit(0), RecentHistory::MinimumLimit);
        QCOMPARE(RecentHistory::boundedLimit(999), RecentHistory::MaximumLimit);
        QCOMPARE(RecentHistory::boundedDisplayLimit(30, 10), 10);
        QCOMPARE(RecentHistory::boundedDisplayLimit(-5, 10), RecentHistory::MinimumLimit);
        QCOMPARE(RecentHistory::boundedDisplayLimit(20, 999), 20);

        RecentHistory files(RecentHistory::DefaultLimit);
        files.setLimits(5, 40);
        QCOMPARE(files.limit(), 5);
        QCOMPARE(files.displayLimit(), 5);
        files.setLimits(0, 0);
        QCOMPARE(files.limit(), RecentHistory::MinimumLimit);

        // Before the saved list is loaded, a limit change must not announce an
        // empty list (that would persist it over the saved one).
        RecentHistory fresh(RecentHistory::DefaultLimit);
        QSignalSpy changed(&fresh, &RecentHistory::changed);
        fresh.setLimits(3, 2);
        QVERIFY(changed.isEmpty());
        fresh.initialize({QStringLiteral("C:/a.md"), QStringLiteral("C:/b.md"),
                          QStringLiteral("C:/c.md"), QStringLiteral("C:/d.md")}, {});
        QCOMPARE(fresh.paths().size(), 3);

        for (const char* key : {"recent/filesLimit", "recent/filesStartPageLimit",
                                "recent/foldersLimit", "recent/foldersStartPageLimit"})
            QVERIFY2(StartupSettings::preloads(QString::fromLatin1(key)), key);
    }

    void zoomScalesPageAndWheelZooms()
    {
        QCOMPARE(StartPageWidget::normalizedZoom(10), StartPageWidget::MinimumZoom);
        QCOMPARE(StartPageWidget::normalizedZoom(900), StartPageWidget::MaximumZoom);
        QCOMPARE(StartPageWidget::normalizedZoom(104), 100);
        QCOMPARE(StartPageWidget::steppedZoom(100, 1), 110);
        QCOMPARE(StartPageWidget::steppedZoom(200, 1), 200);
        QCOMPARE(StartPageWidget::steppedZoom(50, -1), 50);
        QVERIFY(StartupSettings::preloads(QStringLiteral("startPage/zoom")));

        RecentHistory files(12);
        RecentHistory folders(12);
        QStringList paths;
        for (int i = 0; i < 15; ++i)
            paths.append(QStringLiteral("C:/missing/note%1.md").arg(i));
        files.initialize(paths, {});
        folders.initialize({QStringLiteral("C:/missing/folder")}, {});
        StartPageWidget page(&files, &folders);
        page.resize(1000, 500);
        page.show();

        const auto lists = page.findChildren<QListWidget*>();
        auto* fileList = lists.at(0);
        auto* folderList = lists.at(1);
        auto* heading = page.findChild<QLabel*>(QStringLiteral("startPageHeading"));
        QTRY_COMPARE(fileList->mapTo(&page, QPoint()).y(), folderList->mapTo(&page, QPoint()).y());
        const int rowHeight = fileList->sizeHintForRow(0);
        const int headingSize = heading->font().pixelSize();

        page.setZoomPercent(150);
        QCOMPARE(page.zoomPercent(), 150);
        QTRY_VERIFY(fileList->sizeHintForRow(0) >= rowHeight * 3 / 2 - 1);
        QCOMPARE(heading->font().pixelSize(), qRound(15 * 1.5));
        // The two-column breakpoint scales with the content, so 1000px stacks.
        QTRY_VERIFY(fileList->mapTo(&page, QPoint()).y() < folderList->mapTo(&page, QPoint()).y());

        // A page taller than its card scrolls; the two columns keep their
        // headings and rows aligned instead of being squeezed.
        page.setZoomPercent(120);
        page.resize(1600, 400);
        QTRY_COMPARE(fileList->mapTo(&page, QPoint()).y(), folderList->mapTo(&page, QPoint()).y());

        page.resize(1000, 500);
        page.setZoomPercent(100);
        QTRY_COMPARE(fileList->sizeHintForRow(0), rowHeight);
        QCOMPARE(heading->font().pixelSize(), headingSize);
        QVERIFY(page.styleSheet().isEmpty());

        // Ctrl+Wheel zooms (high-resolution deltas accumulate) and never scrolls;
        // a plain wheel still scrolls.
        auto* scroll = page.findChild<QScrollArea*>();
        page.resize(1000, 300);
        QTRY_VERIFY(scroll->verticalScrollBar()->maximum() > 0);
        QSignalSpy zoom(&page, &StartPageWidget::zoomRequested);
        auto wheel = [&](QWidget* target, int delta, Qt::KeyboardModifiers modifiers) {
            const QPoint pos = target->rect().center();
            QWheelEvent event(pos, target->mapToGlobal(pos), {}, QPoint(0, delta), Qt::NoButton,
                              modifiers, Qt::NoScrollPhase, false);
            QApplication::sendEvent(target, &event);
        };
        wheel(fileList->viewport(), 60, Qt::ControlModifier);
        QVERIFY(zoom.isEmpty());
        wheel(fileList->viewport(), 60, Qt::ControlModifier);
        QCOMPARE(zoom.takeFirst().at(0).toInt(), 1);
        wheel(page.findChild<QCheckBox*>(), -120, Qt::ControlModifier);
        QCOMPARE(zoom.takeFirst().at(0).toInt(), -1);
        QCOMPARE(scroll->verticalScrollBar()->value(), 0);
        wheel(scroll->viewport(), -120, Qt::NoModifier);
        QVERIFY(zoom.isEmpty());
        QVERIFY(scroll->verticalScrollBar()->value() > 0);
    }
};

QTEST_MAIN(StartPageTest)
#include "StartPageTest.moc"
