#include "CommandRegistry.h"
#include "CommandShortcutRegistry.h"
#include "MainWindow.h"
#include "MarkdownEditor.h"

#include <QAction>
#include <QApplication>
#include <QMenu>
#include <QMenuBar>
#include <QSettings>
#include <QStringList>
#include <QTextCursor>
#include <QTemporaryDir>
#include <QToolBar>
#include <cstdio>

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
                            "insert.browse-image", "edit.replace", "edit.find" })
        CHECK(commandCount(registry, QString::fromLatin1(id)) == 1);
    for (const char* gone : { "format.bold", "format.bullet-list", "format.checklist",
                              "insert.find-and-replace" })
        CHECK(commandCount(registry, QString::fromLatin1(gone)) == 0);

    editor->document()->setModified(false);
}
}

int main(int argc, char* argv[])
{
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
    std::printf("%d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
