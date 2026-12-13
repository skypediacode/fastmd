#include "RecentHistory.h"
#include "StartPage.h"
#include "StartupSettings.h"

#include <QCheckBox>
#include <QListWidget>
#include <QToolButton>
#include <QSignalSpy>
#include <QtTest>

class StartPageTest : public QObject {
    Q_OBJECT

private slots:
    void migratesAndPersistsHistory()
    {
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
        RecentHistory files(20);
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
};

QTEST_MAIN(StartPageTest)
#include "StartPageTest.moc"
