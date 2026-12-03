#include "AppIdentity.h"

#include <QCoreApplication>
#include <QDir>

#ifdef Q_OS_WIN
#include <windows.h>
#include <appmodel.h>
#include <string>
#endif

namespace {

struct Identity {
    bool packaged = false;
    QString familyName;
};

const Identity& identity()
{
    static const Identity cached = [] {
        Identity result;
#ifdef Q_OS_WIN
        UINT32 length = 0;
        if (GetCurrentPackageFamilyName(&length, nullptr) == ERROR_INSUFFICIENT_BUFFER && length > 0) {
            std::wstring name(length, L'\0');
            if (GetCurrentPackageFamilyName(&length, name.data()) == ERROR_SUCCESS) {
                result.packaged = true;
                result.familyName = QString::fromWCharArray(name.c_str());
            }
        }
#endif
        return result;
    }();
    return cached;
}

QString packageLocalCache()
{
    static const QString cached = [] {
        const QString base = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation);
        if (base.isEmpty())
            return QString();
        const QString path = base + QStringLiteral("/Packages/") + identity().familyName
            + QStringLiteral("/LocalCache");
        return QDir(path).exists() ? path : QString();
    }();
    return cached;
}

}

namespace AppIdentity {

bool isPackaged()
{
    return identity().packaged;
}

QString instanceKey()
{
    // Both sides carry a suffix: the legacy unsuffixed name is still held by
    // older builds of either deployment, and neither should capture launches
    // meant for the other.
    static const QString key = QStringLiteral("FastMD.SingleInstance.v1.")
        + (identity().packaged ? identity().familyName : QStringLiteral("Unpackaged"));
    return key;
}

QString writableLocation(QStandardPaths::StandardLocation location)
{
    const bool redirected = location == QStandardPaths::AppDataLocation
        || location == QStandardPaths::AppLocalDataLocation;
    if (!redirected || !identity().packaged)
        return QStandardPaths::writableLocation(location);

    const QString cache = packageLocalCache();
    if (cache.isEmpty())
        return QStandardPaths::writableLocation(location);

    // The same folder MSIX itself redirects a first-time AppData write to, so a
    // Store install that never saw the portable build keeps its existing data.
    QString path = cache + (location == QStandardPaths::AppDataLocation
                                ? QStringLiteral("/Roaming") : QStringLiteral("/Local"));
    const QString organization = QCoreApplication::organizationName();
    const QString application = QCoreApplication::applicationName();
    if (!organization.isEmpty())
        path += QLatin1Char('/') + organization;
    if (!application.isEmpty())
        path += QLatin1Char('/') + application;
    return path;
}

}
