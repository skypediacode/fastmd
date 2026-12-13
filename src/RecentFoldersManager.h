#pragma once

#include <QObject>
#include "RecentHistory.h"

class AlignedMenu;

// Owns the recently-opened-workspace-folders list and the "Recent Folders"
// submenu that displays it. Mirrors RecentFilesManager but for directories,
// with no Windows Jump List integration. MainWindow/WorkspacePanelController
// react to folderOpenRequested()/changed() to switch the workspace root and
// persist the list via QSettings.
class RecentFoldersManager : public QObject {
    Q_OBJECT
public:
    explicit RecentFoldersManager(AlignedMenu* menu, QObject* parent = nullptr);

    QStringList folders() const { return m_history->paths(); }
    void setFolders(const QStringList& paths, const QVariantMap& metadata = {}) {
        m_history->initialize(paths, metadata);
        rebuildMenu();
    }
    RecentHistory* history() const { return m_history; }
    void add(const QString& path);
    void clear() { m_history->clear(); }

    AlignedMenu* menu() const { return m_menu; }

signals:
    // Emitted when the user picks an entry from the menu.
    void folderOpenRequested(const QString& path);
    // Emitted whenever the list changes, so MainWindow can persist it.
    void changed();

private:
    void rebuildMenu();

    AlignedMenu* m_menu;
    RecentHistory* m_history;
};
