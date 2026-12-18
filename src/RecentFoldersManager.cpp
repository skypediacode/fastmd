#include "RecentFoldersManager.h"
#include "AlignedMenu.h"

#include <QAction>
#include <QCoreApplication>
#include <QSettings>

RecentFoldersManager::RecentFoldersManager(AlignedMenu* menu, QObject* parent)
    : QObject(parent), m_menu(menu)
{
    static auto* history = [] {
        auto* sharedHistory = new RecentHistory(RecentHistory::DefaultLimit, QCoreApplication::instance());
        connect(sharedHistory, &RecentHistory::changed, sharedHistory, [sharedHistory] {
            QSettings settings;
            settings.setValue(QStringLiteral("workspace/recentFolders"), sharedHistory->paths());
            settings.setValue(QStringLiteral("workspace/recentFoldersMetadata"), sharedHistory->metadata());
        });
        return sharedHistory;
    }();
    m_history = history;
    connect(m_history, &RecentHistory::changed, this, [this] {
        rebuildMenu();
        emit changed();
    });
    rebuildMenu();
}

void RecentFoldersManager::add(const QString& path)
{
    m_history->add(path);

}

void RecentFoldersManager::rebuildMenu()
{
    m_menu->clear();
    const QStringList paths = m_history->paths();
    for (const QString& path : paths) {
        QAction* action = m_menu->addAction(path, this, [this, path] { emit folderOpenRequested(path); });
        action->setData(path);
    }
    if (paths.isEmpty())
        m_menu->addAction(tr("(empty)"))->setEnabled(false);
    if (m_history->hasUnpinned()) {
        m_menu->addSeparator();
        m_menu->addAction(tr("Clear Recent Folders"), this, &RecentFoldersManager::clear);
    }
}
