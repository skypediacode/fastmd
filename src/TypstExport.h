#pragma once

#include "HeaderFooter.h"

#include <QList>
#include <QMarginsF>
#include <QPair>
#include <QSizeF>
#include <QString>
#include <QStringList>

#include <atomic>

// Professional PDF export: Markdown -> bundled converter (Typst writer plus
// fastmd-typst.lua) -> one self-contained .typ (settings + template + body)
// -> the user's Typst compiler -> PDF. Report.pdf and Report.typ are written
// side by side, with Report.assets/ when images outside that folder are used.
// No widgets: shared by MainWindow and the tests.
namespace TypstExport {

// Bumped only when the shape of `fastmd-settings` changes incompatibly.
inline constexpr int TemplateInterface = 1;

// A Typst string literal ("..."), safe for any text.
QString stringLiteral(const QString& text);

// One header/footer slot as a Typst array of strings and page counters.
QString slotParts(const QString& slotTemplate, const HeaderFooterContext& context);

struct Settings {
    QSizeF pageSizeMm{210.0, 297.0}; // portrait width x height
    bool landscape = false;
    QMarginsF marginsMm{15.0, 18.0, 15.0, 18.0}; // left, top, right, bottom
    HeaderFooterOptions headerFooter;
    HeaderFooterContext context;
    QString title;
    QStringList authors;
    QStringList keywords;
    QString lang = QStringLiteral("en");
    QStringList missingFonts;
};

// `#let fastmd-settings = (...)`, the only interface between FastMD and a template.
QString settingsBlock(const Settings& settings);

// Front matter `lang`, else "vi" for Vietnamese text, else "en".
QString documentLanguage(const QString& markdown);

// Families the built-in template may ask for that Typst does not embed.
QStringList optionalTemplateFonts();

// Report.pdf -> Report.typ and Report.assets next to it.
struct OutputPaths {
    QString pdf;
    QString typ;
    QString assetsDir;
    QString assetsName;
};
OutputPaths outputPaths(const QString& pdfPath);

// Image references of the converter's Typst output, made valid for the .typ
// written to `outputDir`: images inside that folder keep a relative path,
// other local images are copied to the assets folder, and images Typst cannot
// read (remote, missing) become a visible placeholder. Embedded base64 data:
// images are written to the assets folder too.
struct ImageRewrite {
    QString publishBody;  // for <outputDir>/Report.typ
    QString compileBody;  // for a staging folder one level below outputDir
    QList<QPair<QString, QString>> copies;       // source path -> file name in the assets folder
    QList<QPair<QString, QByteArray>> generated; // file name in the assets folder -> contents
    QStringList warnings;
    bool needsAssets() const { return !copies.isEmpty() || !generated.isEmpty(); }
};
ImageRewrite rewriteImages(const QString& body, const QString& documentDir,
                           const QString& outputDir, const QString& assetsName);

QString assemble(const QString& settingsBlock, const QString& templateText, const QString& body);

// True when the text imports a package that Typst would download.
bool importsPackages(const QString& text);

QString builtInTemplatePath();
QString userTemplatePath();
// The user's template when it exists, otherwise the built-in one.
QString templatePath();
QString luaFilterPath();
// Creates `userPath` from `builtInPath` when it does not exist yet.
bool ensureUserTemplate(const QString& userPath, const QString& builtInPath, QString* error);
// Replaces `userPath` with `builtInPath`, keeping the old file as <name>.bak.
bool restoreUserTemplate(const QString& userPath, const QString& builtInPath, QString* error);

// Moves each (source, destination) pair into place. Existing destinations are
// moved into `backupDir` first and everything is put back if any move fails.
bool publish(const QList<QPair<QString, QString>>& moves, const QString& backupDir, QString* error);

struct Job {
    QString markdown;
    QString documentPath;
    QString pdfPath;
    QString compilerPath;
    QString templateText;
    Settings settings;
};

// The whole pipeline, on a worker thread. `warnings` collects problems that
// did not stop the export (images left out). `compilerMissing` is set when the
// compiler could not be started at all, so the caller can look for it again.
bool run(const Job& job, QString* error, QStringList* warnings, bool* compilerMissing = nullptr,
         const std::atomic_bool* cancel = nullptr);

}
