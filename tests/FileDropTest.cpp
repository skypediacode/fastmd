#include "FileDropOverlay.h"
#include "FileDropPlan.h"
#include "ImportManager.h"
#include "RecentHistory.h"
#include "StartPage.h"

#include <QDir>
#include <QDragEnterEvent>
#include <QMimeData>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QtTest>

using FileDrop::Action;

class FileDropTest : public QObject {
    Q_OBJECT

    QTemporaryDir m_dir;

    // Empty files: classification must never need their content.
    QString file(const QString& name)
    {
        const QString path = m_dir.filePath(name);
        QFile out(path);
        if (!out.open(QIODevice::WriteOnly))
            qFatal("cannot create test file");
        return path;
    }

    QString folder(const QString& name)
    {
        QDir(m_dir.path()).mkpath(name);
        return m_dir.filePath(name);
    }

    static QList<Action> actions(const FileDrop::Plan& plan)
    {
        QList<Action> result;
        for (const auto& zone : plan.zones)
            result.append(zone.action);
        return result;
    }

    struct Page {
        RecentHistory files{4};
        RecentHistory folders{4};
        StartPageWidget widget{&files, &folders};
        QMimeData mime;

        explicit Page(const QStringList& paths)
        {
            QList<QUrl> urls;
            for (const QString& path : paths)
                urls.append(QUrl::fromLocalFile(path));
            mime.setUrls(urls);
            widget.setDropClassifier(&FileDrop::plan);
            widget.resize(1000, 640);
            widget.show();
        }

        FileDropOverlay* overlay() const
        {
            return static_cast<FileDropOverlay*>(
                widget.findChild<QWidget*>(QStringLiteral("fileDropOverlay")));
        }

        bool enter(QPoint pos)
        {
            QDragEnterEvent event(pos, Qt::CopyAction | Qt::MoveAction, &mime, Qt::LeftButton, Qt::NoModifier);
            QApplication::sendEvent(&widget, &event);
            return event.isAccepted();
        }

        // Shift-drag proposes a move; the page must still answer with a copy.
        std::pair<bool, Qt::DropAction> move(QPoint pos)
        {
            QDragMoveEvent event(pos, Qt::CopyAction | Qt::MoveAction, &mime, Qt::LeftButton, Qt::ShiftModifier);
            event.setDropAction(Qt::MoveAction);
            QApplication::sendEvent(&widget, &event);
            return {event.isAccepted(), event.dropAction()};
        }

        void leave()
        {
            QDragLeaveEvent event;
            QApplication::sendEvent(&widget, &event);
        }

        bool drop(QPoint pos)
        {
            QDropEvent event(pos, Qt::CopyAction | Qt::MoveAction, &mime, Qt::LeftButton, Qt::NoModifier);
            event.setAccepted(false);
            QApplication::sendEvent(&widget, &event);
            return event.isAccepted();
        }
    };

private slots:
    void eligibility_data()
    {
        QTest::addColumn<QString>("name");
        QTest::addColumn<bool>("open");
        QTest::addColumn<bool>("import");

        for (const char* name : {"a.md", "a.markdown", "a.mdown", "a.mkd", "a.txt", "a.text", "A.MD",
                                 "a.cpp", "a.json", "Makefile", "a.png", "a.svg"})
            QTest::newRow(name) << QString::fromLatin1(name) << true << false;
        for (const char* name : {"a.pdf", "A.PDF", "a.html", "a.htm", "a.tex", "a.typ", "a.rst",
                                 "a.org", "a.ipynb", "a.textile", "a.djot", "a.csv"})
            QTest::newRow(name) << QString::fromLatin1(name) << true << true;
        for (const char* name : {"a.doc", "a.docx", "a.pptx", "a.xlsx", "a.xls", "a.odt", "a.ods",
                                 "a.odp", "a.epub"})
            QTest::newRow(name) << QString::fromLatin1(name) << false << true;
        for (const char* name : {"a.zip", "a.exe", "a.dll", "a.mp4", "a.fastmdunknown", "noextension"})
            QTest::newRow(name) << QString::fromLatin1(name) << false << false;
    }

    void eligibility()
    {
        QFETCH(QString, name);
        QFETCH(bool, open);
        QFETCH(bool, import);
        const auto plan = FileDrop::plan({file(name)});
        QList<Action> expected;
        if (open)
            expected.append(Action::Open);
        if (import)
            expected.append(Action::Import);
        QCOMPARE(actions(plan), expected);
        QCOMPARE(plan.rejected.size(), open || import ? 0 : 1);
    }

    void everyImportFormatOffersImport()
    {
        const QStringList extensions = ImportManager::supportedExtensions() + ImportManager::weavonExtensions();
        for (const QString& extension : extensions)
            QVERIFY2(actions(FileDrop::plan({file("f." + extension)})).contains(Action::Import),
                     qPrintable(extension));
    }

    void folders()
    {
        const QString one = folder("one");
        const auto single = FileDrop::plan({one});
        QCOMPARE(actions(single), QList<Action>{Action::OpenFolder});

        // A folder whose name looks like a document is still a folder.
        QCOMPARE(actions(FileDrop::plan({folder("looks.pdf")})), QList<Action>{Action::OpenFolder});

        const auto two = FileDrop::plan({one, folder("two")});
        QVERIFY(two.zones.isEmpty());
        QVERIFY(two.tooManyFolders);
        QCOMPARE(two.rejected.size(), 2);

        const QString md = file("n.md");
        const auto withFiles = FileDrop::plan({one, folder("two"), md});
        QCOMPARE(withFiles.zones.size(), 1);
        QCOMPARE(withFiles.zones.first().paths, QStringList{md});
        QCOMPARE(withFiles.zones.first().excluded.size(), 2);
    }

    void mixedSelectionNamesWhatEachActionLeavesOut()
    {
        const QString dir = folder("mixed");
        const QString md = file("m.md"), pdf = file("m.pdf"), docx = file("m.docx"), zip = file("m.zip");
        const auto plan = FileDrop::plan({md, pdf, docx, zip, dir});
        QCOMPARE(actions(plan), (QList<Action>{Action::Open, Action::Import}));
        QCOMPARE(plan.zones[0].paths, (QStringList{dir, md, pdf}));
        QCOMPARE(plan.zones[0].excluded, (QStringList{docx, zip}));
        QCOMPARE(plan.zones[1].paths, (QStringList{pdf, docx}));
        QCOMPARE(plan.zones[1].excluded, (QStringList{md, zip, dir}));
    }

    void longNameListsAreSummarised()
    {
        QCOMPARE(FileDropOverlay::nameList({"C:/a", "C:/b", "C:/c"}), QStringLiteral("a, b, c"));
        QVERIFY(FileDropOverlay::nameList({"C:/a", "C:/b", "C:/c", "C:/d", "C:/e"}).contains("2 more"));
    }

    void overlayIsAbsentUntilADrag()
    {
        Page page({file("idle.md")});
        QVERIFY(!page.overlay());
        // Any accepting child would steal the drag and make the overlay flicker.
        for (QWidget* child : page.widget.findChildren<QWidget*>())
            QVERIFY2(!child->acceptDrops(), child->metaObject()->className());
    }

    void zonesFollowTheCursorAndDropRoutes()
    {
        const QString pdf = file("route.pdf");
        Page page({pdf});
        QSignalSpy spy(&page.widget, &StartPageWidget::dropRequested);

        QVERIFY(page.enter({2, 2}));
        QVERIFY(page.overlay()->isVisible());
        QCOMPARE(page.overlay()->geometry(), page.widget.rect());
        const QRect open = page.overlay()->zoneRect(0), import = page.overlay()->zoneRect(1);
        QCOMPARE(open.size(), import.size());
        QCOMPARE(open.top(), import.top());
        QVERIFY(open.right() < import.left());

        QCOMPARE(page.move(open.center()), std::make_pair(true, Qt::CopyAction));
        QCOMPARE(page.overlay()->hoveredZone(), 0);
        QCOMPARE(page.move(import.center()).first, true);
        QCOMPARE(page.overlay()->hoveredZone(), 1);
        QCOMPARE(page.move({2, 2}).first, false);
        QCOMPARE(page.overlay()->hoveredZone(), -1);
        QVERIFY(page.overlay()->isVisible());
        page.widget.grab();

        QVERIFY(page.drop(import.center()));
        QVERIFY(!page.overlay()->isVisible());
        QCOMPARE(spy.count(), 1);
        QCOMPARE(spy.first().at(0).value<Action>(), Action::Import);
        QCOMPARE(spy.first().at(1).toStringList(), QStringList{QDir::fromNativeSeparators(pdf)});
    }

    void dismissalAndRejection()
    {
        Page page({file("x.zip")});
        QSignalSpy spy(&page.widget, &StartPageWidget::dropRequested);
        const QPoint centre = page.widget.rect().center();

        QVERIFY(page.enter(centre));
        QVERIFY(page.overlay()->isVisible());
        QCOMPARE(page.move(centre).first, false);
        page.widget.grab();
        page.leave();
        QVERIFY(!page.overlay()->isVisible());

        page.enter(centre);
        QVERIFY(!page.drop(centre));
        QVERIFY(!page.overlay()->isVisible());

        page.enter(centre);
        page.widget.hide();
        page.widget.show();
        QVERIFY(!page.overlay()->isVisible());
        QCOMPARE(spy.count(), 0);
    }

    void singleZoneIsCentredAndTracksResizing()
    {
        Page page({file("one.md")});
        page.enter({1, 1});
        for (const QSize size : {QSize(1000, 640), QSize(420, 300)}) {
            page.widget.resize(size);
            QApplication::processEvents();
            QCOMPARE(page.overlay()->size(), size);
            const QRect zone = page.overlay()->zoneRect(0);
            QVERIFY(page.widget.rect().contains(zone));
            QVERIFY(qAbs(zone.center().x() - page.widget.rect().center().x()) <= 1);
            QVERIFY(qAbs(zone.center().y() - page.widget.rect().center().y()) <= 1);
            page.widget.grab();
        }
    }

    void nonFileDragsAreIgnored()
    {
        Page page({});
        page.mime.setUrls({QUrl("https://example.com/a.md")});
        QVERIFY(!page.enter({10, 10}));
        QVERIFY(!page.overlay());
    }
};

QTEST_MAIN(FileDropTest)
#include "FileDropTest.moc"
