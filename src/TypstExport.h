#pragma once

#include "HeaderFooter.h"
#include "TypstFonts.h"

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

// The text of a Typst string literal, given without its quotes.
QString unescapeString(QStringView literal);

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
    // The resolved Font profile written as `fonts`; TemplateDefined writes
    // `fonts: none` so the template uses its own defaults.
    TypstFonts::Profile fontProfile = TypstFonts::Profile::TemplateDefined;
    bool fontCompatibility = false; // Typst Built-in's Libertinus Serif variant
    // Kept for templates made before font profiles, which skip these.
    QStringList missingFonts;
};

// `#let fastmd-settings = (...)`, the only interface between FastMD and a template.
QString settingsBlock(const Settings& settings);

// `fonts: (...)` for a concrete profile: each role lists the profile's family,
// for text roles its math font, then the embedded fallback family. `none`
// for anything else.
QString fontsEntry(TypstFonts::Profile profile, bool compatibility = false);

// Front matter `lang`, else "vi" for Vietnamese text, else "en".
QString documentLanguage(const QString& markdown);

// Families templates from before font profiles ask for; reported in
// `missing-fonts` when Typst does not see them.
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
// read become a visible placeholder. Downloaded and embedded images belong
// in the assets folder, as do files in `temporaryDir`.
struct ImageRewrite {
    QString publishBody;  // for <outputDir>/Report.typ
    QString compileBody;  // for a staging folder one level below outputDir
    QList<QPair<QString, QString>> copies;       // source path -> file name in the assets folder
    QList<QPair<QString, QByteArray>> generated; // file name in the assets folder -> contents
    QStringList warnings;
    bool needsAssets() const { return !copies.isEmpty() || !generated.isEmpty(); }
};
ImageRewrite rewriteImages(const QString& body, const QString& documentDir,
                           const QString& outputDir, const QString& assetsName,
                           const QString& temporaryDir = {}, const std::atomic_bool* cancel = nullptr);

QString assemble(const QString& settingsBlock, const QString& templateText, const QString& body);

// True when the text imports a package that Typst would download.
bool importsPackages(const QString& text);

QString builtInTemplatePath();
QString userTemplatePath();
// True when the text is one of FastMD's own built-in templates, this
// version's or an earlier one (line endings ignored).
bool isBuiltInTemplateText(const QByteArray& text, const QByteArray& currentBuiltIn);
// True when `userPath` exists and holds something other than a built-in
// template: a copy nobody edited is not a custom template.
bool isCustomTemplate(const QString& userPath, const QString& builtInPath);
// The user's template when it is custom, otherwise the built-in one.
QString templatePath();
QString luaFilterPath();
// Creates `userPath` from `builtInPath` when it does not exist yet, or
// brings an unedited copy of an earlier built-in template up to date.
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
    // The Font profile preference; run() resolves it into settings.fontProfile.
    TypstFonts::Profile fontProfile = TypstFonts::Profile::Automatic;
    // FastMD's bundled fonts, passed to Typst with --font-path.
    QString fontDir = TypstFonts::bundledFontDir();
};

// Resolves job.fontProfile against the families job.compilerPath sees and
// fills job.settings.fontProfile and missingFonts. TemplateDefined runs no
// discovery. `note` explains an explicit profile that could not be used.
bool resolveFonts(Job& job, QString* error, QString* note, bool* compilerMissing = nullptr,
                  const std::atomic_bool* cancel = nullptr);

// The whole pipeline, on a worker thread. `warnings` collects problems that
// did not stop the export (images left out, a Font profile replaced).
// `compilerMissing` is set when the compiler could not be started at all, so
// the caller can look for it again.
bool run(const Job& job, QString* error, QStringList* warnings, bool* compilerMissing = nullptr,
         const std::atomic_bool* cancel = nullptr);

}
