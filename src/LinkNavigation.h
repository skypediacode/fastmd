#pragma once

// The only authority on what a document link means, shared by the Preview, the
// HTML/SVG viewers and the Editor. Qt Core only, and nothing here opens or
// launches anything: MainWindow::followLink() acts on what these return.

#include <QString>
#include <QStringList>
#include <QUrl>

namespace LinkNavigation {

struct Target {
    enum class Kind {
        Invalid,      // not a destination at all, or a path unsafe to touch
        Blocked,      // a scheme FastMD refuses
        NeedsSource,  // relative, in a document that has no folder yet
        Web,          // http, https or mailto: url
        Anchor,       // fragment, in the source document
        Local,        // path, plus an optional fragment
    };
    Kind kind = Kind::Invalid;
    QUrl url;
    QString path;      // absolute, cleaned, '/' separators
    QString fragment;  // decoded, without '#'
    // The path read with its raw '#' as part of the name; empty without one.
    QString literalPath;
    // Set when the path leads to a server other than the source document's:
    // by classify() for a UNC path, by probe() for a local link to one.
    QString foreignServer;
};

// Pure: no filesystem access, so it is safe on hover. `href` is a destination
// as authored or as an HTML attribute carries it.
Target classify(const QString& href, const QString& sourcePath);

// What to show for a target: a native path, a URL or "#anchor".
QString describe(const Target& target);

enum class Found { Missing, File, Directory, NeedsConfirmation };

// Looks a Local target up on disk, settling path/literalPath. Can stall on a
// disconnected drive: call it off the UI thread unless isRemote() is false.
// Touching a foreign server sends the user's credentials there, so for any but
// `confirmedServer` it returns NeedsConfirmation, with foreignServer set, instead.
Found probe(Target& target, const QString& sourcePath, const QString& confirmedServer = {});
bool isRemote(const QString& path);

// Servers other than the document's own that rendering `html` as a local page,
// or converting its source, would contact for an image, style or other
// resource. Reads the text only; "//host/x" is a network share in such a page.
QStringList resourceServers(const QString& html, const QString& sourcePath);

// The 1-based page a "page=N" PDF fragment asks for: 0 when it names none, -1
// when the value is not a page number.
int pdfPage(const QString& fragment);

// Opening one of these runs code: executables, scripts, installers, shortcuts.
bool isProgram(const QString& path);

enum class FileAction { OpenInFastMD, OpenWithDefaultApplication, RevealInExplorer };
FileAction fileAction(const QString& path, bool nativelySupported, bool preferDefaultApplication);

} // namespace LinkNavigation
