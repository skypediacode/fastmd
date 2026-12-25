#include "TemporaryPages.h"

#include <QDateTime>
#include <QDir>
#include <QTemporaryFile>
#include <QTimeZone>

namespace TemporaryPages {

void removeOld()
{
    // The last two names were used up to version 3.10.3.
    const QFileInfoList pages = QDir(QDir::tempPath()).entryInfoList(
        { QStringLiteral("fastmd-page-*.html"), QStringLiteral("fastmd_preview.html"),
          QStringLiteral("fastmd_print_preview.html") }, QDir::Files);
    const QDateTime limit = QDateTime::currentDateTimeUtc().addDays(-1);
    for (const QFileInfo& page : pages) {
        if (page.lastModified(QTimeZone::UTC) < limit)
            QFile::remove(page.absoluteFilePath());
    }
}

QString write(const QString& html)
{
    removeOld();
    // Directly in the temporary folder: Windows may redirect a new folder there
    // into the Store package's private storage, where a browser cannot see it.
    QTemporaryFile file(QDir::tempPath() + QStringLiteral("/fastmd-page-XXXXXX.html"));
    if (!file.open())
        return {};
    const QByteArray data = html.toUtf8();
    if (file.write(data) != data.size() || !file.flush())
        return {};
    file.setAutoRemove(false);
    return file.fileName();
}

}
