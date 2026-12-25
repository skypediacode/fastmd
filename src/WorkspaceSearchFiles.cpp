#include "WorkspaceSearchFiles.h"

#include "MainWindowTextIO.h"
#include "ReplacementFile.h"

#include <QFile>
#include <QFileInfo>

namespace WorkspaceSearchFiles {

bool load(const QString& path, LoadedText* out, qint64 maxBytes)
{
    const QFileInfo info(path);
    if (!info.isFile() || info.size() > maxBytes)
        return false;

    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return false;
    const QByteArray raw = file.readAll();
    if (file.error() != QFile::NoError)
        return false;

    QString text;
    TextEncoding encoding = TextEncoding::Utf8;
    if (!decodeExactText(raw, &text, &encoding))
        return false;

    if (out) {
        out->encoding = encoding;
        out->lineEnding = detectLineEnding(text);
        out->text = normalizeLoadedText(std::move(text));
    }
    return true;
}

bool save(const QString& path, const LoadedText& file)
{
    if (!textFitsEncoding(file.text, file.encoding))
        return false;
    ReplacementFile target(path);
    return target.write(encodeWithLineEnding(file.text, file.lineEnding, file.encoding)) && target.commit();
}

}  // namespace WorkspaceSearchFiles
