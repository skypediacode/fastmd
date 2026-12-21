// Following links in documents. LinkNavigation decides what a link means; this
// is the only place that acts on it, for the Editor, the Preview and viewers.
#include "MainWindow.h"

#include "ExportManager.h"
#include "IconHelper.h"
#include "MarkdownEditor.h"
#include "MarkdownToc.h"
#include "PreviewWidget.h"
#include "TabWidget.h"
#include "ThemedMessageBox.h"
#include "WorkspaceFileOps.h"

#include <QApplication>
#include <QClipboard>
#include <QCursor>
#include <QDesktopServices>
#include <QDir>
#include <QFileInfo>
#include <QFutureWatcher>
#include <QMenu>
#include <QStatusBar>
#include <QTimer>
#include <QToolTip>
#include <QtConcurrent>

#include <algorithm>

using LinkNavigation::FileAction;
using LinkNavigation::Found;
using LinkNavigation::Target;

namespace {
constexpr int kMessageMs = 6000;
constexpr int kMaxShownChars = 160;
// How long a document opened for one of its headings may take to render before
// a render counts as the user's own edit instead.
constexpr int kFirstRenderMs = 5000;

QString elided(const QString& text)
{
    return text.size() > kMaxShownChars ? text.left(kMaxShownChars) + QChar(0x2026) : text;
}
}

void MainWindow::showLinkMessage(const QString& text)
{
    if (statusBar()->isVisible())
        statusBar()->showMessage(text, kMessageMs);
    else
        QToolTip::showText(QCursor::pos(), text, this, {}, kMessageMs);
}

void MainWindow::followLink(const QString& href, const QString& sourcePath,
                            bool preferDefaultApplication)
{
    const Target target = LinkNavigation::classify(href, sourcePath);
    switch (target.kind) {
    case Target::Kind::Invalid:
        showLinkMessage(tr("This link has no usable destination: %1").arg(elided(href)));
        return;
    case Target::Kind::Blocked:
        showLinkMessage(tr("FastMD does not open this kind of link: %1").arg(elided(href)));
        return;
    case Target::Kind::NeedsSource:
        showLinkMessage(tr("Save this document first to follow relative links: %1").arg(elided(href)));
        return;
    case Target::Kind::Web:
        if (!QDesktopServices::openUrl(target.url))
            showLinkMessage(tr("No application could open %1").arg(elided(href)));
        return;
    case Target::Kind::Anchor:
        if (m_tabs)
            goToFragment(m_tabs->currentPage(), target.fragment, false);
        return;
    case Target::Kind::Local:
        break;
    }

    probeLink(target, sourcePath, preferDefaultApplication);
}

void MainWindow::probeLink(const Target& target, const QString& sourcePath,
                           bool preferDefaultApplication, const QString& confirmedServer)
{
    // A disconnected drive can stall for seconds. The watcher is a child of the
    // window, so a result that lands after it is gone is dropped.
    using Probed = std::pair<Target, Found>;
    auto* watcher = new QFutureWatcher<Probed>(this);
    connect(watcher, &QFutureWatcherBase::finished, this,
            [this, watcher, sourcePath, preferDefaultApplication] {
        const auto [probed, found] = watcher->result();
        watcher->deleteLater();
        if (found != Found::NeedsConfirmation) {
            openLinkTarget(probed, found, preferDefaultApplication);
            return;
        }
        if (themedQuestion(this, tr("Open Network Link"),
                tr("This link leads to the network server \"%1\". Connecting can send your "
                   "Windows sign-in details to it.\n\nOpen it?").arg(probed.foreignServer),
                QMessageBox::Yes | QMessageBox::No, QMessageBox::No) == QMessageBox::Yes)
            probeLink(probed, sourcePath, preferDefaultApplication, probed.foreignServer);
    });
    watcher->setFuture(QtConcurrent::run(
        [probed = Target(target), sourcePath, confirmedServer]() mutable -> Probed {
            const Found found = LinkNavigation::probe(probed, sourcePath, confirmedServer);
            return { probed, found };
        }));
}

void MainWindow::openLinkTarget(const Target& target, Found found, bool preferDefaultApplication)
{
    const QString& path = target.path;
    if (found == Found::Missing) {
        showLinkMessage(tr("File not found: %1").arg(elided(QDir::toNativeSeparators(path))));
        return;
    }
    if (found == Found::Directory) {
        WorkspaceFileOps::revealInExplorer(path, true);
        return;
    }

    const bool wasOpen = findOpenDocument(path).page != nullptr;
    switch (LinkNavigation::fileAction(path, wasOpen || canOpenNatively(path),
                                       preferDefaultApplication)) {
    case FileAction::RevealInExplorer:
        WorkspaceFileOps::revealInExplorer(path, false);
        return;
    case FileAction::OpenWithDefaultApplication:
        if (!QDesktopServices::openUrl(QUrl::fromLocalFile(path)))
            showLinkMessage(tr("No application could open %1")
                                .arg(elided(QDir::toNativeSeparators(path))));
        return;
    case FileAction::OpenInFastMD:
        break;
    }

    const int pdfPage = DocumentModel::modeForPath(path) == EditorMode::Pdf
        ? LinkNavigation::pdfPage(target.fragment) : 0;

    // openUnsupportedAsSource: a file that stops looking like text before it is
    // read must open as a source tab, never through the shell.
    openFilePath(path, true, std::max(pdfPage, 0));
    // Afterwards: the tab change shows the status bar labels a message hides.
    if (pdfPage < 0)
        showLinkMessage(tr("Not a page number: %1").arg(elided(QLatin1Char('#') + target.fragment)));
    if (target.fragment.isEmpty())
        return;
    const OpenDocumentRef opened = findOpenDocument(path);
    if (!opened.page || opened.page->model->editorMode() != EditorMode::Markdown)
        return;
    // Next turn, after the tab activation settles.
    QTimer::singleShot(0, opened.window,
                       [path, window = opened.window, fragment = target.fragment, wasOpen] {
        const OpenDocumentRef document = findOpenDocument(path);
        if (document.page && document.window == window)
            window->goToFragment(document.page, fragment, !wasOpen);
    });
}

void MainWindow::goToFragment(TabPage* page, const QString& fragment, bool justOpened)
{
    if (!page || !page->editor || page->model->editorMode() != EditorMode::Markdown)
        return;
    const QString text = page->editor->toPlainText();
    const ExportManager::FrontMatter frontMatter = ExportManager::findYamlFrontMatter(text);
    const int bodyLine = MarkdownToc::lineForFragment(text.mid(frontMatter.bodyOffset), fragment);
    if (bodyLine == 0) {
        showLinkMessage(tr("Heading not found: %1").arg(elided(QLatin1Char('#') + fragment)));
        return;
    }
    const int line = bodyLine + frontMatter.lineCount;

    if (!justOpened)
        recordNavigationDeparture();
    // A hidden Editor (Reading Mode) must not take focus from the Preview.
    if (page->editor->isVisible())
        page->editor->goToLine(line);
    PreviewWidget* preview = page->preview;
    if (!preview || !preview->isVisible())
        return;
    preview->scrollToSourceLine(line);
    if (!justOpened)
        return;
    const QMetaObject::Connection firstRender =
        connect(preview, &PreviewWidget::previewRendered, preview,
                [preview, line] { preview->scrollToSourceLine(line); }, Qt::SingleShotConnection);
    QTimer::singleShot(kFirstRenderMs, preview, [firstRender] { disconnect(firstRender); });
}

void MainWindow::addLinkActions(QMenu* menu, const QString& href, const QString& sourcePath)
{
    Target target = LinkNavigation::classify(href, sourcePath);
    if (target.kind == Target::Kind::Invalid)
        return;
    const bool local = target.kind == Target::Kind::Local;
    // A menu must open at once and must not contact a server, so a remote
    // target is offered unchecked; following it reports what is wrong.
    const bool remote = local && LinkNavigation::isRemote(target.path);
    const Found found = local && !remote ? LinkNavigation::probe(target, sourcePath) : Found::Missing;
    const bool file = found == Found::File || found == Found::NeedsConfirmation || remote;

    // The Preview's menu has no icons; the Editor's gives every entry one.
    const bool icons = menu->objectName() == QLatin1String("editorContextMenu");
    const auto add = [&](const QString& text, char16_t icon) {
        QAction* action = menu->addAction(text);
        if (icons)
            action->setIcon(IconHelper::materialMenuIcon(QChar(icon), palette().color(QPalette::Text)));
        return action;
    };

    if (target.kind != Target::Kind::Blocked) {
        connect(add(tr("Open Link"), 0xE157), &QAction::triggered, this,
                [this, href, sourcePath] { followLink(href, sourcePath); }, Qt::QueuedConnection);
    }
    if (file && !LinkNavigation::isProgram(target.path)) {
        connect(add(tr("Open with Default Application"), 0xE89E), &QAction::triggered, this,
                [this, href, sourcePath] { followLink(href, sourcePath, true); }, Qt::QueuedConnection);
    }
    const QString address = local ? QDir::toNativeSeparators(target.path) : href;
    connect(add(tr("Copy Link Address"), 0xE14D), &QAction::triggered, this,
            [address] { QApplication::clipboard()->setText(address); });
    // Not for a server that would have to be asked about first.
    if (local && target.foreignServer.isEmpty() && (file || found == Found::Directory)) {
        const bool directory = found == Found::Directory;
        connect(add(tr("Show in File Explorer"), 0xE2C8), &QAction::triggered, this,
                [path = target.path, directory] { WorkspaceFileOps::revealInExplorer(path, directory); });
    }
}
