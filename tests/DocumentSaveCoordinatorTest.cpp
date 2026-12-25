#include "DocumentSaveCoordinator.h"
#include "FileChangeSuppressionTracker.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QTemporaryDir>

#include <atomic>
#include <cstdio>
#include <thread>

#include <aclapi.h>
#include <sddl.h>

namespace {

bool check(bool condition, const char* message)
{
    if (!condition)
        std::fprintf(stderr, "FAIL: %s\n", message);
    return condition;
}

QString permissions(const QString& path)
{
    PSECURITY_DESCRIPTOR descriptor = nullptr;
    LPWSTR text = nullptr;
    if (GetNamedSecurityInfoW(reinterpret_cast<LPCWSTR>(path.utf16()), SE_FILE_OBJECT, DACL_SECURITY_INFORMATION,
                              nullptr, nullptr, nullptr, nullptr, &descriptor) != ERROR_SUCCESS)
        return {};
    ConvertSecurityDescriptorToStringSecurityDescriptorW(descriptor, SDDL_REVISION_1, DACL_SECURITY_INFORMATION,
                                                         &text, nullptr);
    // AI only records which API wrote the list last.
    const QString result = QString::fromWCharArray(text).replace(QLatin1String("D:PAI"), QLatin1String("D:P"));
    LocalFree(text);
    LocalFree(descriptor);
    return result;
}

bool put(const QString& path, const QByteArray& bytes)
{
    const HANDLE file = CreateFileW(reinterpret_cast<LPCWSTR>(path.utf16()), GENERIC_WRITE, 0, nullptr,
                                    CREATE_ALWAYS, 0, nullptr);
    DWORD written = 0;
    const bool ok = file != INVALID_HANDLE_VALUE
        && WriteFile(file, bytes.constData(), DWORD(bytes.size()), &written, nullptr)
        && written == DWORD(bytes.size());
    CloseHandle(file);
    return ok;
}

QByteArray content(const QString& path)
{
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray("unreadable");
}

bool save(const QString& path, const QByteArray& bytes)
{
    const auto state = std::make_shared<DocumentSaveCoordinator::State>();
    return DocumentSaveCoordinator::writeLatest(path, bytes, state, DocumentSaveCoordinator::beginWrite(state))
        == DocumentSaveCoordinator::WriteResult::Success;
}

bool keepsFileProperties(const QTemporaryDir& dir)
{
    bool ok = true;
    QDir(dir.path()).mkpath(QStringLiteral("private"));
    const QString path = dir.filePath(QStringLiteral("private/diary.md"));
    const auto native = reinterpret_cast<LPCWSTR>(path.utf16());
    ok &= check(put(path, "old") && put(path + QStringLiteral(":note"), "stream"), "test files should be written");
    PSECURITY_DESCRIPTOR descriptor = nullptr;
    ConvertStringSecurityDescriptorToSecurityDescriptorW(L"D:P(A;;FA;;;WD)", SDDL_REVISION_1, &descriptor, nullptr);
    ok &= check(SetFileSecurityW(native, DACL_SECURITY_INFORMATION, descriptor), "permissions should be set");
    LocalFree(descriptor);
    SetFileAttributesW(native, FILE_ATTRIBUTE_HIDDEN);
    const QString before = permissions(path);

    ok &= check(save(path, "new text") && content(path) == "new text", "a protected file should be saved");
    ok &= check(before.contains(QLatin1String("D:P")) && permissions(path) == before, "saving must keep permissions");
    ok &= check(GetFileAttributesW(native) & FILE_ATTRIBUTE_HIDDEN, "saving must keep the hidden attribute");
    ok &= check(content(path + QStringLiteral(":note")) == "stream"
                    || GetFileAttributesW(reinterpret_cast<LPCWSTR>(QString(path + QStringLiteral(":note")).utf16()))
                        != INVALID_FILE_ATTRIBUTES,
                "saving must keep alternate data streams");

    // Another program holds it: the save fails and nothing changes.
    const HANDLE lock = CreateFileW(native, GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    ok &= check(!save(path, "lost") && content(path) == "new text", "a locked file must stay as it was");
    CloseHandle(lock);
    SetFileAttributesW(native, FILE_ATTRIBUTE_READONLY);
    ok &= check(!save(path, "lost") && content(path) == "new text", "a read-only file must stay as it was");
    SetFileAttributesW(native, FILE_ATTRIBUTE_NORMAL);

    // A link stays a link. Creating one may need rights this computer denies.
    const QString link = dir.filePath(QStringLiteral("private/link.md"));
    if (CreateSymbolicLinkW(reinterpret_cast<LPCWSTR>(link.utf16()), native,
                            SYMBOLIC_LINK_FLAG_ALLOW_UNPRIVILEGED_CREATE)) {
        ok &= check(save(link, "through link") && QFileInfo(link).isSymLink() && content(path) == "through link",
                    "saving through a link must keep the link");
        QFile::remove(link);
    } else {
        std::printf("skipped: symbolic links are not allowed here\n");
    }
    ok &= check(QDir(dir.filePath(QStringLiteral("private"))).entryList(QDir::Files | QDir::Hidden).size() == 1,
                "no temporary file may remain");
    return ok;
}

} // namespace

int main()
{
    QTemporaryDir dir;
    if (!check(dir.isValid(), "temporary directory should be available"))
        return 1;

    const QString path = dir.filePath(QStringLiteral("document.md"));
    const auto state = std::make_shared<DocumentSaveCoordinator::State>();
    const quint64 autoSaveTicket = DocumentSaveCoordinator::beginWrite(state);

    state->commitMutex.lock();
    std::atomic<DocumentSaveCoordinator::WriteResult> autoSaveResult{
        DocumentSaveCoordinator::WriteResult::Failed};
    std::thread autoSave([&]() {
        autoSaveResult.store(DocumentSaveCoordinator::writeLatestInBackground(
            path, QByteArrayLiteral("stale autosave"), state, autoSaveTicket));
    });

    const quint64 explicitSaveTicket = DocumentSaveCoordinator::beginWrite(state);
    state->commitMutex.unlock();
    autoSave.join();

    bool ok = true;
    ok &= check(autoSaveResult.load() == DocumentSaveCoordinator::WriteResult::Superseded,
                "an older autosave must not commit after a newer save begins");
    ok &= check(DocumentSaveCoordinator::writeLatest(
                    path, QByteArrayLiteral("explicit save"), state, explicitSaveTicket)
                    == DocumentSaveCoordinator::WriteResult::Success,
                "the newer explicit save should commit");

    QFile file(path);
    ok &= check(file.open(QIODevice::ReadOnly), "saved document should be readable");
    ok &= check(file.readAll() == QByteArrayLiteral("explicit save"),
                "the explicit save must be the final on-disk content");

    const QString discardedPath = dir.filePath(QStringLiteral("discarded.md"));
    const auto discardState = std::make_shared<DocumentSaveCoordinator::State>();
    const quint64 discardedTicket = DocumentSaveCoordinator::beginWrite(discardState);
    discardState->commitMutex.lock();
    std::atomic<DocumentSaveCoordinator::WriteResult> discardedResult{
        DocumentSaveCoordinator::WriteResult::Failed};
    std::thread discardedAutoSave([&] {
        discardedResult.store(DocumentSaveCoordinator::writeLatestInBackground(
            discardedPath, QByteArrayLiteral("discard me"), discardState, discardedTicket));
    });
    DocumentSaveCoordinator::invalidate(discardState);
    discardState->commitMutex.unlock();
    discardedAutoSave.join();
    ok &= check(discardedResult.load() == DocumentSaveCoordinator::WriteResult::Superseded,
                "discard must supersede an autosave waiting at the commit boundary");
    ok &= check(!QFileInfo::exists(discardedPath),
                "discarded autosave must not create the destination");

    ok &= keepsFileProperties(dir);

    FileChangeSuppressionTracker suppressions;
    suppressions.arm(QStringLiteral("old.md"), 10);
    suppressions.arm(QStringLiteral("old.md"), 11);
    suppressions.clear(QStringLiteral("old.md"), 10);
    ok &= check(suppressions.matches(QStringLiteral("old.md"), 11),
                "an older completion must not clear a newer watcher suppression");
    suppressions.clear(QStringLiteral("old.md"), 11);
    ok &= check(!suppressions.consume(QStringLiteral("old.md")),
                "Save As cleanup must remove the original path suppression");
    return ok ? 0 : 1;
}
