#pragma once

#include <QList>
#include <QString>
#include <QStringList>

// Registry of the document formats the bundled Weavon converter can write for
// File > Export As. It is a static, version-pinned table (re-verified against
// `weavon --list-output-formats` by ExportFormatsTest when Weavon is bumped),
// so nothing runs Weavon to discover formats. QtCore only.
namespace ExportFormats {

struct Format {
    QString id;               // stable key, also Weavon's writer name
    QString label;            // ExportManager::exportViaConverter() formatLabel
    QString displayName;      // untranslated, shown in the Save As filter list
    QString writer;           // -t value
    QStringList extensions;   // lowercase, no dot; the first is the default
    QStringList args;         // extra converter arguments
    const char* note = nullptr; // optional success note (translation source text)
};

const QList<Format>& all();
const Format* byId(const QString& id);

// Every format that writes `extension` (case-insensitive, with or without the
// leading dot), in registry order.
QList<const Format*> forExtension(const QString& extension);

// Extensions of formats that have their own File menu command; Other Formats
// refuses them with a pointer to that command instead of guessing.
bool isDedicatedElsewhere(const QString& extension);

struct Resolution {
    enum class Status {
        Ok,            // export `format` to `path`
        NeedFormat,    // no extension and no format selected
        Unsupported,   // extension belongs to no supported format
        Ambiguous,     // extension belongs to several formats (`candidates`)
        Conflict,      // extension names `extensionFormat`, `format` is selected
        Dedicated,     // extension has its own menu command (HTML, PDF)
    };
    Status status = Status::Unsupported;
    const Format* format = nullptr;           // the selected format when Ok/Conflict
    const Format* extensionFormat = nullptr;  // Conflict: the format the extension names
    QList<const Format*> candidates;          // Ambiguous
    QString extension;                        // as typed, without the dot
    QString path;                             // Ok: final path (extension appended if needed)
};

// Decides which format `path` is exported as. `selected` is the format picked
// in the dialog's filter list, or null for "All Files", where only the
// extension decides. Never falls back to a format the user did not ask for.
Resolution resolve(const QString& path, const Format* selected);

// Same conflict, settled by the user: keep the typed extension's format
// (path unchanged) or the selected format (its default extension appended).
Resolution resolveConflictAsExtension(const Resolution& conflict, const QString& path);
Resolution resolveConflictAsSelected(const Resolution& conflict, const QString& path);

// A user-facing sentence for a non-Ok resolution (untranslated source text is
// run through tr by the caller's context).
QString describeFailure(const Resolution& resolution);

} // namespace ExportFormats
