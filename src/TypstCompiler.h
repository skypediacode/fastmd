#pragma once

#include <QString>
#include <QStringList>

// Finds and validates the user's Typst compiler for Professional PDF export.
// Typst is never bundled: it is found on demand (never at startup) and the
// result is cached in settings. Everything here except cached()/store() is
// safe on a worker thread.
namespace TypstCompiler {

struct Info {
    QString path;
    QString version; // "0.15.1"
    bool isValid() const { return !path.isEmpty() && !version.isEmpty(); }
};

// The oldest Typst whose output from FastMD's template and converter compiles.
inline constexpr int MinimumMajor = 0;
inline constexpr int MinimumMinor = 15;
inline constexpr int MinimumPatch = 1;
QString minimumVersion();

// "typst 0.15.1 (8ace67d9)" -> "0.15.1"; empty when it is not Typst's banner.
QString parseVersion(const QString& versionOutput);
bool isSupportedVersion(const QString& version);

// Runs `<path> --version` (bounded). The version when it is a supported
// Typst, otherwise empty with `error` explaining why.
QString probe(const QString& path, QString* error = nullptr);

// Where Typst is looked for, in order: PATH (this process's and the current
// one in the registry, which a fresh install updates), WinGet's links and
// package folders, Cargo and Scoop. Only existing files are listed.
QStringList candidatePaths();

// `preferred` first (the cached or user-chosen path), then candidatePaths().
Info discover(const QString& preferred = QString());

// Settings: typst/compilerPath and typst/compilerVersion. GUI thread only.
Info cached();
void store(const Info& info);

// The command shown in the setup dialog and run by Install Typst.
inline constexpr const char* WingetCommand = "winget install typst";
QString wingetExecutable();

}
