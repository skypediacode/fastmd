#pragma once

#include <QDir>
#include <QFileInfo>
#include <QSaveFile>
#include <QTemporaryFile>

#include <memory>

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

// QSaveFile for a document the user already has: the new content appears at
// once or not at all, and the file keeps its permissions, attributes and
// alternate data streams. QSaveFile alone leaves a new file with the folder's
// permissions, so a private document would become readable by others.
class ReplacementFile {
public:
    explicit ReplacementFile(const QString& path)
    {
        // As QSaveFile does: write to what a link points at.
        const QFileInfo info(path);
        const QString target = info.isSymLink() ? info.canonicalFilePath() : info.absoluteFilePath();
        // ReplaceFile() has no long path support here; QSaveFile does.
        if (QFileInfo(target).isFile() && target.size() < MAX_PATH - 16) {
            m_target = target;
            m_replacement = std::make_unique<QTemporaryFile>(target + QStringLiteral(".XXXXXX"));
        } else {
            m_plain = std::make_unique<QSaveFile>(path);
        }
    }

    bool write(const QByteArray& bytes)
    {
        if (m_plain)
            return m_plain->open(QIODevice::WriteOnly) && m_plain->write(bytes) == bytes.size();
        return QFileInfo(m_target).isWritable() && m_replacement->open()
            && m_replacement->write(bytes) == bytes.size() && m_replacement->flush();
    }

    // Without it, the destructor removes the temporary file.
    bool commit()
    {
        if (m_plain)
            return m_plain->commit();
        // close() would keep the handle, and Windows then refuses to move it.
        const QString replacement = m_replacement->fileName();
        m_replacement->setAutoRemove(false);
        m_replacement.reset();
        const std::wstring from = QDir::toNativeSeparators(replacement).toStdWString();
        const std::wstring to = QDir::toNativeSeparators(m_target).toStdWString();
        const HANDLE file = CreateFileW(from.c_str(), GENERIC_WRITE, FILE_SHARE_READ, nullptr,
                                        OPEN_EXISTING, 0, nullptr);
        if (file != INVALID_HANDLE_VALUE) {
            FlushFileBuffers(file);
            CloseHandle(file);
        }
        // Not every file system or network share can do the former.
        if (!ReplaceFileW(to.c_str(), from.c_str(), nullptr, REPLACEFILE_IGNORE_MERGE_ERRORS, nullptr, nullptr)
            && !MoveFileExW(from.c_str(), to.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
            // ReplaceFile() can fail after removing the old file.
            if (QFileInfo::exists(m_target))
                QFile::remove(replacement);
            return false;
        }
        return true;
    }

private:
    QString m_target;
    std::unique_ptr<QTemporaryFile> m_replacement;
    std::unique_ptr<QSaveFile> m_plain;
};
