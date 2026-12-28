#include "FileDropPlan.h"

#include "FastMDFileTypes.h"
#include "ImageFormats.h"
#include "ImportManager.h"
#include "SyntaxDefinitionResolver.h"

#include <QFileInfo>

namespace FileDrop {
namespace {

bool canImport(const QString& suffix)
{
    return ImportManager::handlesExtension(suffix) || !ImportManager::weavonReader(suffix).isEmpty();
}

bool canOpen(const QString& path, const QString& suffix)
{
#define FASTMD_MATCH(extension) if (suffix == QLatin1String(extension)) return true;
    FASTMD_WRITING_EXTENSIONS(FASTMD_MATCH)
#undef FASTMD_MATCH
    // PDF, HTML, SVG and images have viewers; every Weavon source format is
    // itself a text file.
    return suffix == QLatin1String("pdf") || suffix == QLatin1String("svg")
        || !ImportManager::weavonReader(suffix).isEmpty()
        || ImageFormats::isImageExtension(suffix)
        || SyntaxDefinitionResolver::hasEditableTextName(path);
}

QStringList without(const QStringList& all, const QStringList& used)
{
    QStringList rest;
    for (const QString& path : all)
        if (!used.contains(path))
            rest.append(path);
    return rest;
}

}

Plan plan(const QStringList& paths)
{
    QStringList folders;
    QStringList openable;
    QStringList importable;
    for (const QString& path : paths) {
        const QFileInfo info(path);
        if (info.isDir()) {
            folders.append(path);
            continue;
        }
        const QString suffix = info.suffix().toLower();
        if (canOpen(path, suffix))
            openable.append(path);
        if (canImport(suffix))
            importable.append(path);
    }

    Plan result;
    // There is one workspace root, so several folders have no predictable winner.
    result.tooManyFolders = folders.size() > 1;
    const bool folderOnly = folders.size() == 1 && openable.isEmpty();
    if (folders.size() == 1)
        openable.prepend(folders.first());

    if (!openable.isEmpty())
        result.zones.append({folderOnly ? Action::OpenFolder : Action::Open, openable,
                             without(paths, openable)});
    if (!importable.isEmpty())
        result.zones.append({Action::Import, importable, without(paths, importable)});
    if (result.zones.isEmpty())
        result.rejected = paths;
    return result;
}

}
