#include "CommandHistory.h"
#include "CommandPalettePopup.h"
#include "CommandRegistry.h"
#include "CommandShortcutRegistry.h"
#include "MainWindow.h"
#include "MarkdownEditor.h"
#include "TabWidget.h"

#include "PopupPlacement.h"

#include <QAction>
#include <QApplication>
#include <QClipboard>
#include <QCursor>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QStatusBar>
#include <QScreen>
#include <QSet>
#include <QTest>
#include <QMenuBar>
#include <QSettings>
#include <QStringList>
#include <QTextCursor>
#include <QTemporaryDir>
#include <QToolBar>
#include <cstdio>
#include <functional>

namespace {
int checks = 0;
int failures = 0;
void check(bool ok, const char* expression, int line)
{
    ++checks;
    if (!ok) {
        ++failures;
        std::printf("FAIL line %d: %s\n", line, expression);
    }
}
#define CHECK(x) check((x), #x, __LINE__)

QString plain(QString text)
{
    text.remove(QLatin1Char('&'));
    return text;
}

// "-" is a separator and a trailing ">" marks a submenu.
QStringList outline(const QMenu* menu)
{
    QStringList out;
    for (const QAction* action : menu->actions()) {
        if (action->isSeparator())
            out << QStringLiteral("-");
        else if (action->menu())
            out << plain(action->text()) + QLatin1Char('>');
        else
            out << plain(action->text());
    }
    return out;
}

QMenu* topLevelMenu(const QMenuBar* bar, const QString& title)
{
    for (QAction* action : bar->actions()) {
        if (action->menu() && plain(action->text()) == title)
            return action->menu();
    }
    return nullptr;
}

QAction* findIn(const QMenu* menu, const QString& text)
{
    for (QAction* action : menu->actions()) {
        if (!action->isSeparator() && plain(action->text()) == text)
            return action;
    }
    return nullptr;
}

QStringList toolbarTexts(const QToolBar* toolbar)
{
    QStringList out;
    for (const QAction* action : toolbar->actions())
        out << (action->isSeparator() ? QStringLiteral("-") : plain(action->text()));
    return out;
}

int commandCount(const CommandRegistry* registry, const QString& id)
{
    int count = 0;
    for (const auto& command : registry->commands()) {
        if (command.id == id)
            ++count;
    }
    return count;
}

void run()
{
    // Never show MainWindow: no first paint, startup tasks, or WebView2 host.
    MainWindow window(nullptr, MainWindow::StartupMode::TransferTarget);
    CHECK(QMetaObject::invokeMethod(&window, "newFile", Qt::DirectConnection));
    auto* editor = window.findChild<MarkdownEditor*>();
    auto* bar = window.findChild<QMenuBar*>();
    auto* toolbar = window.findChild<QToolBar*>(QStringLiteral("mainToolbar"));
    CHECK(editor);
    CHECK(bar);
    CHECK(toolbar);
    if (!editor || !bar || !toolbar)
        return;

    // Toolbar: the five removed buttons are gone, Find stays, no separator is
    // doubled, leading or trailing.
    const QStringList tools = toolbarTexts(toolbar);
    for (const char* removed : { "Highlight", "Checklist", "Blockquote", "Horizontal Rule",
                                 "Find and Replace" })
        CHECK(!tools.contains(QString::fromLatin1(removed)));
    CHECK(tools.contains(QStringLiteral("Find")));
    for (const char* kept : { "Bold", "Italic", "Strikethrough", "Heading 1", "Heading 2",
                              "Heading 3", "Bullet List", "Numbered List", "Code Block",
                              "Table", "Page Break" })
        CHECK(tools.contains(QString::fromLatin1(kept)));
    CHECK(!tools.isEmpty() && tools.first() != QStringLiteral("-"));
    for (int i = 1; i < tools.size(); ++i)
        CHECK(!(tools[i] == QStringLiteral("-") && tools[i - 1] == QStringLiteral("-")));

    // Format menu structure.
    QMenu* format = topLevelMenu(bar, QStringLiteral("Format"));
    CHECK(format);
    if (!format)
        return;
    const QStringList expectedFormat = {
        "Bold", "Italic", "Strikethrough", "Highlight", "Subscript", "Superscript", "-",
        "Headings>", "-",
        "Bullet List", "Numbered List", "Checklist", "Blockquote", "-",
        "Align Left", "Align Center", "Align Right", "Justify", "-",
        "Update List Numbers", "Update Section Numbers", "-",
        "Auto Format Document",
    };
    CHECK(outline(format) == expectedFormat);
    if (outline(format) != expectedFormat)
        std::printf("  actual: %s\n", qPrintable(outline(format).join(QStringLiteral(" | "))));

    QMenu* headings = nullptr;
    for (QAction* action : format->actions()) {
        if (action->menu())
            headings = action->menu();
    }
    CHECK(headings);
    if (headings) {
        CHECK(outline(headings) == QStringList({ "Heading 1", "Heading 2", "Heading 3",
                                                 "Heading 4", "Heading 5", "Heading 6" }));
    }

    // Shortcuts are the registry defaults, and each action is the single one
    // shared with the toolbar (no duplicate registration).
    struct Expected { QString text; CommandId id; };
    const Expected shortcuts[] = {
        { QStringLiteral("Bold"), CommandId::FormatBold },
        { QStringLiteral("Italic"), CommandId::FormatItalic },
        { QStringLiteral("Strikethrough"), CommandId::FormatStrikethrough },
        { QStringLiteral("Highlight"), CommandId::FormatHighlight },
        { QStringLiteral("Subscript"), CommandId::FormatSubscript },
        { QStringLiteral("Superscript"), CommandId::FormatSuperscript },
        { QStringLiteral("Bullet List"), CommandId::InsertBulletList },
        { QStringLiteral("Numbered List"), CommandId::InsertNumberList },
        { QStringLiteral("Checklist"), CommandId::InsertChecklist },
        { QStringLiteral("Blockquote"), CommandId::InsertBlockquote },
        { QStringLiteral("Auto Format Document"), CommandId::FormatAutoFormatDocument },
    };
    for (const Expected& e : shortcuts) {
        QAction* action = findIn(format, e.text);
        CHECK(action);
        if (!action)
            continue;
        CHECK(action->shortcut() == CommandShortcutRegistry::defaultShortcut(e.id));
        int owners = 0;
        for (auto* candidate : window.findChildren<QAction*>()) {
            if (candidate->shortcuts().contains(action->shortcut()))
                ++owners;
        }
        CHECK(owners == 1);
    }

    // Behavior from the menu, with and without a selection.
    const struct { QString action; QString text; QString selected; QString plainResult;
                   QString selectedResult; } cases[] = {
        { QStringLiteral("Checklist"), QStringLiteral("item"), QStringLiteral("item"),
          QStringLiteral("- [ ] item"), QStringLiteral("- [ ] item") },
        { QStringLiteral("Blockquote"), QStringLiteral("item"), QStringLiteral("item"),
          QStringLiteral("> item"), QStringLiteral("> item") },
        { QStringLiteral("Bullet List"), QStringLiteral("item"), QStringLiteral("item"),
          QStringLiteral("- item"), QStringLiteral("- item") },
    };
    for (const auto& c : cases) {
        QAction* action = findIn(format, c.action);
        CHECK(action && action->isEnabled());
        if (!action)
            continue;
        editor->setPlainText(c.text);
        QTextCursor cursor = editor->textCursor();
        cursor.movePosition(QTextCursor::End);
        editor->setTextCursor(cursor);
        action->trigger();
        CHECK(editor->toPlainText() == c.plainResult);
        editor->undo();
        editor->setPlainText(c.text);
        editor->selectAll();
        action->trigger();
        CHECK(editor->toPlainText() == c.selectedResult);
    }
    if (QAction* highlight = findIn(format, QStringLiteral("Highlight"))) {
        editor->setPlainText(QStringLiteral("word"));
        editor->selectAll();
        highlight->trigger();
        CHECK(editor->toPlainText() == QStringLiteral("<mark>word</mark>"));
    }
    for (int level = 1; level <= 6 && headings; ++level) {
        QAction* action = findIn(headings, QStringLiteral("Heading %1").arg(level));
        CHECK(action && action->isEnabled());
        if (!action)
            continue;
        editor->setPlainText(QStringLiteral("Title"));
        action->trigger();
        CHECK(editor->toPlainText() == QString(level, QLatin1Char('#')) + QStringLiteral(" Title"));
    }

    // Insert menu keeps Horizontal Rule and gains the toolbar-only commands.
    QMenu* insert = topLevelMenu(bar, QStringLiteral("Insert"));
    CHECK(insert);
    if (insert) {
        const QStringList items = outline(insert);
        for (const char* wanted : { "Horizontal Rule", "Page Break", "Code Block", "Table",
                                    "Insert Markdown Image", "Browse Image...", "Inline Math",
                                    "Block Math", "Links>", "Footnotes>", "Callouts>" })
            CHECK(items.contains(QString::fromLatin1(wanted)));
        for (int i = 1; i < items.size(); ++i)
            CHECK(!(items[i] == QStringLiteral("-") && items[i - 1] == QStringLiteral("-")));
        QAction* rule = findIn(insert, QStringLiteral("Horizontal Rule"));
        CHECK(rule && rule->shortcut() == CommandShortcutRegistry::defaultShortcut(
                                              CommandId::InsertHorizontalRule));
    }

    // Edit menu keeps every search command with its shortcut.
    QMenu* edit = topLevelMenu(bar, QStringLiteral("Edit"));
    CHECK(edit);
    if (edit) {
        const struct { QString text; CommandId id; } search[] = {
            { QStringLiteral("Find…"), CommandId::EditFind },
            { QStringLiteral("Replace…"), CommandId::EditReplace },
            { QStringLiteral("Find Next"), CommandId::EditFindNext },
            { QStringLiteral("Find Previous"), CommandId::EditFindPrevious },
            { QStringLiteral("Find in Files…"), CommandId::EditFindInFiles },
            { QStringLiteral("Replace in Files…"), CommandId::EditReplaceInFiles },
        };
        for (const auto& s : search) {
            QAction* action = findIn(edit, s.text);
            CHECK(action);
            if (action)
                CHECK(action->shortcut() == CommandShortcutRegistry::defaultShortcut(s.id));
        }
    }

    // ---- Edit: Paste as Plain Text directly below Paste ------------------
    if (edit) {
        const QStringList items = outline(edit);
        const int pasteRow = items.indexOf(QStringLiteral("Paste"));
        CHECK(pasteRow >= 0 && items.value(pasteRow + 1) == QStringLiteral("Paste as Plain Text"));
        QAction* smart = findIn(edit, QStringLiteral("Paste"));
        QAction* pastePlain = findIn(edit, QStringLiteral("Paste as Plain Text"));
        CHECK(smart && pastePlain);
        if (smart && pastePlain) {
            const QKeySequence chord(Qt::CTRL | Qt::SHIFT | Qt::Key_V);
            CHECK(pastePlain->shortcut() == chord);
            CHECK(smart->shortcut() == QKeySequence(QKeySequence::Paste));
            int owners = 0;
            for (auto* candidate : window.findChildren<QAction*>()) {
                if (candidate->shortcuts().contains(chord))
                    ++owners;
            }
            CHECK(owners == 1);

            const QString url = QStringLiteral("https://example.com/a");
            QApplication::clipboard()->setText(url);
            editor->setPlainText(QString());
            pastePlain->trigger();
            CHECK(editor->toPlainText() == url);
            editor->setPlainText(QString());
            smart->trigger();
            CHECK(editor->toPlainText() == QStringLiteral("[link text](%1)").arg(url));
            editor->setPlainText(QString());
        }
    }

    // ---- File: active-file group after the Save group -------------------
    QMenu* file = topLevelMenu(bar, QStringLiteral("File"));
    CHECK(file);
    QAction* copyPath = nullptr;
    QAction* reveal = nullptr;
    QAction* terminal = nullptr;
    if (file) {
        const QStringList items = outline(file);
        const int saveAll = items.indexOf(QStringLiteral("Save All"));
        CHECK(saveAll >= 0);
        CHECK(items.mid(saveAll + 1, 7)
              == QStringList({ "-", "Copy Path", "Reveal in Explorer",
                               "Open Folder in Terminal", "-", "Close Tab",
                               "Reopen Closed Tab" }));
        copyPath = findIn(file, QStringLiteral("Copy Path"));
        reveal = findIn(file, QStringLiteral("Reveal in Explorer"));
        terminal = findIn(file, QStringLiteral("Open Folder in Terminal"));
        CHECK(copyPath && reveal && terminal);
        CHECK(!findIn(file, QStringLiteral("Open Active File Folder in External Terminal")));
    }
    if (copyPath && reveal && terminal) {
        // One QAction each, shared with the toolbar; no new shortcuts.
        const QList<QAction*> toolbarActions = toolbar->actions();
        for (QAction* shared : { copyPath, reveal, terminal }) {
            CHECK(toolbarActions.contains(shared));
            CHECK(shared->shortcuts().isEmpty());
            CHECK(shared->isVisible());
        }
        CHECK(reveal->toolTip() == QStringLiteral("Reveal Active File in Explorer"));
        CHECK(terminal->toolTip() == QStringLiteral("Open Active File Folder in Terminal"));

        // Unsaved tab: no path, so all three are disabled.
        CHECK(!copyPath->isEnabled() && !reveal->isEnabled() && !terminal->isEnabled());

        QTemporaryDir dir;
        CHECK(dir.isValid());
        const QString path = dir.filePath(QStringLiteral("active.md"));
        QFile out(path);
        CHECK(out.open(QIODevice::WriteOnly));
        out.write("# active\n");
        out.close();
        CHECK(QMetaObject::invokeMethod(&window, "openFilePath", Qt::DirectConnection,
                                        Q_ARG(QString, path), Q_ARG(bool, false)));
        CHECK(copyPath->isEnabled() && reveal->isEnabled() && terminal->isEnabled());
        QApplication::clipboard()->clear();
        copyPath->trigger();
        CHECK(QApplication::clipboard()->text()
              == QDir::toNativeSeparators(QFileInfo(path).absoluteFilePath()));
    }

    // ---- View: Switch Editor Mode under Word Wrap ------------------------
    QMenu* view = topLevelMenu(bar, QStringLiteral("View"));
    CHECK(view);
    if (view) {
        const QStringList items = outline(view);
        const int wrap = items.indexOf(QStringLiteral("Word Wrap"));
        CHECK(wrap >= 0 && items.value(wrap + 1) == QStringLiteral("Switch Editor Mode"));
        QAction* mode = findIn(view, QStringLiteral("Switch Editor Mode"));
        CHECK(mode);
        if (mode) {
            const QKeySequence ctrlM = CommandShortcutRegistry::defaultShortcut(
                CommandId::ViewSwitchEditorMode);
            CHECK(ctrlM == QKeySequence(Qt::CTRL | Qt::Key_M));
            CHECK(!mode->isCheckable());
            CHECK(mode->shortcut() == ctrlM);
            int owners = 0;
            for (auto* candidate : window.findChildren<QAction*>()) {
                if (candidate->shortcuts().contains(ctrlM))
                    ++owners;
            }
            CHECK(owners == 1);

            // The dynamic toolbar toggle keeps its text and flips with the menu item.
            QAction* toggle = nullptr;
            for (QAction* candidate : toolbar->actions()) {
                if (candidate->isCheckable()
                    && (plain(candidate->text()) == QStringLiteral("Markdown")
                        || plain(candidate->text()) == QStringLiteral("Code/Text")))
                    toggle = candidate;
            }
            CHECK(toggle);
            if (toggle) {
                CHECK(toggle->shortcuts().isEmpty());
                CHECK(toggle->toolTip().startsWith(QStringLiteral("Switch Editor Mode")));
                CHECK(mode->isEnabled() == toggle->isEnabled());
                const QString before = plain(toggle->text());
                mode->trigger();
                CHECK(plain(toggle->text()) != before);
                mode->trigger();
                CHECK(plain(toggle->text()) == before);
            }
        }
    }

    // ---- Nothing functional is reachable only from the toolbar -----------
    {
        QSet<const QAction*> menuActions;
        QSet<QString> menuTexts;
        std::function<void(const QMenu*)> collect = [&](const QMenu* menu) {
            for (const QAction* action : menu->actions()) {
                if (action->isSeparator())
                    continue;
                menuActions.insert(action);
                QString label = plain(action->text());
                while (label.endsWith(QChar(0x2026)) || label.endsWith(QLatin1Char('.')))
                    label.chop(1);
                menuTexts.insert(label);
                if (action->menu())
                    collect(action->menu());
            }
        };
        for (const QAction* top : bar->actions()) {
            if (top->menu())
                collect(top->menu());
        }
        // Toolbar controls whose menu counterpart has another label or is a
        // different action wired to the same slot (proxies and split buttons).
        const QSet<QString> equivalents = {
            QStringLiteral("Open"),           // File > Open...
            QStringLiteral("Find"),           // Edit > Find...
            QStringLiteral("Insert Math"),    // Insert > Inline Math / Block Math
            QStringLiteral("Link"),           // Insert > Links > Insert Inline Link...
            QStringLiteral("Alignment"),      // Format > Align *
            QStringLiteral("Insert Markdown Image"),
            QStringLiteral("Markdown"),       // View > Switch Editor Mode
            QStringLiteral("Code/Text"),
        };
        QStringList exclusive;
        for (const QAction* action : toolbar->actions()) {
            if (action->isSeparator() || action->text().isEmpty())
                continue;
            const QString text = plain(action->text());
            if (menuActions.contains(action) || menuTexts.contains(text)
                || equivalents.contains(text))
                continue;
            exclusive << text;
        }
        if (!exclusive.isEmpty())
            std::printf("  toolbar-only: %s\n", qPrintable(exclusive.join(QStringLiteral(" | "))));
        CHECK(exclusive.isEmpty());
    }

    // ---- Table picker placement -----------------------------------------
    {
        const QSize picker(220, 240);
        const QRect screen(0, 0, 1920, 1040);
        // Below and left-aligned; whole pixels, no scaling applied.
        CHECK(PopupPlacement::below(QRect(100, 50, 36, 36), picker, screen) == QPoint(100, 86));
        // Right edge: shifted left to fit.
        CHECK(PopupPlacement::below(QRect(1900, 50, 20, 20), picker, screen) == QPoint(1700, 70));
        // Bottom edge: flips above the anchor.
        CHECK(PopupPlacement::below(QRect(100, 900, 40, 20), picker, screen) == QPoint(100, 660));
        // Neither fits: clamped to the bottom of the work area.
        CHECK(PopupPlacement::below(QRect(0, 100, 40, 20), picker, QRect(0, 0, 400, 300))
              == QPoint(0, 60));
        // Secondary monitor to the left (negative origin) and one above (negative y).
        const QRect left(-1920, 0, 1920, 1080);
        CHECK(PopupPlacement::below(QRect(-30, 10, 20, 20), picker, left) == QPoint(-220, 30));
        CHECK(PopupPlacement::below(QRect(-1930, 10, 20, 20), picker, left) == QPoint(-1920, 30));
        const QRect above(0, -1080, 1920, 1080);
        CHECK(PopupPlacement::below(QRect(10, -40, 20, 20), picker, above) == QPoint(10, -280));
        // Fractional scaling (150%) is already folded into logical geometry.
        CHECK(PopupPlacement::below(QRect(1279, 20, 36, 36), picker, QRect(0, 0, 1280, 693))
              == QPoint(1060, 56));
    }
    QAction* tableAction = nullptr;
    QAction* tableProxy = nullptr;
    for (QAction* action : toolbar->actions()) {
        if (plain(action->text()) == QStringLiteral("Table"))
            tableProxy = action;
    }
    if (insert)
        tableAction = findIn(insert, QStringLiteral("Table"));
    CHECK(tableAction && tableProxy && tableAction != tableProxy);
    if (tableAction && tableProxy && insert && editor) {
        CHECK(tableProxy->shortcuts().isEmpty());
        CHECK(tableAction->shortcut() == CommandShortcutRegistry::defaultShortcut(
                                             CommandId::InsertTable));
        const auto pickers = [] {
            QList<QWidget*> found;
            for (QWidget* widget : QApplication::topLevelWidgets()) {
                if (widget->objectName() == QStringLiteral("tableSizePicker") && widget->isVisible())
                    found << widget;
            }
            return found;
        };
        const auto closePickers = [&] {
            for (QWidget* widget : pickers())
                widget->close();
            QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        };

        // Insert-menu invocation: opens at the chosen menu item.
        closePickers();
        insert->popup(QPoint(120, 60));
        QTest::qWait(20);
        insert->setActiveAction(tableAction);
        const QRect item = QRect(insert->mapToGlobal(insert->actionGeometry(tableAction).topLeft()),
                                 insert->actionGeometry(tableAction).size());
        QTest::keyClick(insert, Qt::Key_Return);
        QTest::qWait(20);
        QList<QWidget*> opened = pickers();
        CHECK(opened.size() == 1);
        if (opened.size() == 1) {
            const QScreen* screen = QGuiApplication::screenAt(item.center());
            const QRect available = screen ? screen->availableGeometry() : QRect(0, 0, 800, 600);
            const QRect geometry = opened.first()->geometry();
            CHECK(geometry.topLeft() == PopupPlacement::below(item, geometry.size(), available));
            CHECK(available.contains(geometry));
        }
        closePickers();

        // Shortcut / palette invocation: fallback, still on screen.
        tableAction->trigger();
        opened = pickers();
        CHECK(opened.size() == 1);
        if (opened.size() == 1) {
            const QScreen* screen = QGuiApplication::primaryScreen();
            CHECK(screen && screen->availableGeometry().contains(opened.first()->geometry()));
        }
        closePickers();

        // The menu anchor is not remembered by a later non-menu invocation.
        tableAction->trigger();
        opened = pickers();
        CHECK(opened.size() == 1);
        closePickers();

        // Toolbar proxy opens the same picker.
        tableProxy->trigger();
        CHECK(pickers().size() == 1);
        closePickers();
    }

    // Command Palette: ids are the established ones, each registered once.
    QAction* paletteAction = nullptr;
    for (auto* action : window.findChildren<QAction*>()) {
        if (action->shortcut() == QKeySequence(Qt::Key_F1))
            paletteAction = action;
    }
    CHECK(paletteAction);
    if (!paletteAction)
        return;
    paletteAction->trigger();
    auto* registry = window.findChild<CommandRegistry*>();
    CHECK(registry);
    if (!registry)
        return;
    for (const char* id : { "insert.bold", "insert.italic", "insert.strikethrough",
                            "format.highlight", "insert.bullet-list", "insert.numbered-list",
                            "insert.checklist", "insert.blockquote", "insert.heading-1",
                            "insert.heading-6", "insert.horizontal-rule", "insert.table",
                            "insert.image", "insert.inline-math", "insert.block-math",
                            "insert.browse-image", "edit.replace", "edit.find", "edit.paste", "edit.paste-as-plain-text",
                            "file.copy-path", "file.reveal-active-file-in-explorer",
                            "file.open-active-file-folder-in-terminal",
                            "file.open-active-file-folder-in-external-terminal",
                            "view.switch-editor-mode", "navigation.switch-language-mode" })
        CHECK(commandCount(registry, QString::fromLatin1(id)) == 1);
    for (const char* gone : { "format.bold", "format.bullet-list", "format.checklist",
                              "insert.find-and-replace", "file.reveal-in-explorer",
                              "file.open-folder-in-terminal" })
        CHECK(commandCount(registry, QString::fromLatin1(gone)) == 0);

    // File > Export PDF: Standard keeps its shortcut and "File: Export PDF";
    // Professional PDF (Typst) is new and searchable. Export As separates
    // Other Formats from the named formats.
    if (QMenu* file = topLevelMenu(bar, QStringLiteral("File"))) {
        QAction* exportPdf = findIn(file, QStringLiteral("Export PDF"));
        CHECK(exportPdf && exportPdf->menu());
        if (exportPdf && exportPdf->menu()) {
            CHECK(outline(exportPdf->menu())
                  == QStringList({ QStringLiteral("Standard PDF\u2026"),
                                   QStringLiteral("Professional PDF (Typst)\u2026") }));
            QAction* standard = findIn(exportPdf->menu(), QStringLiteral("Standard PDF\u2026"));
            QAction* professional = findIn(exportPdf->menu(), QStringLiteral("Professional PDF (Typst)\u2026"));
            CHECK(standard && standard->shortcut()
                  == CommandShortcutRegistry::defaultShortcut(CommandId::FileExportPdf));
            CHECK(professional && professional->shortcut().isEmpty());
            CHECK(exportPdf->isEnabled() && professional && professional->isEnabled());
        }
        QAction* exportAs = findIn(file, QStringLiteral("Export As"));
        CHECK(exportAs && exportAs->menu());
        if (exportAs && exportAs->menu()) {
            const QStringList formats = outline(exportAs->menu());
            CHECK(formats.size() >= 3 && formats.last() == QStringLiteral("Other Formats\u2026")
                  && formats.at(formats.size() - 2) == QStringLiteral("-")
                  && formats.at(formats.size() - 3) == QStringLiteral("Typst (.typ)\u2026"));
        }
    }
    CHECK(commandCount(registry, QStringLiteral("file.export-pdf")) == 1);
    CHECK(commandCount(registry, QStringLiteral("export-pdf.professional-pdf-(typst)")) == 1);
    CHECK(commandCount(registry, QStringLiteral("export-pdf.standard-pdf")) == 0);
    for (const char* query : { "professional pdf", "typst pdf", "typeset" }) {
        const auto matches = registry->search(QString::fromLatin1(query));
        const bool first = !matches.isEmpty()
            && matches.first().command->id == QStringLiteral("export-pdf.professional-pdf-(typst)");
        CHECK(first);
        if (!first)
            std::printf("  \"%s\" ranks %s first\n", query,
                        matches.isEmpty() ? "nothing" : qPrintable(matches.first().command->id));
    }

    auto* viewMenu = topLevelMenu(bar, QStringLiteral("View"));
    auto* fileMenu = topLevelMenu(bar, QStringLiteral("File"));
    CHECK(viewMenu && fileMenu);
    if (viewMenu && fileMenu) {
        auto* startAction = findIn(viewMenu, QStringLiteral("Start Page"));
        auto* saveAction = findIn(fileMenu, QStringLiteral("Save"));
        auto* closeAction = findIn(fileMenu, QStringLiteral("Close Tab"));
        CHECK(startAction && saveAction && closeAction);
        CHECK(commandCount(registry, QStringLiteral("view.show-start-page")) == 1);
        const auto matches = registry->search(QStringLiteral("Show Start Page"));
        CHECK(!matches.isEmpty());
        if (!matches.isEmpty() && startAction && saveAction && closeAction) {
            const auto* command = matches.first().command;
            CHECK(command->title == QStringLiteral("Show Start Page"));
            const int documentCount = window.tabWidget()->count();
            auto* previousEditor = window.tabWidget()->currentEditor();
            command->run();
            CHECK(window.tabWidget()->count() == documentCount + 1);
            CHECK(window.tabWidget()->currentModel() == nullptr);
            CHECK(window.tabWidget()->currentEditor() == nullptr);
            CHECK(!saveAction->isEnabled());
            startAction->trigger();
            CHECK(window.tabWidget()->count() == documentCount + 1);
            closeAction->trigger();
            CHECK(window.tabWidget()->homeActive());
            CHECK(window.tabWidget()->regularTabCount() == documentCount);
            CHECK(!saveAction->isEnabled());
            window.tabWidget()->setHomeTabVisible(false);
            closeAction->trigger();
            CHECK(window.tabWidget()->count() == documentCount);
            CHECK(window.tabWidget()->currentEditor() == previousEditor);
            CHECK(saveAction->isEnabled());
        }
    }

    editor->document()->setModified(false);
}

QAction* paletteActionOf(MainWindow& window)
{
    for (auto* action : window.findChildren<QAction*>()) {
        if (action->shortcut() == QKeySequence(Qt::Key_F1))
            return action;
    }
    return nullptr;
}

QStringList paletteRows(QListWidget* list)
{
    QStringList rows;
    for (int i = 0; i < list->count(); ++i)
        rows << list->item(i)->text();
    return rows;
}

bool waitFor(const std::function<bool()>& condition)
{
    for (int i = 0; i < 100 && !condition(); ++i)
        QTest::qWait(10);
    return condition();
}

// Suggested on first use, Recently Used once a palette command runs, shared
// through QSettings with the next window, and gone after Restore Defaults.
void runCommandPaletteHistory()
{
    QSettings().remove(CommandHistory::settingsKey());
    const QStringList suggested = {
        QStringLiteral("Suggested"),
        QStringLiteral("Import as Markdown From File"),
        QStringLiteral("Import as Markdown From URL"),
        QStringLiteral("Professional PDF (Typst)"),
        QStringLiteral("Other Formats"),
        QStringLiteral("Print"),
        QStringLiteral("All Commands"),
    };
    const QString statusBarId = QStringLiteral("view.status-bar");

    {
        MainWindow window(nullptr, MainWindow::StartupMode::TransferTarget);
        CHECK(QMetaObject::invokeMethod(&window, "newFile", Qt::DirectConnection));
        QAction* paletteAction = paletteActionOf(window);
        CHECK(paletteAction);
        if (!paletteAction)
            return;
        paletteAction->trigger();
        auto* registry = window.findChild<CommandRegistry*>();
        auto* popup = window.findChild<CommandPalettePopup*>();
        auto* list = popup ? popup->findChild<QListWidget*>(QStringLiteral("commandPaletteList")) : nullptr;
        auto* search = popup ? popup->findChild<QLineEdit*>(QStringLiteral("commandPaletteSearchEdit")) : nullptr;
        CHECK(registry && popup && list && search);
        if (!registry || !popup || !list || !search)
            return;

        for (const char* id : { "file.import-as-markdown-from-file",
                                "file.import-as-markdown-from-url",
                                "export-pdf.professional-pdf-(typst)",
                                "export-as.other-formats", "file.print" })
            CHECK(commandCount(registry, QString::fromLatin1(id)) == 1);
        CHECK(commandCount(registry, statusBarId) == 1);

        const QStringList firstRun = paletteRows(list);
        CHECK(firstRun.mid(0, suggested.size()) == suggested);
        CHECK(firstRun.count(QStringLiteral("Print")) == 1);
        CHECK(list->currentRow() == 1);

        // Escape and menu/shortcut invocations are not palette runs.
        QTest::keyClick(search, Qt::Key_Escape);
        CHECK(!popup->isVisible());
        for (const Command& command : registry->commands()) {
            if (command.id == statusBarId)
                command.run();
        }
        QTest::qWait(20);
        CHECK(CommandHistory::load().isEmpty());

        paletteAction->trigger();
        search->setText(QStringLiteral("Status Bar"));
        CHECK(!paletteRows(list).contains(QStringLiteral("Suggested")));
        QTest::keyClick(search, Qt::Key_Return);
        CHECK(waitFor([] { return !CommandHistory::load().isEmpty(); }));
        CHECK(CommandHistory::load() == QStringList({ statusBarId }));

        paletteAction->trigger();
        const QStringList secondRun = paletteRows(list);
        CHECK(secondRun.size() >= 4 && secondRun.at(0) == QStringLiteral("Recently Used")
              && secondRun.at(1) == QStringLiteral("Status Bar")
              && secondRun.at(2) == QStringLiteral("All Commands"));
        CHECK(!secondRun.contains(QStringLiteral("Suggested")));
        CHECK(secondRun.count(QStringLiteral("Status Bar")) == 1);
        // Enter runs the preselected recent command.
        const bool statusBarBefore = window.statusBar()->isVisibleTo(&window);
        QTest::keyClick(search, Qt::Key_Return);
        CHECK(waitFor([&window, statusBarBefore] {
            return window.statusBar()->isVisibleTo(&window) != statusBarBefore;
        }));
        CHECK(CommandHistory::load() == QStringList({ statusBarId }));
        window.findChild<MarkdownEditor*>()->document()->setModified(false);
    }

    {
        // A restarted app reads the same history.
        MainWindow window(nullptr, MainWindow::StartupMode::TransferTarget);
        QAction* paletteAction = paletteActionOf(window);
        CHECK(paletteAction);
        if (!paletteAction)
            return;
        paletteAction->trigger();
        auto* popup = window.findChild<CommandPalettePopup*>();
        auto* list = popup ? popup->findChild<QListWidget*>(QStringLiteral("commandPaletteList")) : nullptr;
        CHECK(list);
        if (!list)
            return;
        const QStringList rows = paletteRows(list);
        CHECK(rows.size() >= 2 && rows.at(0) == QStringLiteral("Recently Used")
              && rows.at(1) == QStringLiteral("Status Bar"));

        // Restore Defaults clears QSettings; the next open is a first run.
        popup->hide();
        QSettings().clear();
        paletteAction->trigger();
        CHECK(paletteRows(list).mid(0, suggested.size()) == suggested);
        popup->hide();
    }
}
}

int main(int argc, char* argv[])
{
    // Without the offscreen plugin Qt reports "platform plugin not found" in a
    // message box, which a headless run never dismisses.
    if (QDir(QStringLiteral(FASTMD_QT_PLATFORMS_DIR)).exists(QStringLiteral("qoffscreen.dll")))
        qputenv("QT_QPA_PLATFORM_PLUGIN_PATH", QStringLiteral(FASTMD_QT_PLATFORMS_DIR).toLocal8Bit());
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QApplication app(argc, argv);
    QCoreApplication::setOrganizationName(QStringLiteral("FastMDTests"));
    QCoreApplication::setApplicationName(QStringLiteral("MainToolbarMenusTest"));
    QTemporaryDir settings;
    CHECK(settings.isValid());
    if (!settings.isValid())
        return 1;
    QSettings::setDefaultFormat(QSettings::IniFormat);
    QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, settings.path());
    run();
    runCommandPaletteHistory();
    std::printf("%d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
