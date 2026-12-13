#pragma once

#include <QObject>
#include "RecentHistory.h"

class AlignedMenu;

// Owns the recently-opened-files list and the "Open Recent" submenu that
// displays it, including Windows Jump List integration. MainWindow owns the
// instance and reacts to fileOpenRequested()/changed() to open files and
// persist the list via QSettings.
class RecentFilesManager : public QObject {
    Q_OBJECT
public:
    explicit RecentFilesManager(AlignedMenu* menu, QObject* parent = nullptr);

    QStringList files() const { return m_history->paths(); }
    void setFiles(const QStringList& paths, const QVariantMap& metadata = {}) {
        m_history->initialize(paths, metadata);
        rebuildMenu();
    }
    RecentHistory* history() const { return m_history; }
    void add(const QString& path);
    void clear() { m_history->clear(); }
    void rename(const QString& oldPath, const QString& newPath) { m_history->rename(oldPath, newPath); }

    AlignedMenu* menu() const { return m_menu; }

signals:
    // Emitted when the user picks an entry from the menu.
    void fileOpenRequested(const QString& path);
    // Emitted whenever the list changes, so MainWindow can persist it.
    void changed();

private:
    void rebuildMenu();

    AlignedMenu* m_menu;
    RecentHistory* m_history;
};
