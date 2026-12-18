#include "RecentFilesManager.h"
#include "AlignedMenu.h"
#include "AppIdentity.h"

#include <QAction>

#ifdef Q_OS_WIN
#include <windows.h>
#include <shlobj.h>
#include <shobjidl.h>
#include <QDir>
#include <string>
#endif

#include <QCoreApplication>
#include <QSettings>

RecentFilesManager::RecentFilesManager(AlignedMenu* menu, QObject* parent)
    : QObject(parent), m_menu(menu)
{
    static auto* history = [] {
        auto* sharedHistory = new RecentHistory(RecentHistory::DefaultLimit, QCoreApplication::instance());
        connect(sharedHistory, &RecentHistory::changed, sharedHistory, [sharedHistory] {
            QSettings settings;
            settings.setValue(QStringLiteral("recentFiles"), sharedHistory->paths());
            settings.setValue(QStringLiteral("recentFilesMetadata"), sharedHistory->metadata());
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

void RecentFilesManager::add(const QString& path)
{
    m_history->add(path);
#ifdef Q_OS_WIN
    // The taskbar Jump List (and the icon it renders) is keyed by the process'
    // AppUserModelID. It must match what main() decided:
    //   - Packaged (MSIX): the OS assigns the package AUMID, which already owns
    //     icon assets from the manifest. We must NOT override it with a custom
    //     string AppID here - doing so files the recent docs under an
    //     unregistered AUMID that has no icon, which is why the app icon shows
    //     up blank in the Jump List. Use SHARD_SHELLITEM so the shell attaches
    //     the entry to the running process' real (package) AUMID.
    //   - Unpackaged: main() pins an explicit "Skypedia.FastMD" AUMID (kept in
    //     sync with the shortcut), so we register under the same AppID.
    const bool isPackaged = AppIdentity::isPackaged();

    const std::wstring nativePath = QDir::toNativeSeparators(path).toStdWString();
    IShellItem* shellItem = nullptr;
    if (SUCCEEDED(SHCreateItemFromParsingName(
            nativePath.c_str(), nullptr, IID_PPV_ARGS(&shellItem)))) {
        if (isPackaged) {
            SHAddToRecentDocs(SHARD_SHELLITEM, shellItem);
        } else {
            SHARDAPPIDINFO recentInfo{};
            recentInfo.psi = shellItem;
            recentInfo.pszAppID = L"Skypedia.FastMD";
            SHAddToRecentDocs(SHARD_APPIDINFO, &recentInfo);
        }
        shellItem->Release();
    } else {
        SHAddToRecentDocs(SHARD_PATHW, reinterpret_cast<const void*>(nativePath.c_str()));
    }
#endif
}

void RecentFilesManager::rebuildMenu()
{
    m_menu->clear();
    const QStringList paths = m_history->paths();
    for (const QString& path : paths) {
        QAction* action = m_menu->addAction(path, this, [this, path] { emit fileOpenRequested(path); });
        action->setData(path);
    }
    if (paths.isEmpty())
        m_menu->addAction(tr("(empty)"))->setEnabled(false);
    if (m_history->hasUnpinned()) {
        m_menu->addSeparator();
        m_menu->addAction(tr("Clear Recent Files"), this, &RecentFilesManager::clear);
    }
}
