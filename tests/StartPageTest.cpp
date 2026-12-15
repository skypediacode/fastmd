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
#include <QMenu>
#include <QToolButton>
#include <QSignalSpy>
#include <QtTest>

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
        QAction importMarkdown(QStringLiteral("Import as &Markdown..."));
        StartPageWidget page(&files, &folders, {&newFile, &openFile, &openFolder, &importMarkdown});
        page.resize(1100, 650);
        page.show();

        const auto buttons = quickActions(page);
        QCOMPARE(buttons.size(), 4);
        const QStringList names{QStringLiteral("New File"), QStringLiteral("Open File"),
                                QStringLiteral("Open Folder"), QStringLiteral("Import as Markdown")};
        for (int i = 0; i < 4; ++i)
            QCOMPARE(buttons.at(i)->accessibleName(), names.at(i));
        QCOMPARE(buttons.at(0)->accessibleDescription(),
                 QKeySequence(Qt::CTRL | Qt::Key_N).toString(QKeySequence::NativeText));
        QVERIFY(buttons.at(3)->accessibleDescription().isEmpty());
        // The shortcut lives in the tooltip, not on the button face.
        QCOMPARE(buttons.at(0)->toolTip(), QStringLiteral("New File (%1)")
                     .arg(QKeySequence(Qt::CTRL | Qt::Key_N).toString(QKeySequence::NativeText)));
        QVERIFY(buttons.at(3)->toolTip().isEmpty());

        QSignalSpy newSpy(&newFile, &QAction::triggered);
        QSignalSpy openSpy(&openFile, &QAction::triggered);
        QSignalSpy folderSpy(&openFolder, &QAction::triggered);
        QSignalSpy importSpy(&importMarkdown, &QAction::triggered);
        buttons.at(0)->click();
        buttons.at(1)->click();
        QTest::keyClick(buttons.at(2), Qt::Key_Return);
        QTest::keyClick(buttons.at(3), Qt::Key_Space);
        QCOMPARE(newSpy.size(), 1);
        QCOMPARE(openSpy.size(), 1);
        QCOMPARE(folderSpy.size(), 1);
        QCOMPARE(importSpy.size(), 1);
        importMarkdown.setEnabled(false);
        QVERIFY(!buttons.at(3)->isEnabled());
        importMarkdown.setEnabled(true);
        QVERIFY(buttons.at(3)->isEnabled());
    }

    void importButtonOpensImportMenu()
    {
        RecentHistory files(12);
        RecentHistory folders(12);
        QAction newFile, openFile, openFolder;
        QMenu importMenu;
        QAction* fromFile = importMenu.addAction(QStringLiteral("From &File…"));
        fromFile->setShortcut(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_I));
        QAction* fromUrl = importMenu.addAction(QStringLiteral("From &URL…"));
        fromUrl->setShortcut(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_U));
        StartPageWidget page(&files, &folders, {&newFile, &openFile, &openFolder, fromFile, &importMenu});
        page.resize(1100, 650);
        page.show();
        QVERIFY(QTest::qWaitForWindowExposed(&page));

        auto* button = quickActions(page).at(3);
        const QString fileKeys = fromFile->shortcut().toString(QKeySequence::NativeText);
        const QString urlKeys = fromUrl->shortcut().toString(QKeySequence::NativeText);
        QCOMPARE(button->toolTip(), QStringLiteral("From File (%1)\nFrom URL (%2)").arg(fileKeys, urlKeys));
        QCOMPARE(button->accessibleDescription(), fileKeys + QStringLiteral(", ") + urlKeys);

        // The button opens the menu, anchored below it, and triggers nothing.
        QSignalSpy fileSpy(fromFile, &QAction::triggered);
        QSignalSpy urlSpy(fromUrl, &QAction::triggered);
        button->click();
        QTRY_VERIFY(importMenu.isVisible());
        QCOMPARE(importMenu.pos(), button->mapToGlobal(QPoint(0, button->height())));
        QVERIFY(fileSpy.isEmpty());
        QVERIFY(urlSpy.isEmpty());
        QTest::keyClick(&importMenu, Qt::Key_Escape);
        QTRY_VERIFY(!importMenu.isVisible());

        // Enabled while any item is.
        fromFile->setEnabled(false);
        QVERIFY(button->isEnabled());
        fromUrl->setEnabled(false);
        QVERIFY(!button->isEnabled());
        fromUrl->setEnabled(true);
        QVERIFY(button->isEnabled());
    }

    void quickActionsLayOutInFourTwoOrOneColumn()
    {
        RecentHistory files(12);
        RecentHistory folders(12);
        files.initialize({QStringLiteral("C:/missing/notes.md")}, {});
        folders.initialize({QStringLiteral("C:/missing/folder")}, {});
        QAction newFile, openFile, openFolder, importMarkdown;
        newFile.setShortcut(QKeySequence(Qt::CTRL | Qt::Key_N));
        StartPageWidget page(&files, &folders, {&newFile, &openFile, &openFolder, &importMarkdown});
        page.resize(1100, 650);
        page.show();
        const auto buttons = quickActions(page);
        auto* list = page.findChildren<QListWidget*>().constFirst();
        auto* scroll = page.findChild<QScrollArea*>();

        // Number of buttons sharing the first row.
        const auto columns = [&] {
            int count = 0;
            for (auto* button : buttons)
                count += button->y() == buttons.at(0)->y();
            return count;
        };
        const auto equalAndAligned = [&] {
            for (auto* button : buttons) {
                if (qAbs(button->width() - buttons.at(0)->width()) > 1
                    || button->height() != buttons.at(0)->height())
                    return false;
            }
            const auto* last = buttons.at(columns() - 1);
            const int left = buttons.at(0)->mapTo(&page, QPoint()).x() - list->mapTo(&page, QPoint()).x();
            const int right = last->mapTo(&page, QPoint(last->width(), 0)).x();
            const bool stacked = scroll->viewport()->width() < 760;
            const auto lists = page.findChildren<QListWidget*>();
            const auto* edge = stacked ? list : lists.at(1);
            return left == ThemeCard::RowInset
                && right == edge->mapTo(&page, QPoint(edge->width(), 0)).x() - ThemeCard::RowInset;
        };

        QTRY_COMPARE(columns(), 4);
        QTRY_VERIFY(equalAndAligned());
        page.resize(600, 650);
        QTRY_COMPARE(columns(), 2);
        QTRY_VERIFY(equalAndAligned());
        QCOMPARE(buttons.at(2)->x(), buttons.at(0)->x());
        QCOMPARE(buttons.at(3)->y(), buttons.at(2)->y());
        page.resize(320, 650);
        QTRY_COMPARE(columns(), 1);
        QTRY_VERIFY(equalAndAligned());
        const int singleLine = buttons.at(0)->height();

        // Zoom moves the breakpoints: the same width holds fewer columns.
        page.resize(1100, 650);
        page.setZoomPercent(200);
        QTRY_COMPARE(columns(), 2);
        page.setZoomPercent(50);
        QTRY_COMPARE(columns(), 4);

        // Narrowest window at the largest zoom: labels wrap, nothing overflows.
        page.setZoomPercent(200);
        page.resize(320, 650);
        QTRY_COMPARE(columns(), 1);
        // Import as Markdown cannot fit on one line, so it wraps inside the
        // zoomed minimum height instead of widening past the card.
        QTRY_VERIFY(buttons.at(3)->sizeHint().width() > buttons.at(3)->width());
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
