// Professional PDF (Typst): compiler discovery and cache, the settings
// dictionary, image rewriting, publication with rollback, template handling,
// and real compiles of the md2pdf regression cases when a Typst compiler is
// installed. Without one the compile cases are reported as skipped.
//
// FASTMD_TYPST_TEST_KEEP=<folder> keeps the exported samples there for visual
// inspection.

#include "ExportManager.h"
#include "ConverterProcess.h"
#include "HeaderFooter.h"
#include "PdfExportHost.h"
#include "TypstCompiler.h"
#include "TypstExport.h"

#include <QBuffer>
#include <QCoreApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QImage>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QPainter>
#include <QProcess>
#include <QRegularExpression>
#include <QSet>
#include <QSettings>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTemporaryDir>

#include <cstdio>
#include <tuple>
#include <utility>

#ifdef Q_OS_WIN
#include <qt_windows.h>
#endif

namespace {

int checks = 0;
int failures = 0;
int skipped = 0;

void check(bool ok, const char* expression, int line)
{
    ++checks;
    if (!ok) {
        ++failures;
        std::printf("FAIL line %d: %s\n", line, expression);
    }
}
#define CHECK(x) check((x), #x, __LINE__)

QString readText(const QString& path)
{
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? QString::fromUtf8(file.readAll()) : QString();
}

bool writeText(const QString& path, const QString& text)
{
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile file(path);
    const QByteArray bytes = text.toUtf8();
    return file.open(QIODevice::WriteOnly) && file.write(bytes) == bytes.size();
}

bool writePng(const QString& path, const QColor& color, int width = 160, int height = 90)
{
    QDir().mkpath(QFileInfo(path).absolutePath());
    QImage image(width, height, QImage::Format_RGB32);
    image.fill(color);
    QPainter painter(&image);
    painter.setPen(Qt::white);
    painter.drawEllipse(QRect(width / 2 - 20, height / 2 - 20, 40, 40));
    painter.end();
    return image.save(path);
}

struct RunResult {
    int exitCode = -1;
    QString out;
    QString err;
};

RunResult runProcess(const QString& program, const QStringList& args, const QString& workingDir = {})
{
    QProcess process;
    if (!workingDir.isEmpty())
        process.setWorkingDirectory(workingDir);
    process.start(program, args);
    RunResult result;
    if (!process.waitForStarted(10000))
        return result;
    process.closeWriteChannel();
    if (!process.waitForFinished(180000)) {
        process.kill();
        process.waitForFinished(2000);
        return result;
    }
    result.exitCode = process.exitStatus() == QProcess::NormalExit ? process.exitCode() : -1;
    result.out = QString::fromUtf8(process.readAllStandardOutput());
    result.err = QString::fromUtf8(process.readAllStandardError());
    return result;
}

QString builtInTemplate()
{
    return readText(TypstExport::builtInTemplatePath());
}

TypstExport::Settings defaultSettings()
{
    TypstExport::Settings settings;
    settings.context = HeaderFooter::makeContext(QStringLiteral("Report.md"), QString(),
                                                 QDateTime(QDate(2026, 12, 19), QTime(9, 30)));
    settings.title = settings.context.title;
    return settings;
}

QString typstBody(const QString& markdown)
{
    QString body;
    QString error;
    const bool ok = ExportManager::markdownToTypstBody(markdown, TypstExport::luaFilterPath(), &body, &error);
    if (!ok)
        std::printf("  converter: %s\n", qPrintable(error));
    return body;
}

// ---------------------------------------------------------------------------

// Needs the bundled converter only, not a Typst compiler. Same values as the
// HTML cases in MarkdownCompatibilityTest.
void imageSizes()
{
    const auto body = [](const char* attributes) {
        return typstBody(QStringLiteral("![](a.png)") + QString::fromLatin1(attributes));
    };
    const std::pair<const char*, const char*> sized[] = {
        { "{width=45%}", "width: 45.0%" }, { "{width=\"45%\"}", "width: 45.0%" },
        { "{width=300px}", "width: 3.125in" }, { "{width=300}", "width: 3.125in" },
        { "{height=200px}", "height: 2.08333in" }, { "{width=8cm}", "width: 8cm" },
        { "{width=80mm}", "width: 80mm" }, { "{width=3in}", "width: 3in" },
        { "{width=3inch}", "width: 3in" }, { "{width=72pt}", "width: 72pt" },
    };
    for (const auto& [attributes, argument] : sized) {
        const QString typ = body(attributes);
        CHECK(typ.contains(QStringLiteral("image(\"a.png\", %1)").arg(QLatin1String(argument))));
        CHECK(!typ.contains(u'{'));
    }
    const QString both = body("{width=300px height=200px}");
    CHECK(both.contains(QStringLiteral("width: 3.125in")) && both.contains(QStringLiteral("height: 2.08333in")));
    CHECK(body("{height=50%}").contains(QStringLiteral("image(\"a.png\")")));
    for (const char* invalid : { "{width=abc}", "{width=0}", "{width=2em}", "{width=\"45 %\"}",
                                 "{width=300 height=x}" }) {
        const QString typ = body(invalid);
        CHECK(typ.contains(QStringLiteral("image(\"a.png\")")) && typ.contains(QStringLiteral("){")));
    }
}

void versionParsing()
{
    CHECK(TypstCompiler::parseVersion(QStringLiteral("typst 0.15.1 (8ace67d9)")) == QStringLiteral("0.15.1"));
    CHECK(TypstCompiler::parseVersion(QStringLiteral("Typst 0.13.0\n")) == QStringLiteral("0.13.0"));
    CHECK(TypstCompiler::parseVersion(QStringLiteral("  typst 1.2.3")) == QStringLiteral("1.2.3"));
    CHECK(TypstCompiler::parseVersion(QStringLiteral("pandoc 3.1.1")).isEmpty());
    CHECK(TypstCompiler::parseVersion(QStringLiteral("typst version 0.15")).isEmpty());
    CHECK(TypstCompiler::parseVersion(QString()).isEmpty());
    CHECK(!TypstCompiler::isSupportedVersion(QStringLiteral("0.12.0")));
    CHECK(!TypstCompiler::isSupportedVersion(QStringLiteral("0.12.9")));
    CHECK(!TypstCompiler::isSupportedVersion(QStringLiteral("0.13.0")));
    CHECK(!TypstCompiler::isSupportedVersion(QStringLiteral("0.14.2")));
    CHECK(!TypstCompiler::isSupportedVersion(QStringLiteral("0.15.0")));
    CHECK(TypstCompiler::isSupportedVersion(QStringLiteral("0.15.1")));
    CHECK(TypstCompiler::isSupportedVersion(QStringLiteral("0.16.0")));
    CHECK(TypstCompiler::isSupportedVersion(QStringLiteral("0.15.1")));
    CHECK(TypstCompiler::isSupportedVersion(QStringLiteral("1.0.0")));
    CHECK(!TypstCompiler::isSupportedVersion(QStringLiteral("0.13")));
    CHECK(!TypstCompiler::isSupportedVersion(QStringLiteral("x.y.z")));
    CHECK(TypstCompiler::minimumVersion() == QStringLiteral("0.15.1"));
}

void discoveryAndCache(const QTemporaryDir& scratch)
{
    // A program that is not Typst, renamed typst.exe and put first on PATH.
    const QString fakeDir = scratch.filePath(QStringLiteral("fake-bin"));
    QDir().mkpath(fakeDir);
    const QString fake = fakeDir + QStringLiteral("/typst.exe");
    QFile::copy(QStringLiteral("C:/Windows/System32/where.exe"), fake);
    CHECK(QFileInfo(fake).isFile());

    QString error;
    CHECK(TypstCompiler::probe(fake, &error).isEmpty());
    CHECK(!error.isEmpty());
    error.clear();
    CHECK(TypstCompiler::probe(scratch.filePath(QStringLiteral("missing/typst.exe")), &error).isEmpty());
    CHECK(!error.isEmpty());

    const QByteArray oldPath = qgetenv("PATH");
    qputenv("PATH", QDir::toNativeSeparators(fakeDir).toLocal8Bit() + ';' + oldPath);
    const QStringList candidates = TypstCompiler::candidatePaths();
    CHECK(!candidates.isEmpty() && QFileInfo(candidates.first()) == QFileInfo(fake));
    // Listed once even though PATH and the registry may both name a folder.
    QSet<QString> unique;
    for (const QString& path : candidates)
        unique.insert(path.toCaseFolded());
    CHECK(unique.size() == candidates.size());

    // The fake is skipped; a real Typst elsewhere (if any) is found instead.
    const TypstCompiler::Info found = TypstCompiler::discover(fake);
    CHECK(found.path.compare(fake, Qt::CaseInsensitive) != 0);
    if (found.isValid())
        CHECK(TypstCompiler::isSupportedVersion(found.version));
    qputenv("PATH", oldPath);

    // Cache: written and read back, cleared by an invalid Info.
    TypstCompiler::store({ QStringLiteral("C:/Tools/typst.exe"), QStringLiteral("0.15.1") });
    CHECK(TypstCompiler::cached().path == QStringLiteral("C:/Tools/typst.exe"));
    CHECK(TypstCompiler::cached().version == QStringLiteral("0.15.1"));
    TypstCompiler::store({});
    CHECK(!TypstCompiler::cached().isValid());
    CHECK(!QSettings().contains(QStringLiteral("typst/compilerPath")));

    // No WinGet: neither on PATH nor as the WindowsApps alias.
    const QByteArray oldLocal = qgetenv("LOCALAPPDATA");
    qputenv("PATH", QDir::toNativeSeparators(fakeDir).toLocal8Bit());
    qputenv("LOCALAPPDATA", QDir::toNativeSeparators(scratch.path()).toLocal8Bit());
    CHECK(TypstCompiler::wingetExecutable().isEmpty());
    qputenv("PATH", oldPath);
    qputenv("LOCALAPPDATA", oldLocal);
}

void settingsDictionary()
{
    CHECK(TypstExport::stringLiteral(QStringLiteral("plain")) == QStringLiteral("\"plain\""));
    CHECK(TypstExport::stringLiteral(QStringLiteral("a\"b\\c")) == QStringLiteral("\"a\\\"b\\\\c\""));
    CHECK(TypstExport::stringLiteral(QStringLiteral("#set $x$ *b* _i_ [c] <l> @r"))
          == QStringLiteral("\"#set $x$ *b* _i_ [c] <l> @r\""));
    CHECK(TypstExport::stringLiteral(QStringLiteral("line\nnext\ttab")) == QStringLiteral("\"line\\nnext\\ttab\""));
    CHECK(TypstExport::stringLiteral(QString(QChar(0x01))) == QStringLiteral("\"\\u{1}\""));
    CHECK(TypstExport::stringLiteral(QStringLiteral("Đề cương ôn tập ✓")) == QStringLiteral("\"Đề cương ôn tập ✓\""));

    const HeaderFooterContext context = HeaderFooter::makeContext(
        QStringLiteral("Bài \"1\".md"), QString(), QDateTime(QDate(2026, 12, 19), QTime(9, 30)));
    CHECK(TypstExport::slotParts(QString(), context) == QStringLiteral("()"));
    CHECK(TypstExport::slotParts(QStringLiteral("Page {page} of {pages}"), context)
          == QStringLiteral("(\"Page \", (counter: \"page\"), \" of \", (counter: \"pages\"))"));
    CHECK(TypstExport::slotParts(QStringLiteral("{{file}} {file}"), context)
          == QStringLiteral("(\"{file} Bài \\\"1\\\".md\",)"));
    CHECK(TypstExport::slotParts(QStringLiteral("{page}"), context) == QStringLiteral("((counter: \"page\"),)"));
    CHECK(TypstExport::slotParts(QStringLiteral("{unknown}"), context) == QStringLiteral("(\"{unknown}\",)"));

    TypstExport::Settings settings = defaultSettings();
    QString block = TypstExport::settingsBlock(settings);
    CHECK(block.contains(QStringLiteral("interface: 1,")));
    CHECK(block.contains(QStringLiteral("width: 210.00mm,")));
    CHECK(block.contains(QStringLiteral("height: 297.00mm,")));
    CHECK(block.contains(QStringLiteral("landscape: false,")));
    CHECK(block.contains(QStringLiteral("margin: (left: 15.00mm, top: 18.00mm, right: 15.00mm, bottom: 18.00mm),")));
    CHECK(block.contains(QStringLiteral("header: none,")));
    CHECK(block.contains(QStringLiteral("footer: none,")));
    CHECK(block.contains(QStringLiteral("title: \"Report\",")));
    CHECK(block.contains(QStringLiteral("author: (),")));
    CHECK(block.contains(QStringLiteral("lang: \"en\",")));
    CHECK(block.contains(QStringLiteral("fonts: none,")));
    CHECK(block.contains(QStringLiteral("missing-fonts: (),")));

    // Each role: the profile's family (text roles then its math font, for
    // symbols), then the Typst Built-in one.
    settings.fontProfile = TypstFonts::Profile::Academic;
    block = TypstExport::settingsBlock(settings);
    CHECK(block.contains(QStringLiteral("profile: \"academic\",")));
    CHECK(block.contains(QStringLiteral("serif: (\"STIX Two Text\", \"STIX Two Math\", \"Libertinus Serif\"),")));
    CHECK(block.contains(QStringLiteral("sans: (\"SourceSans3VF\", \"STIX Two Math\", \"Libertinus Serif\"),")));
    CHECK(block.contains(QStringLiteral("mono: (\"DejaVu Sans Mono\",),")));
    CHECK(block.contains(QStringLiteral("math: (\"STIX Two Math\", \"New Computer Modern Math\"),")));
    CHECK(block.contains(QStringLiteral("body: \"serif\",")) && block.contains(QStringLiteral("heading: \"serif\",")));
    const QString windows = TypstExport::fontsEntry(TypstFonts::Profile::WindowsNative);
    CHECK(windows.contains(QStringLiteral("serif: (\"Cambria\", \"Cambria Math\", \"Libertinus Serif\"),")));
    CHECK(windows.contains(QStringLiteral("sans: (\"Calibri\", \"Cambria Math\", \"Libertinus Serif\"),")));
    CHECK(windows.contains(QStringLiteral("mono: (\"Consolas\", \"DejaVu Sans Mono\"),")));
    CHECK(windows.contains(QStringLiteral("math: (\"Cambria Math\", \"New Computer Modern Math\"),")));
    const QString modern = TypstExport::fontsEntry(TypstFonts::Profile::Modern);
    CHECK(modern.contains(QStringLiteral("sans: (\"Segoe UI\", \"Cambria Math\", \"Libertinus Serif\"),")));
    CHECK(modern.contains(QStringLiteral("body: \"sans\",")) && modern.contains(QStringLiteral("heading: \"sans\",")));
    const QString builtIn = TypstExport::fontsEntry(TypstFonts::Profile::TypstBuiltIn);
    CHECK(builtIn.contains(QStringLiteral("profile: \"typst-built-in\",")));
    CHECK(builtIn.contains(QStringLiteral(
        "serif: (\"New Computer Modern\", \"New Computer Modern Math\", \"Libertinus Serif\"),")));
    CHECK(builtIn.contains(QStringLiteral(
        "sans: (\"New Computer Modern\", \"New Computer Modern Math\", \"Libertinus Serif\"),")));
    CHECK(builtIn.contains(QStringLiteral("mono: (\"DejaVu Sans Mono\",),")));
    CHECK(builtIn.contains(QStringLiteral("math: (\"New Computer Modern Math\",),")));
    CHECK(builtIn.contains(QStringLiteral("body: \"serif\",")) && builtIn.contains(QStringLiteral("heading: \"serif\",")));
    // The predefined variant for a Typst without New Computer Modern.
    const QString compat = TypstExport::fontsEntry(TypstFonts::Profile::TypstBuiltIn, true);
    CHECK(compat.contains(QStringLiteral("profile: \"typst-built-in\",")));
    CHECK(compat.contains(QStringLiteral("serif: (\"Libertinus Serif\", \"New Computer Modern Math\"),")));
    CHECK(compat.contains(QStringLiteral("sans: (\"Libertinus Serif\", \"New Computer Modern Math\"),")));
    CHECK(compat.contains(QStringLiteral("math: (\"New Computer Modern Math\",),")));
    CHECK(!compat.contains(QStringLiteral("\"New Computer Modern\"")));
    // Only Typst Built-in has a variant.
    CHECK(TypstExport::fontsEntry(TypstFonts::Profile::Academic, true)
          == TypstExport::fontsEntry(TypstFonts::Profile::Academic));
    settings.fontProfile = TypstFonts::Profile::TypstBuiltIn;
    settings.fontCompatibility = true;
    CHECK(TypstExport::settingsBlock(settings).contains(QStringLiteral("serif: (\"Libertinus Serif\", \"New Computer Modern Math\"),")));
    settings.fontCompatibility = false;
    CHECK(TypstExport::fontsEntry(TypstFonts::Profile::Automatic) == QStringLiteral("none"));
    CHECK(TypstExport::fontsEntry(TypstFonts::Profile::TemplateDefined) == QStringLiteral("none"));
    settings.fontProfile = TypstFonts::Profile::TemplateDefined;

    settings.pageSizeMm = QSizeF(215.9, 279.4);
    settings.landscape = true;
    settings.marginsMm = QMarginsF(10, 12.5, 20, 25);
    settings.headerFooter.headerEnabled = true; // every slot empty: no band
    settings.headerFooter.footerEnabled = true;
    settings.headerFooter.footer[HeaderFooterOptions::Center] = QStringLiteral("{page} / {pages}");
    settings.title.clear();
    settings.authors = { QStringLiteral("Nguyễn \"A\"") };
    settings.keywords = { QStringLiteral("math"), QStringLiteral("review") };
    settings.lang = QStringLiteral("vi");
    settings.missingFonts = { QStringLiteral("STIX Two Text") };
    block = TypstExport::settingsBlock(settings);
    CHECK(block.contains(QStringLiteral("width: 215.90mm,")));
    CHECK(block.contains(QStringLiteral("height: 279.40mm,")));
    CHECK(block.contains(QStringLiteral("landscape: true,")));
    CHECK(block.contains(QStringLiteral("margin: (left: 10.00mm, top: 12.50mm, right: 20.00mm, bottom: 25.00mm),")));
    CHECK(block.contains(QStringLiteral("header: none,")));
    CHECK(block.contains(QStringLiteral(
        "footer: (left: (), center: ((counter: \"page\"), \" / \", (counter: \"pages\")), right: ()),")));
    CHECK(block.contains(QStringLiteral("title: none,")));
    CHECK(block.contains(QStringLiteral("author: (\"Nguyễn \\\"A\\\"\",),")));
    CHECK(block.contains(QStringLiteral("keywords: (\"math\", \"review\"),")));
    CHECK(block.contains(QStringLiteral("lang: \"vi\",")));
    CHECK(block.contains(QStringLiteral("missing-fonts: (\"STIX Two Text\",),")));

    settings.headerFooter.header[HeaderFooterOptions::Left] = QStringLiteral("{file}");
    settings.headerFooter.footer[HeaderFooterOptions::Center] = QStringLiteral("   ");
    block = TypstExport::settingsBlock(settings);
    CHECK(block.contains(QStringLiteral("header: (left:")));
    CHECK(block.contains(QStringLiteral("footer: none,")));

    settings.lang = QStringLiteral("en-US; drop");
    CHECK(TypstExport::settingsBlock(settings).contains(QStringLiteral("lang: \"en\",")));

    CHECK(TypstExport::documentLanguage(QStringLiteral("---\nlang: fr\n---\nBonjour")) == QStringLiteral("fr"));
    CHECK(TypstExport::documentLanguage(QStringLiteral("---\ntitle: x\nlang: \"en-US\"\n---\nĐây là bài học."))
          == QStringLiteral("en"));
    CHECK(TypstExport::documentLanguage(QStringLiteral("# Ôn tập\n\nTìm tất cả các giá trị của tham số."))
          == QStringLiteral("vi"));
    CHECK(TypstExport::documentLanguage(QStringLiteral("# Review\n\nFind every value of the parameter."))
          == QStringLiteral("en"));
    CHECK(TypstExport::documentLanguage(QStringLiteral("Café crème")) == QStringLiteral("en"));
}

QSet<QString> familySet(std::initializer_list<const char*> names)
{
    QSet<QString> out;
    for (const char* name : names)
        out.insert(QString::fromLatin1(name).toCaseFolded());
    return out;
}

void fontProfiles()
{
    using TypstFonts::Profile;
    // Persisted by name; anything unknown is Automatic.
    for (const Profile profile : TypstFonts::Choices)
        CHECK(TypstFonts::fromKey(TypstFonts::key(profile)) == profile);
    CHECK(TypstFonts::fromKey(QString()) == Profile::Automatic);
    CHECK(TypstFonts::fromKey(QStringLiteral("3")) == Profile::Automatic);
    CHECK(TypstFonts::key(Profile::WindowsNative) == QStringLiteral("windows-native"));
    CHECK(TypstFonts::key(Profile::TemplateDefined) == QStringLiteral("template-defined"));
    QStringList names;
    for (const Profile profile : TypstFonts::Choices)
        names << TypstFonts::displayName(profile);
    CHECK(names == QStringList({ QStringLiteral("Automatic (Recommended)"), QStringLiteral("Academic"),
                                 QStringLiteral("Windows Native"), QStringLiteral("Modern"),
                                 QStringLiteral("Typst Built-in"), QStringLiteral("Template-defined") }));

    // Dropdown tooltips come from the same family table the export uses.
    CHECK(TypstFonts::description(Profile::Automatic)
          == QString::fromUtf8("Automatically selects the first available profile:\n"
                               "Academic \u2192 Windows Native \u2192 Typst Built-in\n\n"
                               "Modern is available through manual selection only."));
    CHECK(TypstFonts::description(Profile::Academic)
          == QStringLiteral("Professional scientific and academic typography.\n\n"
                            "Serif: STIX Two Text\nSans-serif: SourceSans3VF\n"
                            "Monospace: DejaVu Sans Mono\nMath: STIX Two Math"));
    CHECK(TypstFonts::description(Profile::WindowsNative)
          == QStringLiteral("Familiar Windows document typography.\n\n"
                            "Serif: Cambria\nSans-serif: Calibri\nMonospace: Consolas\nMath: Cambria Math"));
    CHECK(TypstFonts::description(Profile::Modern)
          == QStringLiteral("Contemporary sans-serif typography.\n\n"
                            "Serif: Cambria\nSans-serif: Segoe UI\nMonospace: Consolas\nMath: Cambria Math"));
    CHECK(TypstFonts::description(Profile::TypstBuiltIn)
          == QStringLiteral("LaTeX-style typography using Typst's embedded fonts.\n\n"
                            "Text: New Computer Modern\nMonospace: DejaVu Sans Mono\n"
                            "Math: New Computer Modern Math\n\n"
                            "Uses Libertinus Serif for text when New Computer Modern\n"
                            "is unavailable in older Typst versions."));
    CHECK(TypstFonts::description(Profile::TemplateDefined)
          == QStringLiteral("Uses the typography defined by the Typst template.\n\n"
                            "Application-managed font profiles are bypassed."));
    for (const Profile profile : TypstFonts::Choices) {
        const TypstFonts::Families f = TypstFonts::families(profile);
        const QString tip = TypstFonts::description(profile);
        for (const QString& family : { f.serif, f.sans, f.mono, f.math })
            CHECK(tip.contains(family));
    }

    // Settings: Automatic by default and after the key is removed (Restore Defaults).
    const QString key = QString::fromLatin1(TypstFonts::SettingsKey);
    CHECK(key == QStringLiteral("typst/fontProfile"));
    CHECK(TypstFonts::stored() == Profile::Automatic);
    TypstFonts::store(Profile::Modern);
    CHECK(QSettings().value(key).toString() == QStringLiteral("modern"));
    CHECK(TypstFonts::stored() == Profile::Modern);
    TypstFonts::store(Profile::TemplateDefined);
    CHECK(TypstFonts::stored() == Profile::TemplateDefined);
    QSettings().clear();
    CHECK(TypstFonts::stored() == Profile::Automatic);
    TypstFonts::store(Profile::Automatic);
    CHECK(!QSettings().contains(key));

    CHECK(TypstFonts::requiredFamilies(Profile::Academic)
          == QStringList({ QStringLiteral("STIX Two Text"), QStringLiteral("SourceSans3VF"),
                           QStringLiteral("DejaVu Sans Mono"), QStringLiteral("STIX Two Math") }));
    CHECK(TypstFonts::requiredFamilies(Profile::TypstBuiltIn)
          == QStringList({ QStringLiteral("New Computer Modern"), QStringLiteral("DejaVu Sans Mono"),
                           QStringLiteral("New Computer Modern Math") }));
    CHECK(TypstFonts::requiredFamilies(Profile::TypstBuiltIn, true)
          == QStringList({ QStringLiteral("Libertinus Serif"), QStringLiteral("DejaVu Sans Mono"),
                           QStringLiteral("New Computer Modern Math") }));
    CHECK(TypstFonts::requiredFamilies(Profile::Academic, true) == TypstFonts::requiredFamilies(Profile::Academic));
    CHECK(TypstFonts::requiredFamilies(Profile::TemplateDefined).isEmpty());

    const QSet<QString> embedded = familySet({ "Libertinus Serif", "DejaVu Sans Mono", "New Computer Modern",
                                               "New Computer Modern Math" });
    const QSet<QString> bundled = familySet({ "STIX Two Text", "STIX Two Math", "SourceSans3VF" });
    const QSet<QString> windows = familySet({ "Cambria", "Cambria Math", "Calibri", "Consolas", "Segoe UI" });
    const QSet<QString> everything = embedded + bundled + windows;

    // Automatic: Academic first, silently.
    TypstFonts::Resolution r = TypstFonts::resolve(Profile::Automatic, everything);
    CHECK(r.ok && r.used == Profile::Academic && r.note.isEmpty() && r.missing.isEmpty());
    CHECK(!TypstFonts::fellBack(Profile::Automatic, r));
    // No bundled fonts: Windows Native, still silently.
    r = TypstFonts::resolve(Profile::Automatic, embedded + windows);
    CHECK(r.ok && r.used == Profile::WindowsNative && r.note.isEmpty());
    CHECK(TypstFonts::fellBack(Profile::Automatic, r));
    // Windows Native incomplete (no Cambria Math): never a mixed set.
    QSet<QString> partial = embedded + windows;
    partial.remove(QStringLiteral("cambria math"));
    r = TypstFonts::resolve(Profile::Automatic, partial);
    CHECK(r.ok && r.used == Profile::TypstBuiltIn && !r.compatibility && r.note.isEmpty());
    // A Typst without New Computer Modern: Typst Built-in's predefined
    // Libertinus Serif variant, silently for Automatic, noted when chosen.
    QSet<QString> noNcm = embedded;
    noNcm.remove(QStringLiteral("new computer modern"));
    r = TypstFonts::resolve(Profile::Automatic, noNcm);
    CHECK(r.ok && r.used == Profile::TypstBuiltIn && r.compatibility && r.note.isEmpty());
    CHECK(TypstFonts::fellBack(Profile::Automatic, r));
    r = TypstFonts::resolve(Profile::TypstBuiltIn, noNcm);
    CHECK(r.ok && r.used == Profile::TypstBuiltIn && r.compatibility);
    CHECK(r.missing == QStringList({ QStringLiteral("New Computer Modern") }));
    CHECK(r.note.contains(QStringLiteral("Libertinus Serif")));
    CHECK(TypstFonts::fellBack(Profile::TypstBuiltIn, r));
    r = TypstFonts::resolve(Profile::Modern, noNcm);
    CHECK(r.ok && r.used == Profile::TypstBuiltIn && r.compatibility && r.note.contains(QStringLiteral("Modern")));
    // Without New Computer Modern Math there is no Typst Built-in at all.
    QSet<QString> noMath = embedded;
    noMath.remove(QStringLiteral("new computer modern math"));
    r = TypstFonts::resolve(Profile::TypstBuiltIn, noMath);
    CHECK(!r.ok && r.error.contains(QStringLiteral("New Computer Modern Math")));
    // Modern never takes part in Automatic.
    r = TypstFonts::resolve(Profile::Automatic, embedded + familySet({ "Cambria", "Cambria Math", "Segoe UI", "Consolas" }));
    CHECK(r.ok && r.used == Profile::TypstBuiltIn);
    // Family names compare without case, as Typst does.
    r = TypstFonts::resolve(Profile::Automatic, TypstFonts::parseFamilies(QStringLiteral(
        "STIX TWO TEXT\r\nstix two math\nSourceSans3VF\nDejaVu Sans Mono\n\n")));
    CHECK(r.ok && r.used == Profile::Academic);

    // Explicit choices are used when complete...
    for (const Profile profile : { Profile::Academic, Profile::WindowsNative, Profile::Modern, Profile::TypstBuiltIn }) {
        r = TypstFonts::resolve(profile, everything);
        CHECK(r.ok && r.used == profile && r.note.isEmpty());
        CHECK(!TypstFonts::fellBack(profile, r));
    }
    // ...and otherwise replaced in Automatic order, with a note naming both.
    QSet<QString> noSegoe = everything;
    noSegoe.remove(QStringLiteral("segoe ui"));
    r = TypstFonts::resolve(Profile::Modern, noSegoe);
    CHECK(r.ok && r.used == Profile::Academic);
    CHECK(r.missing == QStringList({ QStringLiteral("Segoe UI") }));
    CHECK(r.note.contains(QStringLiteral("Modern")) && r.note.contains(QStringLiteral("Segoe UI"))
          && r.note.contains(QStringLiteral("Academic")));
    CHECK(TypstFonts::fellBack(Profile::Modern, r));
    r = TypstFonts::resolve(Profile::Academic, embedded + windows);
    CHECK(r.ok && r.used == Profile::WindowsNative);
    CHECK(r.missing == QStringList({ QStringLiteral("STIX Two Text"), QStringLiteral("SourceSans3VF"),
                                     QStringLiteral("STIX Two Math") }));
    CHECK(r.note.contains(QStringLiteral("Windows Native")));
    r = TypstFonts::resolve(Profile::WindowsNative, embedded);
    CHECK(r.ok && r.used == Profile::TypstBuiltIn && !r.note.isEmpty());

    // Nothing complete: a diagnostic, not an arbitrary mix.
    r = TypstFonts::resolve(Profile::Automatic, familySet({ "Arial", "STIX Two Text" }));
    CHECK(!r.ok && !r.error.isEmpty());
    CHECK(r.error.contains(QStringLiteral("New Computer Modern Math")) && r.error.contains(QStringLiteral("Template-defined")));
    r = TypstFonts::resolve(Profile::Modern, {});
    CHECK(!r.ok && r.error.contains(QStringLiteral("Segoe UI")));

    // Template-defined needs no fonts at all.
    r = TypstFonts::resolve(Profile::TemplateDefined, {});
    CHECK(r.ok && r.used == Profile::TemplateDefined && r.note.isEmpty());
    CHECK(!TypstFonts::fellBack(Profile::TemplateDefined, r));

    // Bundled with the build: the template folder's fonts and their licences.
    const QString fontDir = TypstFonts::bundledFontDir();
    CHECK(!fontDir.isEmpty());
    for (const char* name : { "STIXTwo/STIXTwoTextVF-Roman.ttf", "STIXTwo/STIXTwoTextVF-Italic.ttf",
                              "STIXTwo/STIXTwoMath-Regular.otf", "STIXTwo/OFL.txt",
                              "SourceSans3/SourceSans3VF-Upright.otf", "SourceSans3/SourceSans3VF-Italic.otf",
                              "SourceSans3/LICENSE.md" })
        CHECK(QFileInfo(fontDir + QLatin1Char('/') + QLatin1String(name)).isFile());
    // Variable fonts replace the static text faces: none may linger in the source tree.
    for (const char* name : { "STIXTwo/STIXTwoText-Regular.otf", "STIXTwo/STIXTwoText-Bold.otf",
                              "SourceSans3/SourceSans3-Regular.otf", "SourceSans3/SourceSans3-Bold.otf" })
        CHECK(!QFileInfo(QStringLiteral(FASTMD_SOURCE_FONTS_DIR "/") + QLatin1String(name)).exists());
    CHECK(readText(fontDir + QStringLiteral("/STIXTwo/OFL.txt")).contains(QStringLiteral("SIL OPEN FONT LICENSE Version 1.1")));
    CHECK(readText(fontDir + QStringLiteral("/SourceSans3/LICENSE.md")).contains(QStringLiteral("Copyright 2010-2022 Adobe")));
}

void outputPathsAndPackages()
{
    const TypstExport::OutputPaths paths = TypstExport::outputPaths(QStringLiteral("C:/Docs/Báo cáo.v2.pdf"));
    CHECK(paths.pdf == QStringLiteral("C:/Docs/Báo cáo.v2.pdf"));
    CHECK(paths.typ == QStringLiteral("C:/Docs/Báo cáo.v2.typ"));
    CHECK(paths.assetsName == QStringLiteral("Báo cáo.v2.assets"));
    CHECK(paths.assetsDir == QStringLiteral("C:/Docs/Báo cáo.v2.assets"));

    CHECK(TypstExport::importsPackages(QStringLiteral("#import \"@preview/cetz:0.3.0\": canvas")));
    CHECK(TypstExport::importsPackages(QStringLiteral("x\n#import   \"@preview/a:1.0.0\"")));
    CHECK(!TypstExport::importsPackages(QStringLiteral("#import \"@local/mine:1.0.0\"")));
    CHECK(!TypstExport::importsPackages(QStringLiteral("mail me@example.com")));
    CHECK(!TypstExport::importsPackages(builtInTemplate()));

    const QString assembled = TypstExport::assemble(QStringLiteral("#let fastmd-settings = ()\n"),
                                                    QStringLiteral("// template"), QStringLiteral("Body"));
    CHECK(assembled == QStringLiteral("#let fastmd-settings = ()\n\n// template\n\n"
                                      "#show: fastmd-template.with(fastmd-settings)\n\nBody\n"));
}

void imageRewriting(const QTemporaryDir& scratch)
{
    const QString out = scratch.filePath(QStringLiteral("images/out"));
    const QString doc = scratch.filePath(QStringLiteral("images/doc"));
    CHECK(writePng(out + QStringLiteral("/img/inside.png"), Qt::darkBlue));
    CHECK(writePng(doc + QStringLiteral("/pic.png"), Qt::darkGreen));
    CHECK(writePng(doc + QStringLiteral("/sub/pic.png"), Qt::darkRed));
    CHECK(writePng(doc + QStringLiteral("/ảnh có dấu.png"), Qt::darkCyan));

    const QString inside = out + QStringLiteral("/img/inside.png");
    const QString body = QStringLiteral(
        "#box(image(\"pic.png\"))\n"
        "#figure(image(\"pic.png\", width: 50.0%, alt: \"same file\"), caption: [x])\n"
        "#box(image(\"sub/pic.png\"))\n"
        "#box(image(\"%1\"))\n"
        "#box(image(\"%2\"))\n"
        "#box(image(\"ảnh có dấu.png\"))\n"
        "#box(image(\"%C3%A1nh.png\"))\n"
        "#figure(image(\"https://example.com/a.png\", alt: \"remote\"), caption: [r])\n"
        "#box(image(\"missing.png\"))\n"
        "#box(image(\"data:image/png;base64,iVBORw0KGgoAAAANSUhEUgAAAAEAAAABCAYAAAAfFcSJAAAADUlEQVR42mP8z8BQDwAEhQGAhKmMIQAAAABJRU5ErkJggg==\"))\n"
        "Text image(\"pic.png\") stays.\n")
        .arg(inside, QDir::toNativeSeparators(inside).replace(QLatin1Char('\\'), QStringLiteral("\\\\")));

    const TypstExport::ImageRewrite r = TypstExport::rewriteImages(body, doc, out, QStringLiteral("Report.assets"));
    const QString p = r.publishBody;
    const QString c = r.compileBody;
    CHECK(p.contains(QStringLiteral("#box(image(\"Report.assets/pic.png\"))")));
    CHECK(p.contains(QStringLiteral("#figure(image(\"Report.assets/pic.png\", width: 50.0%, alt: \"same file\"), caption: [x])")));
    CHECK(p.contains(QStringLiteral("#box(image(\"Report.assets/pic-2.png\"))")));
    CHECK(p.count(QStringLiteral("image(\"img/inside.png\")")) == 2);
    CHECK(c.count(QStringLiteral("image(\"../img/inside.png\")")) == 2);
    CHECK(c.contains(QStringLiteral("image(\"Report.assets/pic.png\")")));
    CHECK(p.contains(QStringLiteral("image(\"Report.assets/ảnh có dấu.png\")")));
    CHECK(p.contains(QStringLiteral("link(\"https://example.com/a.png\", text(fill: luma(40%), \"[Image: https://example.com/a.png]\"))")));
    CHECK(p.contains(QStringLiteral("#box(text(fill: luma(40%), \"[Image not found: missing.png]\"))")));
    CHECK(p.contains(QStringLiteral("image(\"Report.assets/image.png\")")));
    CHECK(p.contains(QStringLiteral("Text image(\"pic.png\") stays.")));
    // %C3%A1nh.png does not exist decoded either: a placeholder, not a crash.
    CHECK(p.contains(QStringLiteral("[Image not found: %C3%A1nh.png]")));
    CHECK(r.copies.size() == 3);
    QStringList names;
    for (const auto& copy : r.copies)
        names << copy.second;
    CHECK(names == QStringList({ QStringLiteral("pic.png"), QStringLiteral("pic-2.png"), QStringLiteral("ảnh có dấu.png") }));
    CHECK(r.generated.size() == 1 && r.generated.first().first == QStringLiteral("image.png")
          && r.generated.first().second.startsWith("\x89PNG"));
    CHECK(r.warnings.size() == 3);
    CHECK(r.needsAssets());

    // Untitled documents: relative images cannot be resolved.
    const TypstExport::ImageRewrite untitled = TypstExport::rewriteImages(
        QStringLiteral("#box(image(\"pic.png\"))"), QString(), out, QStringLiteral("R.assets"));
    CHECK(untitled.publishBody.contains(QStringLiteral("[Image not found: pic.png]")));
    CHECK(!untitled.needsAssets());

    const TypstExport::ImageRewrite none = TypstExport::rewriteImages(QStringLiteral("No images."), doc, out,
                                                                      QStringLiteral("R.assets"));
    CHECK(none.publishBody == QStringLiteral("No images.") && none.compileBody == none.publishBody);

    const QByteArray svg = "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"20\" height=\"10\"><!--"
        + QByteArray(1024 * 1024, 'x') + "--><rect width=\"20\" height=\"10\"/></svg>";
    const auto inlineSvg = [](const QByteArray& xml) {
        return QStringLiteral("#image(\"data:image/svg+xml,") + QString::fromLatin1(xml.toPercentEncoding())
            + QStringLiteral("\")\n");
    };
    const QByteArray externalSvg = "<svg xmlns=\"http://www.w3.org/2000/svg\"><image href=\"pic.png\"/></svg>";
    const auto embedded = TypstExport::rewriteImages(inlineSvg(svg) + inlineSvg(externalSvg), doc, out,
                                                      QStringLiteral("Report.assets"));
    CHECK(embedded.generated.size() == 1 && embedded.generated.first().second == svg);
    CHECK(embedded.publishBody.contains(QStringLiteral("image(\"Report.assets/image.svg\")")));
    CHECK(embedded.publishBody.contains(QStringLiteral("[Embedded image]")) && embedded.warnings.size() == 1);
    CHECK(!embedded.publishBody.contains(QStringLiteral("data:image/")));

    const QString bmp = doc + QStringLiteral("/bitmap.bmp");
    CHECK(QImage(doc + QStringLiteral("/pic.png")).save(bmp));
    const auto bitmap = TypstExport::rewriteImages(QStringLiteral("#image(\"bitmap.bmp\")"), doc, out,
                                                    QStringLiteral("Report.assets"));
    CHECK(bitmap.publishBody == QStringLiteral("#image(\"Report.assets/bitmap.png\")"));
    CHECK(bitmap.generated.size() == 1 && bitmap.generated.first().second.startsWith("\x89PNG"));
}

#ifdef Q_OS_WIN
HANDLE lockFile(const QString& path)
{
    return CreateFileW(reinterpret_cast<const wchar_t*>(QDir::toNativeSeparators(path).utf16()),
                       GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
}
#endif

void publication(const QTemporaryDir& scratch)
{
    const QString dest = scratch.filePath(QStringLiteral("publish/dest"));
    const QString stage = scratch.filePath(QStringLiteral("publish/stage"));
    CHECK(writeText(dest + QStringLiteral("/Report.pdf"), QStringLiteral("old pdf")));
    CHECK(writeText(dest + QStringLiteral("/Report.typ"), QStringLiteral("old typ")));
    CHECK(writeText(stage + QStringLiteral("/Report.pdf"), QStringLiteral("new pdf")));
    CHECK(writeText(stage + QStringLiteral("/Report.typ"), QStringLiteral("new typ")));
    CHECK(writeText(stage + QStringLiteral("/Report.assets/a.png"), QStringLiteral("png")));
    const QList<QPair<QString, QString>> moves {
        { stage + QStringLiteral("/Report.pdf"), dest + QStringLiteral("/Report.pdf") },
        { stage + QStringLiteral("/Report.typ"), dest + QStringLiteral("/Report.typ") },
        { stage + QStringLiteral("/Report.assets"), dest + QStringLiteral("/Report.assets") },
    };

#ifdef Q_OS_WIN
    // The .typ is held open without delete sharing (as an editor or viewer
    // might): nothing changes and the staged files are where they were.
    HANDLE lock = lockFile(dest + QStringLiteral("/Report.typ"));
    CHECK(lock != INVALID_HANDLE_VALUE);
    QString error;
    CHECK(!TypstExport::publish(moves, stage + QStringLiteral("/backup"), &error));
    CHECK(error.contains(QStringLiteral("Report.typ")));
    CloseHandle(lock);
    CHECK(readText(dest + QStringLiteral("/Report.pdf")) == QStringLiteral("old pdf"));
    CHECK(readText(dest + QStringLiteral("/Report.typ")) == QStringLiteral("old typ"));
    CHECK(!QFileInfo::exists(dest + QStringLiteral("/Report.assets")));
    CHECK(readText(stage + QStringLiteral("/Report.pdf")) == QStringLiteral("new pdf"));
    CHECK(QFileInfo::exists(stage + QStringLiteral("/Report.assets/a.png")));
#endif

    QString publishError;
    CHECK(TypstExport::publish(moves, stage + QStringLiteral("/backup2"), &publishError));
    CHECK(readText(dest + QStringLiteral("/Report.pdf")) == QStringLiteral("new pdf"));
    CHECK(readText(dest + QStringLiteral("/Report.typ")) == QStringLiteral("new typ"));
    CHECK(readText(dest + QStringLiteral("/Report.assets/a.png")) == QStringLiteral("png"));
    CHECK(readText(stage + QStringLiteral("/backup2/Report.pdf")) == QStringLiteral("old pdf"));
}

void templates(const QTemporaryDir& scratch)
{
    const QString builtIn = TypstExport::builtInTemplatePath();
    const QString text = readText(builtIn);
    CHECK(!text.isEmpty());
    CHECK(text.contains(QStringLiteral("#let fastmd-template(settings, body)")));
    CHECK(text.contains(QStringLiteral("settings.at(\"interface\", default: 0) == 1")));
    CHECK(text.contains(QStringLiteral("#let divider(")));
    const qsizetype bandStart = text.indexOf(QStringLiteral("#let fastmd-band("));
    const qsizetype templateStart = text.indexOf(QStringLiteral("#let fastmd-template("), bandStart);
    CHECK(bandStart >= 0 && templateStart > bandStart);
    CHECK(!text.mid(bandStart, templateStart - bandStart).contains(QStringLiteral("line(")));
    CHECK(text.contains(QStringLiteral("fastmd-band(settings.header, body-font)")));
    CHECK(text.contains(QStringLiteral("fastmd-band(settings.footer, body-font)")));
    CHECK(!TypstExport::luaFilterPath().isEmpty());

    const QString user = scratch.filePath(QStringLiteral("appdata/typst/template.typ"));
    QString error;
    CHECK(TypstExport::ensureUserTemplate(user, builtIn, &error));
    CHECK(readText(user) == text);
    CHECK(QFileInfo(user).isWritable());
    CHECK(writeText(user, QStringLiteral("// my edits\n") + text));
    CHECK(TypstExport::ensureUserTemplate(user, builtIn, &error));
    CHECK(readText(user).startsWith(QStringLiteral("// my edits")));
    CHECK(TypstExport::restoreUserTemplate(user, builtIn, &error));
    CHECK(readText(user) == text);
    CHECK(readText(user + QStringLiteral(".bak")).startsWith(QStringLiteral("// my edits")));
    CHECK(!TypstExport::ensureUserTemplate(scratch.filePath(QStringLiteral("x/t.typ")),
                                           scratch.filePath(QStringLiteral("none.typ")), &error));

    // The default template works without FastMD's fonts and documents the override.
    CHECK(text.contains(QStringLiteral("#let fastmd-default-fonts = (")));
    CHECK(text.contains(QStringLiteral("let fonts = settings.at(\"fonts\", default: none)")));
    CHECK(text.contains(QStringLiteral("if fonts == none { fonts = fastmd-default-fonts }")));
    CHECK(text.contains(QStringLiteral("fonts = (..fonts, serif:")));
    CHECK(!text.contains(QStringLiteral("missing-fonts")));

    // Custom or default is decided by content, not by the file existing.
    const QString status = scratch.filePath(QStringLiteral("status/typst/template.typ"));
    CHECK(!TypstExport::isCustomTemplate(status, builtIn));
    CHECK(TypstExport::ensureUserTemplate(status, builtIn, &error));
    CHECK(!TypstExport::isCustomTemplate(status, builtIn));
    QString crlf = text;
    crlf.replace(QStringLiteral("\r\n"), QStringLiteral("\n")).replace(QStringLiteral("\n"), QStringLiteral("\r\n"));
    CHECK(writeText(status, crlf));
    CHECK(!TypstExport::isCustomTemplate(status, builtIn));
    CHECK(writeText(status, text + QStringLiteral("\n// margin tweak\n")));
    CHECK(TypstExport::isCustomTemplate(status, builtIn));
    // Restore brings the default back (and the status with it).
    CHECK(TypstExport::restoreUserTemplate(status, builtIn, &error));
    CHECK(!TypstExport::isCustomTemplate(status, builtIn));

    // An unedited copy of an earlier built-in template is not custom: exports
    // use the current template, and Edit Template refreshes the copy first.
    const QString previous = readText(QStringLiteral(FASTMD_FIXTURES_DIR "/typst/fastmd-template-3.8.9.typ"));
    CHECK(previous.contains(QStringLiteral("fastmd-fonts")));
    CHECK(TypstExport::isBuiltInTemplateText(previous.toUtf8(), text.toUtf8()));
    CHECK(writeText(status, previous));
    CHECK(!TypstExport::isCustomTemplate(status, builtIn));
    CHECK(TypstExport::ensureUserTemplate(status, builtIn, &error));
    CHECK(readText(status) == text);
    const QString outgoing = readText(QStringLiteral(FASTMD_FIXTURES_DIR "/typst/fastmd-template-3.9.1.typ"));
    CHECK(!outgoing.isEmpty() && outgoing != text);
    CHECK(TypstExport::isBuiltInTemplateText(outgoing.toUtf8(), text.toUtf8()));
    CHECK(writeText(status, outgoing));
    CHECK(TypstExport::ensureUserTemplate(status, builtIn, &error));
    CHECK(readText(status) == text);
    const QString ruled = readText(QStringLiteral(FASTMD_FIXTURES_DIR "/typst/fastmd-template-3.10.0.typ"));
    CHECK(ruled.contains(QStringLiteral("rule: \"below\"")));
    CHECK(writeText(status, ruled));
    CHECK(!TypstExport::isCustomTemplate(status, builtIn));
    CHECK(TypstExport::ensureUserTemplate(status, builtIn, &error));
    CHECK(readText(status) == text);
    const QString semiboldLabel = readText(QStringLiteral(FASTMD_FIXTURES_DIR "/typst/fastmd-template-3.10.0-label.typ"));
    CHECK(!semiboldLabel.isEmpty() && semiboldLabel != text);
    CHECK(writeText(status, semiboldLabel));
    CHECK(!TypstExport::isCustomTemplate(status, builtIn));
    CHECK(TypstExport::ensureUserTemplate(status, builtIn, &error));
    CHECK(readText(status) == text);
    const QString uniform = readText(QStringLiteral(FASTMD_FIXTURES_DIR "/typst/fastmd-template-3.10.1.typ"));
    CHECK(!uniform.isEmpty() && uniform != text);
    CHECK(writeText(status, uniform));
    CHECK(!TypstExport::isCustomTemplate(status, builtIn));
    CHECK(TypstExport::ensureUserTemplate(status, builtIn, &error));
    CHECK(readText(status) == text);
    // An edited earlier template is the user's and stays untouched.
    const QString editedPrevious = previous + QStringLiteral("// mine\n");
    CHECK(writeText(status, editedPrevious));
    CHECK(TypstExport::isCustomTemplate(status, builtIn));
    CHECK(TypstExport::ensureUserTemplate(status, builtIn, &error));
    CHECK(readText(status) == editedPrevious);
}

// ---------------------------------------------------------------------------
// Real compiles

QString g_typst;

RunResult compileTyp(const QString& typ, const QStringList& extra = {})
{
    QStringList args { QStringLiteral("compile") };
    args << extra << QFileInfo(typ).fileName() << QFileInfo(typ).completeBaseName() + QStringLiteral(".pdf");
    return runProcess(g_typst, args, QFileInfo(typ).absolutePath());
}

QJsonArray probe(const QString& typ, const QString& label)
{
    const RunResult r = runProcess(g_typst, { QStringLiteral("eval"),
                                              QStringLiteral("query(<%1>).map(m => m.value)").arg(label),
                                              QStringLiteral("--in"), typ });
    return QJsonDocument::fromJson(r.out.toUtf8()).array();
}

// A body in the built-in template, written to `dir`.
QString buildTyp(const QString& dir, const QString& name, const QString& body,
                 const TypstExport::Settings& settings = defaultSettings())
{
    const QString path = dir + QLatin1Char('/') + name + QStringLiteral(".typ");
    writeText(path, TypstExport::assemble(TypstExport::settingsBlock(settings), builtInTemplate(), body));
    return path;
}

void md2pdfRegressionCases(const QString& dir)
{
    // Multi-line math -> native Typst.
    QString body = typstBody(QStringLiteral(
        "Hệ $\\begin{cases} x+my=2 \\\\ mx+y=m+1 \\end{cases}$ xong.\n\n"
        "Một cột $\\left\\{\\begin{array}{l} a \\\\ b \\end{array}\\right.$ và $\\begin{cases} p \\\\ q \\end{cases}$.\n\n"
        "Có cột điều kiện $f(x)=\\begin{cases} 1 & x>0 \\\\ 0 & x\\le 0 \\end{cases}+1$.\n\n"
        "Ma trận $\\begin{pmatrix}1&2\\\\3&4\\end{pmatrix}$ $\\begin{vmatrix}a&b\\\\c&d\\end{vmatrix}$ $\\begin{matrix}1&2\\\\3&4\\end{matrix}$.\n\n"
        "Lồng nhau $$\\begin{cases} x+y=1 \\\\ \\begin{cases} p\\\\q \\end{cases} \\end{cases}$$\n\n"
        "Căn lề $\\begin{aligned} a&=b \\\\ c&=d \\end{aligned}$ giữa câu.\n\n"
        "Hai hệ $\\begin{cases} a \\\\ b \\end{cases}\\Leftrightarrow\\begin{cases} c \\\\ d \\end{cases}$ cùng dòng.\n"));
    const auto has = [&body](const char* pattern) {
        return QRegularExpression(QString::fromUtf8(pattern)).match(body).hasMatch();
    };
    CHECK(!has(R"(\$\{)"));
    CHECK(has(R"(display\(cases\(x \+ m y = 2, m x \+ y = m \+ 1\)\))"));
    CHECK(has(R"(display\(cases\(a, b\)\))"));
    CHECK(has(R"(cases\(1 quad x > 0, 0 quad x lt\.eq 0\))"));
    const char* const pmatrix = R"(mat\(delim: "\(", 1, 2; 3, 4\))";
    const char* const vmatrix = R"(mat\(delim: "\|", a, b; c, d\))";
    CHECK(has(pmatrix));
    CHECK(has(vmatrix));
    CHECK(has(R"(mat\(delim: #none, 1, 2; 3, 4\))"));
    CHECK(has(R"(cases\(x \+ y = 1, cases\(p, q\)\))"));
    CHECK(has(R"(\$ a & = b \\ c & = d \$)"));
    CHECK(has(R"(display\(cases\(a, b\) .*cases\(c, d\)\))"));
    RunResult r = compileTyp(buildTyp(dir, QStringLiteral("math"), body));
    CHECK(r.exitCode == 0);
    if (r.exitCode != 0)
        std::printf("  %s\n", qPrintable(r.err));

    // Array column alignment is a code value in math mode (`#left`); the bare
    // identifier fails with "unknown variable: left".
    body = typstBody(QStringLiteral(
        "L $\\left[\\begin{array}{l} x = 0 \\implies y = 2 \\\\ x = 2 \\implies y = -2 \\end{array}\\right.$ end.\n\n"
        "$$\\left(\\begin{array}{r} 1 \\\\ 22 \\end{array}\\right)$$\n\n"
        "$$\\left[\\begin{array}{c} 1 \\\\ 22 \\end{array}\\right]$$\n\n"
        "$$\\begin{array}{lcr} a & b & c \\\\ 1 & 2 & 3 \\end{array}$$\n\n"
        "$$\\left[\\begin{array}{l} x \\\\ \\left(\\begin{array}{r} 1 \\\\ 22 \\end{array}\\right) \\end{array}\\right.$$\n\n"
        "$$\\begin{cases} \\left[\\begin{array}{r} 1 \\\\ 2 \\end{array}\\right. \\\\ y \\end{cases}$$\n\n"
        "$$\\begin{alignedat}{2} a&=b&c&=d \\\\ e&=f&g&=h \\end{alignedat}$$\n\n"
        "Text align: left and align: right stay, as does `align: left` code.\n"));
    CHECK(body.contains(QStringLiteral("$display(mat(delim: \"[\", align: #left, x = 0 arrow.r.double.long y = 2; ")));
    CHECK(body.contains(QStringLiteral("$ mat(delim: \"(\", align: #right, 1; 22) $")));
    CHECK(body.contains(QStringLiteral("$ mat(delim: \"[\", 1; 22) $")));
    CHECK(body.contains(QStringLiteral("mat(delim: #none, align: #left, a, b, c; 1, 2, 3)")));
    CHECK(body.contains(QStringLiteral("mat(delim: \"[\", align: #left, x; mat(delim: \"(\", align: #right, 1; 22))")));
    CHECK(body.contains(QStringLiteral("cases(mat(delim: \"[\", align: #right, 1; 2), y)")));
    CHECK(body.contains(QStringLiteral("$ a & = b & c & = d \\ e & = f & g & = h $")));
    CHECK(body.contains(QStringLiteral("Text align: left and align: right stay, as does `align: left` code.")));
    CHECK(!QRegularExpression(QStringLiteral(R"(align: (left|right|center)[,)])")).match(body).hasMatch());
    r = compileTyp(buildTyp(dir, QStringLiteral("array-align"), body));
    CHECK(r.exitCode == 0);
    if (r.exitCode != 0)
        std::printf("  %s\n", qPrintable(r.err));

    // Decimal comma.
    body = typstBody(QStringLiteral("Giá $0{,}9(x+1)$ và $$y=1\\,512{,}5$$ và $a,b$."));
    CHECK(body.contains(QStringLiteral("0\",\"9")));
    CHECK(body.contains(QStringLiteral("$a\\,b$")));
    CHECK(compileTyp(buildTyp(dir, QStringLiteral("comma"), body)).exitCode == 0);

    // Tables size columns by content.
    body = typstBody(QStringLiteral(
        "| Bài | Đáp án | Bài | Đáp án |\n|:---:|:---|:---:|:---|\n"
        "| 1 | $-1 \\le m \\le 1$ | 7 | a) Ca nô 18 km/h; nước 3 km/h; b) 4 giờ 48 phút và rất nhiều chữ nữa để dòng dài ra |\n"
        "| 12 | a) $L(n) = -4n^2 + 150n - 300$; $n = 19$, giá 114 nghìn đồng; b) $n \\in \\{18;19;20\\}$ | 8 | ngắn |\n"));
    CHECK(!QRegularExpression(QStringLiteral(R"(columns: \([0-9.]+%)")).match(body).hasMatch());
    const QString pre = QStringLiteral(
        "#show table.cell.where(y: 1): it => { box(it.body); context { let p = here().position(); [#metadata(p.x.pt())<cx>] } }\n");
    const QString typ = buildTyp(dir, QStringLiteral("table"),
                                 pre + body + QStringLiteral("\n#layout(size => [#metadata(size.width.pt())<tw>])\n"));
    const QJsonArray cx = probe(typ, QStringLiteral("cx"));
    const QJsonArray tw = probe(typ, QStringLiteral("tw"));
    CHECK(cx.size() == 4 && tw.size() == 1);
    if (cx.size() == 4 && tw.size() == 1) {
        const double w1 = cx[1].toDouble() - cx[0].toDouble();
        const double w2 = cx[2].toDouble() - cx[1].toDouble();
        const double w3 = cx[3].toDouble() - cx[2].toDouble();
        const double w4 = tw[0].toDouble() - (cx[3].toDouble() - cx[0].toDouble());
        CHECK(w1 < 40 && w3 < 40);
        CHECK(w2 > 120 && w4 > 120);
    }
    CHECK(compileTyp(typ).exitCode == 0);

    // Template rules md2pdf checked textually.
    const QString tpl = builtInTemplate();
    CHECK(tpl.contains(QStringLiteral("show table.cell: set align(horizon)")));
    CHECK(tpl.contains(QStringLiteral("show table.cell: set par(..style.cell-par)")));

    // Inline math takes its real height.
    const QString heights = buildTyp(dir, QStringLiteral("heights"), QStringLiteral(
        "Văn bản.\n#context {\n"
        "  let w = 400pt\n"
        "  let plain = measure(block(width: w)[Giao hai điều kiện và so sánh kết quả]).height\n"
        "  let frac = measure(block(width: w)[Giao hai điều kiện $(4(m+1))/m^2 >= 3$ và so sánh]).height\n"
        "  let sys = measure(block(width: w)[Hệ $display(cases(x + y = 1, x - y = 2))$ với tham số]).height\n"
        "  let small = measure(block(width: w)[Giao hai điều kiện $x_0 + y_1^2 >= 3$ và so sánh]).height\n"
        "  [#metadata((plain: plain.pt(), frac: frac.pt(), sys: sys.pt(), small: small.pt()))<h>]\n}\n"));
    const QJsonArray h = probe(heights, QStringLiteral("h"));
    CHECK(h.size() == 1);
    if (h.size() == 1) {
        const QJsonObject o = h[0].toObject();
        CHECK(o.value(QStringLiteral("frac")).toDouble() > o.value(QStringLiteral("plain")).toDouble() + 5);
        CHECK(o.value(QStringLiteral("sys")).toDouble() > o.value(QStringLiteral("plain")).toDouble() + 10);
        CHECK(o.value(QStringLiteral("small")).toDouble() < o.value(QStringLiteral("frac")).toDouble() - 3);
        CHECK(o.value(QStringLiteral("plain")).toDouble() < 16);
    }

    // The template refuses another interface version.
    TypstExport::Settings wrong = defaultSettings();
    QString wrongTyp = buildTyp(dir, QStringLiteral("interface"), QStringLiteral("x"), wrong);
    QString text = readText(wrongTyp);
    text.replace(QStringLiteral("interface: 1,"), QStringLiteral("interface: 2,"));
    writeText(wrongTyp, text);
    r = compileTyp(wrongTyp);
    CHECK(r.exitCode != 0 && r.err.contains(QStringLiteral("template interface 1")));
}

// Elements Standard PDF tells apart: links, code, alerts, tasks, inline HTML,
// repeated footnotes, and blocks that interrupt a paragraph.
void elementRendering(const QString& dir)
{
    const QString markdown = QStringLiteral(
        "---\ntitle: T\nkeywords:\n- a\n- b\n---\n"
        "# One\nIntro:\n- first\n- second\n## Two\n"
        "Hard-wrapped text about\n1986. A good year and\n2. nothing else\n1. starts\n\n"
        "$$\na\n- b\n$$\n\n"
        "```\ntext\n- fenced\n# fenced\n```\n\n"
        "<a id=\"spot\"></a>Go [there](#spot), [two](#two), [web](https://typst.app), <a href=\"https://a.example\">html</a>.\n\n"
        "H<sub>2</sub>O x<sup>2</sup> <u>under</u> <kbd>Ctrl</kbd> `code` <kbd>open\n\n"
        "Coordinate $A\\mathrm{(}1\\mathrm{,}2\\mathrm{,}3\\mathrm{)}$, decimal $0{,}9$ and text $\\text{,}$.\n\n"
        "> [!NOTE]\n> Body\n> - item\n\n"
        "> \\[!warning\\]\n\n"
        "> [!OTHER]\n> plain\n\n"
        "> quote\n\n"
        "- [x] done\n- [ ] open\n- plain\n\n"
        "Cited[^n], again[^n], other[^m].\n\n"
        "| A | B |\n|---|:-:|\n| 1 | 2 |\n\n"
        "[^n]: Shared\n[^m]: List:\n    - in note\n");
    const QString body = typstBody(markdown).remove(QLatin1Char('\r'));
    const auto has = [&body](const char* text) { return body.contains(QString::fromUtf8(text)); };
    CHECK(has("Intro:\n\n- first\n- second\n"));
    CHECK(has("== Two\n"));
    CHECK(has("Hard-wrapped text about") && has("1986. A good year and") && has("2. nothing else"));
    CHECK(!has("start: 1986"));
    CHECK(has("+ starts"));
    CHECK(has("$ a - b $"));
    CHECK(has("text\n- fenced\n# fenced\n"));
    CHECK(has("#metadata(none)#label(\"spot\")") && has("#link(label(\"spot\"))[there]"));
    CHECK(has("#link(<two>)[two]") && has("#link(\"https://a.example\")[html]"));
    CHECK(has("H#sub[2]O") && has("x#super[2]") && has("#underline[under]"));
    CHECK(has("#raw(\"Ctrl\")<fastmd-kbd>"));
    CHECK(has("$A upright(\\() 1\",\"2\",\"3 upright(\\))$") && has("$0\",\"9$") && has("$\",\"$"));
    CHECK(has("#strong[NOTE] <fastmd-callout-title>") && has("] <fastmd-callout-note>"));
    CHECK(has("Body\n\n- item"));
    CHECK(has("] <fastmd-callout-warning>"));
    CHECK(!has("fastmd-callout-other") && has("!OTHER"));
    CHECK(has("- ☑ done") && has("- ☐ open"));
    CHECK(has("#footnote[Shared]<fastmd-note-1>") && has("#footnote(<fastmd-note-1>)"));
    CHECK(body.count(QStringLiteral("Shared")) == 1);
    CHECK(has("- in note"));
    CHECK(has("align: (left,center,)"));

    // The current template, and a customized copy of the previous one: the
    // body must never need something only the newest template defines.
    const QString typ = buildTyp(dir, QStringLiteral("elements"), body);
    RunResult r = compileTyp(typ);
    CHECK(r.exitCode == 0);
    if (r.exitCode != 0)
        std::printf("  elements: %s\n", qPrintable(r.err));
    const QString previous = dir + QStringLiteral("/elements-3.9.1.typ");
    writeText(previous, TypstExport::assemble(
        TypstExport::settingsBlock(defaultSettings()),
        readText(QStringLiteral(FASTMD_FIXTURES_DIR "/typst/fastmd-template-3.9.1.typ")), body));
    r = compileTyp(previous);
    CHECK(r.exitCode == 0);
    if (r.exitCode != 0)
        std::printf("  elements, previous template: %s\n", qPrintable(r.err));
    CHECK(builtInTemplate().contains(QStringLiteral("show link: set text(fill: fastmd-colors.link)")));
    const QString longCode = buildTyp(dir, QStringLiteral("long-code"),
        QStringLiteral("#context {\n"
                       "  let short = raw(\"int x = 0;\", lang: \"cpp\", block: true)\n"
                       "  let long = raw(\"int \" + \"x\" * 180 + \"_end = 0;\", lang: \"cpp\", block: true)\n"
                       "  assert(measure(long, width: 350pt).height > measure(short, width: 350pt).height)\n"
                       "}\n"));
    CHECK(compileTyp(longCode).exitCode == 0);

    // The language label: regular sans, subtle gray, top right on its own row.
    CHECK(builtInTemplate().contains(QStringLiteral("align(right, text(font: fonts.sans,")));
    CHECK(builtInTemplate().contains(
        QStringLiteral("size: 8pt, weight: \"regular\", tracking: 0.04em, fill: fastmd-colors.code-label,")));
    // A long name wraps inside the block and pushes the code down; unlabeled
    // blocks get no row.
    const QString labels = buildTyp(dir, QStringLiteral("code-labels"),
        QStringLiteral("#context {\n"
                       "  let h(..a) = measure(raw(\"x\", block: true, ..a), width: 200pt).height\n"
                       "  assert(h(lang: \"cpp\") > h())\n"
                       "  assert(h(lang: \"very-long-language-name-\" * 4) > h(lang: \"cpp\"))\n"
                       "}\n"
                       "```javascript\nconst a = \"a long first line that reaches the right edge of the block and wraps onto the next\";\n```\n"));
    const RunResult labelRun = compileTyp(labels);
    CHECK(labelRun.exitCode == 0);
    if (labelRun.exitCode != 0)
        std::printf("  code labels: %s\n", qPrintable(labelRun.err));
}

QString sampleMarkdown(bool images = true)
{
    const QString imageLines = images
        ? QStringLiteral("![Hình minh họa](images/chart.png)\n\n"
                         "Ảnh SVG ![svg](diagram.svg) trong dòng, ảnh ngoài thư mục ![ngoài](../shared/logo.png).\n\n")
        : QString();
    return QStringLiteral(
        "---\ntitle: Ôn tập học kỳ I\nauthor: Tổ Toán\nkeywords: toán, ôn tập\n---\n\n"
        "# Ôn tập học kỳ I – Luyện tư duy Toán 9\n\n"
        "[TOC]\n\n"
        "## Phần I. Lý thuyết\n\n"
        "Bất phương trình $mx + 3 \\ge x + m^2$ đúng với mọi $x \\le 1$. Hệ "
        "$\\begin{cases} x+my=2 \\\\ mx+y=m+1 \\end{cases}$ có nghiệm duy nhất.[^1]\n\n"
        "$$\\int_0^1 x^2\\,dx = \\frac{1}{3}, \\qquad A = \\begin{pmatrix}1&2\\\\3&4\\end{pmatrix}$$\n\n"
        "- Mục **đậm**, *nghiêng*, ==đánh dấu==, ~~gạch~~, H~2~O, x^2^\n"
        "  1. Lồng một\n"
        "  2. Lồng hai\n"
        "- [x] Việc đã xong\n- [ ] Việc chưa xong\n\n"
        "> Trích dẫn: học, học nữa, học mãi.\n\n"
        "```cpp\nint main() { return 0; } // chú thích\n```\n\n"
        "---\n\n"
        "| Bài | Nội dung | Đáp án |\n|:-:|:--|--:|\n"
        "| 1 | Tìm $m$ để hệ có nghiệm duy nhất với điều kiện rất dài để cột này phải xuống dòng nhiều lần | $-1 < m < 1$ |\n"
        "| 2 | Ngắn | $m \\ne \\pm 1$ |\n\n"
        "%2"
        "Liên kết [Typst](https://typst.app) và [về phần I](#phần-i-lý-thuyết).\n\n"
        "<div style=\"break-after: page;\"></div>\n\n"
        "## Phần II. Bảng dài\n\n"
        "| STT | Mô tả |\n|---|---|\n%1\n"
        "[^1]: Chú thích cuối trang.\n")
        .arg([] {
            QString rows;
            for (int i = 1; i <= 70; ++i)
                rows += QStringLiteral("| %1 | Dòng số %1 của bảng dài, tiếp tục sang trang sau |\n").arg(i);
            return rows;
        }(), imageLines);
}

QString typographyMarkdown()
{
    return QStringLiteral(
        "---\ntitle: Typography / Kiểu chữ\n---\n\n"
        "# Kiểm tra kiểu chữ – Typography check\n\n"
        "English body text with *italic*, **bold** and ***bold italic***. The quick brown fox jumps over the lazy dog.\n\n"
        "Tiếng Việt có dấu: Đây là đoạn văn bản dài để kiểm tra dấu thanh và dấu mũ chồng lên nhau — "
        "ắ ằ ẳ ẵ ặ ấ ầ ẩ ẫ ậ ế ề ể ễ ệ ố ồ ổ ỗ ộ ớ ờ ở ỡ ợ ứ ừ ử ữ ự ỳ ỷ ỹ ỵ, Đ đ Ơ ơ Ư ư. "
        "*Chữ nghiêng có dấu*, **chữ đậm có dấu**, ***đậm nghiêng***.\n\n"
        "## Phần II. Hệ phương trình và ma trận\n\n"
        "### 2.1 Đẳng thức trong dòng\n\n"
        "Phân số $\\frac{4(m+1)}{m^2} \\ge 3$, tổng $\\sum_{k=1}^{n} k = \\frac{n(n+1)}{2}$, "
        "hệ $\\begin{cases} x+my=2 \\\\ mx+y=m+1 \\end{cases}$ và căn $\\sqrt{a^2+b^2}$ trong câu.\n\n"
        "#### 2.1.1 Công thức hiển thị\n\n"
        "$$\\int_0^1 x^2\\,dx = \\frac{1}{3}, \\qquad A = \\begin{pmatrix}1&2\\\\3&4\\end{pmatrix}, \\qquad "
        "\\det\\begin{vmatrix}a&b\\\\c&d\\end{vmatrix} = ad-bc$$\n\n"
        "$$f(x)=\\begin{cases} x^2 & x>0 \\\\ 0 & x\\le 0 \\end{cases} \\qquad \\lim_{x\\to 0}\\frac{\\sin x}{x}=1$$\n\n"
        "##### Mức 5\n\n###### Mức 6\n\n"
        "| Bài | Nội dung | Đáp án |\n|:-:|:--|--:|\n"
        "| 1 | Tìm $m$ để hệ có nghiệm duy nhất | $-1 < m < 1$ |\n"
        "| 2 | Giải phương trình bậc hai | $x = \\frac{-b \\pm \\sqrt{\\Delta}}{2a}$ |\n\n"
        "Mã `int main()` trong dòng và khối mã:\n\n"
        "```cpp\nint main() { return 0; } // chú thích tiếng Việt: ổn định\n```\n\n"
        "Ký hiệu: € £ ¥ © ® ™ § ¶ † ‡ • … ‰ ← → ↑ ↓ ⇒ ⇔ ∀ ∃ ∈ ∉ ⊂ ∪ ∩ ∞ ≈ ≠ ≤ ≥ ± × ÷ √ ° α β γ δ π Ω ✓ №\n");
}

// A body must compile with the built-in template and with earlier ones, which
// users may have customized.
void checkCompiles(const QString& dir, const QString& name, const QString& body)
{
    RunResult r = compileTyp(buildTyp(dir, name, body));
    CHECK(r.exitCode == 0);
    if (r.exitCode != 0)
        std::printf("  %s: %s\n", qPrintable(name), qPrintable(r.err));
    const QString old = readText(QStringLiteral(FASTMD_FIXTURES_DIR "/typst/fastmd-template-3.8.9.typ"));
    const QString path = dir + QLatin1Char('/') + name + QStringLiteral("-old.typ");
    CHECK(writeText(path, TypstExport::assemble(TypstExport::settingsBlock(defaultSettings()), old, body)));
    r = compileTyp(path);
    CHECK(r.exitCode == 0);
    if (r.exitCode != 0)
        std::printf("  %s with the 3.8.9 template: %s\n", qPrintable(name), qPrintable(r.err));
}

// The value of a Typst expression evaluated against a laid-out document.
QJsonValue evalTyp(const QString& typ, const QString& expression)
{
    const RunResult r = runProcess(g_typst, { QStringLiteral("eval"), expression, QStringLiteral("--in"), typ,
                                              QStringLiteral("--font-path"), QStringLiteral(FASTMD_SOURCE_FONTS_DIR) });
    if (r.exitCode != 0)
        std::printf("  %s: %s\n", qPrintable(expression), qPrintable(r.err));
    return QJsonDocument::fromJson("[" + r.out.toUtf8() + "]").array().at(0);
}

// Records where every match of `pattern` was actually laid out, and its width.
QString tracked(const char* pattern)
{
    return QStringLiteral(
               "#show regex(\"%1\"): it => {\n"
               "  box(context { let p = here().position()\n"
               "    [#metadata((t: it.text, page: p.page, x: p.x.pt(), y: p.y.pt(), w: measure(it).width.pt()))<tok>]\n"
               "    it })\n"
               "}\n")
        .arg(QString::fromLatin1(pattern));
}

struct Token {
    QString text;
    int page;
    double x, y, width;
};

QList<Token> tokens(const QString& typ)
{
    QList<Token> list;
    for (const QJsonValue& value : evalTyp(typ, QStringLiteral("query(<tok>).map(m => m.value)")).toArray()) {
        const QJsonObject o = value.toObject();
        list.append({ o.value(QLatin1String("t")).toString(), o.value(QLatin1String("page")).toInt(),
                      o.value(QLatin1String("x")).toDouble(), o.value(QLatin1String("y")).toDouble(),
                      o.value(QLatin1String("w")).toDouble() });
    }
    return list;
}

// No tracked text runs into another on its line or past the margins.
void checkPlacement(const QList<Token>& list, const TypstExport::Settings& settings, const QString& name)
{
    const double pt = 72.0 / 25.4;
    const double width = (settings.landscape ? settings.pageSizeMm.height() : settings.pageSizeMm.width()) * pt;
    const double left = settings.marginsMm.left() * pt;
    const double right = width - settings.marginsMm.right() * pt;
    int outside = 0;
    int overlapping = 0;
    for (int i = 0; i < list.size(); ++i) {
        const Token& a = list.at(i);
        if (a.x < left - 0.5 || a.x + a.width > right + 0.5)
            ++outside;
        for (int j = i + 1; j < list.size(); ++j) {
            const Token& b = list.at(j);
            if (a.page == b.page && qAbs(a.y - b.y) < 4.0 && a.x < b.x + b.width - 0.5 && b.x < a.x + a.width - 0.5)
                ++overlapping;
        }
    }
    CHECK(outside == 0);
    CHECK(overlapping == 0);
    if (outside || overlapping)
        std::printf("  %s: %d outside the margins, %d overlapping\n", qPrintable(name), outside, overlapping);
}

QString markdownTable(const QStringList& header, const QList<QStringList>& rows)
{
    const auto line = [](const QStringList& cells) {
        return QStringLiteral("| ") + cells.join(QStringLiteral(" | ")) + QStringLiteral(" |\n");
    };
    QString table = line(header) + QStringLiteral("|") + QStringLiteral("---|").repeated(header.size()) + QLatin1Char('\n');
    for (const QStringList& row : rows)
        table += line(row);
    return table + QLatin1Char('\n');
}

// When a table is split, and what happens to its words.
void splitRules(const QString& dir)
{
    TypstExport::Settings narrowPage = defaultSettings();
    narrowPage.fontProfile = TypstFonts::Profile::Academic;
    narrowPage.pageSizeMm = QSizeF(148, 210);
    const auto count = [](const QList<Token>& list, const char* text) {
        int n = 0;
        for (const Token& token : list)
            n += token.text == QLatin1String(text);
        return n;
    };
    // Six columns too wide for one A5 table. `first` is the first column.
    const auto wideTable = [](const QStringList& first) {
        const QString wide = QStringLiteral("measurement");
        QList<QStringList> rows;
        for (const QString& value : first)
            rows.append({ value, wide, wide, wide, wide, wide + QStringLiteral("END") });
        return markdownTable({ QStringLiteral("HEAD"), QStringLiteral("B"), QStringLiteral("C"), QStringLiteral("D"),
                               QStringLiteral("E"), QStringLiteral("F") }, rows);
    };
    const auto build = [&](const char* name, const QString& markdown, const char* pattern) {
        const QList<Token> list = tokens(buildTyp(dir, QString::fromLatin1(name),
                                                  tracked(pattern) + typstBody(markdown), narrowPage));
        checkPlacement(list, narrowPage, QString::fromLatin1(name));
        return list;
    };

    // Distinct values identify the rows: the column is repeated in every part.
    const QList<Token> keyed = build("split-key", wideTable({ QStringLiteral("KEYA"), QStringLiteral("KEYB") }),
                                     "KEY[AB]|HEAD");
    CHECK(count(keyed, "HEAD") > 1);
    CHECK(count(keyed, "KEYA") == count(keyed, "HEAD"));

    // Repeated values do not: they appear once and every part numbers its rows.
    const QString repeated = wideTable({ QStringLiteral("SAME"), QStringLiteral("SAME") });
    const QList<Token> numbered = build("split-numbered", repeated, "SAME|HEAD|#");
    CHECK(count(numbered, "HEAD") == 1);
    CHECK(count(numbered, "SAME") == 2);
    CHECK(count(numbered, "#") > 1);

    // A long URL breaks after its separators instead of splitting the table.
    const QString url = QStringLiteral("https://example.com/") + QStringLiteral("segment/").repeated(12);
    const QList<Token> linked = build("split-url",
        markdownTable({ QStringLiteral("HEAD"), QStringLiteral("Link"), QStringLiteral("Note") },
                      { { QStringLiteral("a"), url, QStringLiteral("x") }, { QStringLiteral("b"), url, QStringLiteral("y") } }),
        "HEAD");
    CHECK(count(linked, "HEAD") == 1);

    // Merged cells cannot split: only a word wider than its column is broken.
    const QString huge = QStringLiteral("Z").repeated(90);
    const QList<Token> merged = build("split-merged",
        QStringLiteral("<table><tr><th colspan=\"2\">HEAD</th></tr><tr><td>Considerably ordinary sentences</td><td>")
            + huge + QStringLiteral("</td></tr></table>\n"),
        "HEAD|Considerably|ordinary|sentences");
    CHECK(count(merged, "Considerably") == 1);
    CHECK(count(merged, "ordinary") == 1);
    CHECK(count(merged, "sentences") == 1);
}

// Tables are sized by measuring them, on any page and in any profile.
void tableLayout(const QString& dir)
{
    QStringList years { QStringLiteral("Quarter") };
    QStringList revenue { QStringLiteral("Revenue") };
    for (int year = 14; year <= 25; ++year) {
        years << QStringLiteral("FY%1X").arg(year);
        revenue << QStringLiteral("1,234.56");
    }
    QString markdown = markdownTable(years, { revenue });
    markdown += QStringLiteral(
        "<table><tr><th>K</th><th>A1</th><th>A2</th><th>A3</th><th>A4</th><th>A5</th><th>A6</th></tr>"
        "<tr><td>v</td><td>V1</td><td>V2</td><td>V3</td><td>V4</td><td>V5</td><td>V6</td></tr>"
        "<tfoot><tr><td>F0</td><td>FOOTLONG a very long footer cell that has to be taken into account FOOTEND</td>"
        "<td>F2</td><td>F3</td><td>F4</td><td>F5</td><td>F6</td></tr></tfoot></table>\n\n");
    markdown += QStringLiteral(
        "<table><tr><th colspan=\"3\">MERGED header over three</th><th>X1</th></tr>"
        "<tr><td rowspan=\"2\">SPAN</td><td>$\\sqrt{a^2+b^2+c^2+d^2+e^2+f^2+g^2}$</td>"
        "<td><img src=\"pic.png\" alt=\"p\"></td><td>Y1</td></tr><tr><td>Z1</td><td>Z2</td><td>Z3</td></tr></table>\n\n");
    markdown += markdownTable({ QStringLiteral("Key"), QStringLiteral("Link"), QStringLiteral("Note") },
                              { { QStringLiteral("a"), QStringLiteral("https://example.com/") + QStringLiteral("very").repeated(30),
                                  QStringLiteral("SHORT") } });
    QImage picture(1600, 500, QImage::Format_RGB32);
    picture.fill(Qt::darkCyan);
    CHECK(picture.save(dir + QStringLiteral("/pic.png")));

    const QString body = tracked("FY[0-9]+X|1,234\\\\.56|Quarter|Revenue|FOOTLONG|FOOTEND|F[0-6]|V[1-6]|A[1-6]|MERGED|X1|SPAN|Y1|Z[1-3]|Key|Note|SHORT")
        + typstBody(markdown);

    struct Page {
        const char* name;
        QSizeF size;
        bool landscape;
        double side;
    };
    const Page pages[] = {
        { "a4", { 210, 297 }, false, 15 },
        { "a5", { 148, 210 }, false, 12 },
        { "a4-landscape", { 210, 297 }, true, 15 },
        { "wide-margins", { 210, 297 }, false, 55 },
    };
    for (const TypstFonts::Profile profile : { TypstFonts::Profile::Academic, TypstFonts::Profile::WindowsNative,
                                               TypstFonts::Profile::Modern, TypstFonts::Profile::TypstBuiltIn,
                                               TypstFonts::Profile::TemplateDefined }) {
        for (const Page& page : pages) {
            TypstExport::Settings settings = defaultSettings();
            settings.fontProfile = profile;
            settings.pageSizeMm = page.size;
            settings.landscape = page.landscape;
            settings.marginsMm = QMarginsF(page.side, 18, page.side, 18);
            const QString name = QStringLiteral("tables-%1-%2").arg(TypstFonts::key(profile), QLatin1String(page.name));
            const QList<Token> list = tokens(buildTyp(dir, name, body, settings));
            checkPlacement(list, settings, name);
            int values = 0;
            for (const Token& token : list)
                values += token.text == QLatin1String("1,234.56");
            CHECK(values == 12); // every column is still there
        }
    }

    splitRules(dir);

    // A wide table of short values gets equal value columns; unaligned values
    // are centered, aligned columns stay as written.
    TypstExport::Settings academic = defaultSettings();
    academic.fontProfile = TypstFonts::Profile::Academic;
    const QString answers = tracked("N[0-9]+")
        + typstBody(QStringLiteral("| Item | N1 | N2 | N3 | N4 | N5 | N6 |\n|---|---|---|---|---|--:|---|\n"
                                   "| Answer | N7 | N8 | N9 | N10 | N11 | N12 |\n"));
    const QList<Token> grid = tokens(buildTyp(dir, QStringLiteral("answers"), answers, academic));
    CHECK(grid.size() == 12);
    if (grid.size() == 12) {
        const auto center = [&grid](int i) { return grid.at(i).x + grid.at(i).width / 2; };
        const double pitch = center(1) - center(0);
        CHECK(qAbs((center(2) - center(1)) - pitch) < 0.1);
        CHECK(qAbs((center(3) - center(2)) - pitch) < 0.1);
        CHECK(qAbs(center(9) - center(3)) < 0.1);                                        // centered
        CHECK(qAbs((grid.at(4).x + grid.at(4).width) - (grid.at(10).x + grid.at(10).width)) < 0.1); // right
    }

    // Only a header gets a header rule.
    const QString stroke = tracked("CELL")
        + typstBody(QStringLiteral("<table><tr><td>CELL</td><td>b</td></tr><tr><td>c</td><td>d</td></tr></table>\n"))
        + QStringLiteral("\n#context [#metadata(repr((table.stroke)(0, 1).top.thickness))<rule>]\n");
    const QString headerless = buildTyp(dir, QStringLiteral("headerless"), stroke, academic);
    CHECK(probe(headerless, QStringLiteral("rule")).at(0).toString() == QLatin1String("0.4pt"));
    CHECK(!readText(headerless).contains(QStringLiteral("table.hline(),\n    [CELL]")));

    // A formula alone in its cell sits on the baseline of the text beside it.
    // An empty box rests on the baseline, so its position is the baseline's.
    const QString baseline = QStringLiteral(
        "#let mark = box(context { let p = here().position()\n"
        "  [#metadata((t: \"\", page: p.page, x: p.x.pt(), y: p.y.pt(), w: 0))<tok>] })\n"
        "#show regex(\"LABEL\"): it => { mark; it }\n"
        "#show math.equation: it => { mark; it }\n")
        + typstBody(QStringLiteral("| a | b |\n|---|---|\n| LABEL | $x$ |\n"));
    const QList<Token> row = tokens(buildTyp(dir, QStringLiteral("baseline"), baseline, academic));
    CHECK(row.size() == 2 && qAbs(row.at(0).y - row.at(1).y) < 0.1);
}

// Document titles and labels follow the structure of the document.
void structureRules(const QString& dir)
{
    TypstExport::Settings academic = defaultSettings();
    academic.fontProfile = TypstFonts::Profile::Academic;
    const auto seen = [](const char* text) {
        return QStringLiteral("%1 #context [#metadata(calc.round(text.size.pt(), digits: 2))<%1>]\n\n")
            .arg(QString::fromUtf8(text));
    };
    const auto size = [](const QString& typ, const char* label) {
        return probe(typ, QString::fromUtf8(label)).at(0).toDouble();
    };
    const auto heading = [&seen](const char* marks, const char* text) {
        return QString::fromLatin1(marks) + QLatin1Char(' ') + seen(text);
    };

    const QString titled = buildTyp(dir, QStringLiteral("titled"),
        heading("=", "Top") + heading("==", "Two") + heading("=====", "Five"), academic);
    CHECK(size(titled, "Top") == 18.15);
    CHECK(size(titled, "Two") == 13.97);
    CHECK(size(titled, "Five") == 11.0);

    // Not first, or not alone: an ordinary level 1 heading.
    const QString late = buildTyp(dir, QStringLiteral("late"), QStringLiteral("Intro.\n\n") + heading("=", "Late"), academic);
    CHECK(size(late, "Late") == 15.95);
    const QString chapters = buildTyp(dir, QStringLiteral("chapters"), heading("=", "One") + heading("=", "Other"), academic);
    CHECK(size(chapters, "One") == 15.95);
    // The first content wherever it lands: a heading after a page break.
    const QString broken = buildTyp(dir, QStringLiteral("broken"),
                                    QStringLiteral("#pagebreak()\n\n") + heading("=", "Second"), academic);
    CHECK(size(broken, "Second") == 18.15);

    // With numbered headings the title has no number and sections start at 1.
    const QString numbered = buildTyp(dir, QStringLiteral("numbered"),
                                      QStringLiteral("= Name\n\n== Part\n\n== Next\n"), academic);
    QString text = readText(numbered);
    CHECK(text.contains(QStringLiteral("let number-headings = false")));
    CHECK(writeText(numbered, text.replace(QStringLiteral("let number-headings = false"),
                                           QStringLiteral("let number-headings = true"))));
    const QJsonArray numbers = evalTyp(numbered, QStringLiteral(
        "query(heading).map(h => if h.numbering != none { numbering(h.numbering, ..counter(std.heading).at(h.location())) })")).toArray();
    CHECK(numbers.size() == 3 && numbers.at(0).isNull() && numbers.at(1).toString() == QLatin1String("1.")
          && numbers.at(2).toString() == QLatin1String("2."));
    CHECK(evalTyp(numbered, QStringLiteral("query(heading.where(outlined: true)).len()")).toInt() == 3);

    const QString labels = buildTyp(dir, QStringLiteral("labels"), typstBody(QStringLiteral(
        "**Method**\n\n- one\n\n"
        "**A rather long introductory label that still announces the list that follows it below**\n\n1. one\n\n"
        "**Do not delete the database.**\n\n- item\n\n"
        "**Bold paragraph**\n\nfollowed by text.\n\n"
        "**Note:** run in with text.\n\n"
        "- loose\n\n  **Inside an item**\n\n- other\n\n"
        "> **Quoted**\n>\n> - q\n\n"
        "**Data**\n\n| a |\n|---|\n| 1 |\n")), academic);
    CHECK(evalTyp(labels, QStringLiteral("query(<fastmd-lead>).len()")).toInt() == 3);
}

// "Template-defined" and custom templates get no editorial decisions.
void templateAutonomy(const QString& dir)
{
    const QString body = typstBody(QStringLiteral("= Title\n\n**Label**\n\n- one\n\n| a | b |\n|---|---|\n| 1 | 2 |\n"))
        + QStringLiteral("\n#context [#metadata((text.size.pt(), par.justify))<plain>]\n");
    const QString neutral = buildTyp(dir, QStringLiteral("neutral"), body);
    const QJsonArray plain = probe(neutral, QStringLiteral("plain")).at(0).toArray();
    CHECK(plain.at(0).toDouble() == 11.0 && plain.at(1).toBool());
    CHECK(evalTyp(neutral, QStringLiteral("query(<fastmd-lead>).len()")).toInt() == 0);
    // The converter leaves widths to the template.
    CHECK(body.contains(QStringLiteral("columns: 2,")));

    // The override the template documents, together with another body font.
    const QString edited = dir + QStringLiteral("/override.typ");
    QString custom = builtInTemplate();
    custom.replace(QStringLiteral("let number-headings = false"),
                   QStringLiteral("style = (..style, size: 13pt, justify: false)\n  let number-headings = false"));
    CHECK(custom.contains(QStringLiteral("size: 13pt")));
    CHECK(writeText(edited, TypstExport::assemble(TypstExport::settingsBlock(defaultSettings()), custom, body)));
    const QJsonArray changed = probe(edited, QStringLiteral("plain")).at(0).toArray();
    CHECK(changed.at(0).toDouble() == 13.0 && !changed.at(1).toBool());

    for (const char* name : { "3.8.9", "3.9.1", "3.10.0", "3.10.1", "c7fc4c3", "d4564d3" }) {
        const QString old = readText(QStringLiteral(FASTMD_FIXTURES_DIR "/typst/fastmd-template-%1.typ").arg(QLatin1String(name)));
        CHECK(!old.isEmpty());
        const QString path = dir + QStringLiteral("/custom-") + QLatin1String(name) + QStringLiteral(".typ");
        CHECK(writeText(path, TypstExport::assemble(TypstExport::settingsBlock(defaultSettings()), old, body)));
        const RunResult r = compileTyp(path, { QStringLiteral("--font-path"), QStringLiteral(FASTMD_SOURCE_FONTS_DIR) });
        CHECK(r.exitCode == 0);
        if (r.exitCode != 0)
            std::printf("  %s template: %s\n", name, qPrintable(r.err));
    }
    CHECK(TypstExport::isBuiltInTemplateText(
        readText(QStringLiteral(FASTMD_FIXTURES_DIR "/typst/fastmd-template-d4564d3.typ")).toUtf8(), builtInTemplate().toUtf8()));
}

// Every profile lays out the mixed sample.
void layoutRules(const QString& dir)
{
    tableLayout(dir);
    structureRules(dir);
    templateAutonomy(dir);

    QString sample = readText(QStringLiteral(FASTMD_FIXTURES_DIR "/typst/layout-sample.md"));
    sample.replace(QStringLiteral("\r\n"), QStringLiteral("\n"));
    sample.remove(QStringLiteral("![A raster chart](chart.png)"));
    sample += QStringLiteral("\n\n中文内容 ภาษาไทย مرحبا Tiếng Việt: Ễ Ổ Ậ, $\\frac{a}{b}$.\n");
    const QString body = typstBody(sample);
    for (const TypstFonts::Profile profile : { TypstFonts::Profile::Academic, TypstFonts::Profile::WindowsNative,
                                               TypstFonts::Profile::Modern, TypstFonts::Profile::TypstBuiltIn,
                                               TypstFonts::Profile::TemplateDefined }) {
        TypstExport::Settings settings = defaultSettings();
        settings.fontProfile = profile;
        const RunResult r = compileTyp(buildTyp(dir, QStringLiteral("layout-") + TypstFonts::key(profile), body, settings),
                                       { QStringLiteral("--font-path"), QStringLiteral(FASTMD_SOURCE_FONTS_DIR) });
        CHECK(r.exitCode == 0);
        if (r.exitCode != 0)
            std::printf("  layout sample: %s\n", qPrintable(r.err));
    }
}

void chemistryAndMath(const QString& dir)
{
    // mhchem notation -> what it must become inside upright(...).
    const std::pair<const char*, const char*> chemistry[] = {
        { "H2O", "\"H\"_(2)\"O\"" },
        { "SO4^2-", "\"SO\"_(4) \"\"^(2 -)" },
        { "Na+", "\"Na\"^(+)" },
        { "[Cu(NH3)4]^2+", "[\"Cu\"(\"NH\"_(3))_(4)]^(2 +)" },
        { "2 H2 + O2 -> 2 H2O", "2 thin \"H\"_(2) + \"O\"_(2) arrow.r.long 2 thin \"H\"_(2)\"O\"" },
        { "N2 + 3H2 <=> 2NH3", "\"N\"_(2) + 3 thin \"H\"_(2) harpoons.rtlb 2 thin \"NH\"_(3)" },
        { "^{227}_{90}Th+", "attach(\"Th\", tl: 227, bl: 90)^(+)" },
        { "CuSO4.5H2O", "\"CuSO\"_(4)class(\"normal\", dot.c) 5 thin \"H\"_(2)\"O\"" },
        { "CH2=CH-CH3", "\"CH\"_(2)class(\"normal\", =)\"CH\"class(\"normal\", -)\"CH\"_(3)" },
        { "BaSO4 v", "\"BaSO\"_(4) med class(\"normal\", arrow.b)" },
        { "NaCl(aq)", "\"NaCl\"\"(aq)\"" },
        { "nH2O", "italic(n) thin \"H\"_(2)\"O\"" },
    };
    QString markdown;
    for (const auto& [source, expected] : chemistry)
        markdown += QStringLiteral("$\\ce{%1}$\n\n").arg(QLatin1String(source));
    QString body = typstBody(markdown);
    for (const auto& [source, expected] : chemistry) {
        const QString typst = QStringLiteral("$upright(%1)$").arg(QLatin1String(expected));
        CHECK(body.contains(typst));
        if (!body.contains(typst))
            std::printf("  \\ce{%s}: missing %s\n", source, qPrintable(typst));
    }
    CHECK(!body.contains(QStringLiteral("\\ce")));
    body += typstBody(QStringLiteral(
        "$$\\ce{A ->[H2SO4][\\Delta] B <=>>[a] C + D ^}$$\n\n$\\pu{1.2e3 kJ mol-1}$ $\\pu{5 kJ//mol}$ "
        "$\\Delta H = \\ce{H2O} + x^2$ $\\ce{$x$ {text} C\\bond{~}D \\bar{\\nu}_e}$ $\\ce{}$ $\\ce{(((]] ^ _ -> [}$\n"));
    checkCompiles(dir, QStringLiteral("chemistry"), body);

    // Commands KaTeX knows and the converter gave up on or got wrong.
    body = typstBody(QStringLiteral(
        "$\\cfrac{1}{1+\\cfrac{1}{x}}$ $\\braket{a|b}$ $\\R \\to \\N$ $x \\bmod 2$ $37\\degree$ $\\textcolor{red}{x}$\n\n"
        "$\\xleftrightarrow[b]{a}$ $\\xRightarrow{abc}$ $\\xrightleftharpoons{k}$ $\\dbinom{n}{k}$ $\\fbox{ab}$ $\\sout{x}$\n\n"
        "$\\begin{rcases} a \\\\ b \\end{rcases}$ $\\begin{Vmatrix} a & b \\\\ c & d \\end{Vmatrix}$ "
        "$\\begin{bmatrix*}[r] 1 & -2 \\\\ -3 & 4 \\end{bmatrix*}$ $\\sqrt{\\begin{matrix} 1 \\\\ 2 \\end{matrix}}$\n\n"
        "$$\\left[\\begin{array}{cc|c} 1 & 2 & 3 \\\\ \\hline 4 & 5 & 6 \\end{array}\\right]$$\n\n"
        "$$\\left\\{\\begin{aligned} x &= \\frac12 \\\\ y &= 2 \\end{aligned}\\right.$$\n\n"
        "$$\\left.\\frac{x^2}{2}\\right|_0^1 \\tag{7}$$\n\n"
        "$$\\begin{align} a &= b \\tag{1} \\\\ c &= d \\tag{2} \\end{align}$$\n\n"
        "$$\\def\\sq#1{#1^2} \\sq{x} + \\href{https://a.example/b_c}{y} + \\overparen{AB} + \\frac{}{b}$$\n\n"
        "$\\frac{a}{\\frac{b}{c}}$ and \\\\(y^2\\\\).\n"));
    CHECK(!body.contains(QLatin1Char('`')));
    CHECK(body.contains(QStringLiteral("frac(a, b / c)"))); // not a / b / c, which is (a/b)/c
    CHECK(body.contains(QStringLiteral("delim: \"‖\"")));
    CHECK(body.contains(QStringLiteral("augment: #(hline: (1,), vline: (2,)")));
    CHECK(body.contains(QStringLiteral("numbering: _ => [$upright(\"(7)\")$]")));
    CHECK(body.contains(QStringLiteral("(1)")) && body.contains(QStringLiteral("(2)")));
    CHECK(body.contains(QStringLiteral("$y^2$")));
    checkCompiles(dir, QStringLiteral("katex"), body);

    // Not convertible: the source is shown, the document goes on.
    body = typstBody(QStringLiteral("Before $\\unknowncommand{x}$ and $\\frac{a$ after.\n"));
    CHECK(body.contains(QStringLiteral("`\\unknowncommand{x}`")));
    CHECK(body.contains(QStringLiteral("after.")));
    checkCompiles(dir, QStringLiteral("bad-math"), body);
}

void literalText(const QString& dir)
{
    const QString emoji = typstBody(QStringLiteral(
        "a:b:c id:x:value 12:34:56 https://example.org/a:b:c C:/tmp/:x:/file\n\n"
        ":rocket: :+1: :b: `:rocket:`\n\n```text\n:rocket: a:b:c\n```\n"));
    CHECK(emoji.contains(QStringLiteral("a:b:c id:x:value 12:34:56")));
    CHECK(emoji.contains(QStringLiteral("example.org/a:b:c")));
    CHECK(emoji.contains(QStringLiteral("C:/tmp/:x:/file")));
    CHECK(emoji.contains(QStringLiteral("🚀 👍 :b: `:rocket:`")));
    CHECK(emoji.contains(QStringLiteral(":rocket: a:b:c")));
    // Read as a citation, LaTeX, a line block and an example list before.
    const QString body = typstBody(QStringLiteral(
        "Ask @john about C:\\Users\\new and \\LaTeX.\n\n| not a table\n\n(@) not a list\n\n"
        "[to it](#ôn-tập-i-phần-2) [again](#setup-1)\n\n"
        "# Ôn tập I – Phần 2\n\n# Setup\n\n# Setup\n\n:folder:, :globe: :phone: :email: :rocket: `:folder:` ``a ` :globe:``\n\n    :phone:\n"));
    CHECK(body.contains(QStringLiteral("📁, 🌍 📱 ✉️ 🚀 `:folder:`")));
    CHECK(body.contains(QStringLiteral("a ` :globe:")) && body.contains(QStringLiteral(":phone:")));
    CHECK(body.contains(QStringLiteral("Ask \\@john")));
    CHECK(!body.contains(QStringLiteral("#cite")));
    CHECK(body.contains(QStringLiteral("Users\\\\new")) && body.contains(QStringLiteral("\\\\LaTeX")));
    CHECK(body.contains(QStringLiteral("| not a table")));
    CHECK(body.count(QStringLiteral("#link(")) == 2);
    checkCompiles(dir, QStringLiteral("literal"), body);
}

void htmlBlocks(const QString& dir)
{
    QString body = typstBody(QStringLiteral(
        "<table>\n<caption>Sales</caption>\n"
        "<thead><tr><th rowspan=\"2\">Region</th><th colspan=\"2\" align=\"center\">Quarter</th></tr>\n"
        "<tr><th>Q1</th><th>Q2</th></tr></thead>\n"
        "<tbody><tr><td>North <b>bold</b> $x^2$</td><td style=\"text-align: right\">10</td><td>20</td></tr>\n"
        "<tr><td>short</td></tr></tbody>\n<tfoot><tr><td>Total</td><td>1</td><td>2</td></tr></tfoot>\n</table>\n"));
    CHECK(body.contains(QStringLiteral("table.cell(rowspan: 2)[Region], table.cell(colspan: 2, align: center)[Quarter]")));
    CHECK(body.contains(QStringLiteral("[North #strong[bold] $x^2$], table.cell(align: right)[10], [20]")));
    CHECK(body.contains(QStringLiteral("[short], [], []")));
    CHECK(body.contains(QStringLiteral("table.footer([Total], [1], [2],)")));
    CHECK(body.contains(QStringLiteral("caption: [Sales]")));
    checkCompiles(dir, QStringLiteral("html-table"), body);

    body = typstBody(QStringLiteral(
        "<table><tr><td>plain</td><td><ul><li>one<li>two</ul></td></tr></table>\n\n"
        "<ol start=\"3\"><li>three</li></ol>\n\n<dl><dt>T1<dt>T2<dd>shared</dl>\n\n"
        "<details><summary>More</summary>\n\nhidden **text**\n\n</details>\n\n"
        "<p align=\"center\">middle</p>\n\n<h2 id=\"here\">Heading</h2>\n\n<blockquote>said</blockquote>\n\n"
        "<div style=\"text-align: left;\">ragged</div>\n\n<p align=\"justify\">justified</p>\n\n"
        "<figure><img src='unused.png' alt='Description'><figcaption>A <b>formatted</b> caption</figcaption></figure>\n\n"
        "<pre>a &lt; b\n  c</pre>\n\n<hr>\n\nx <span style=\"color: red\">red</span> <mark>hi</mark>\n"));
    CHECK(body.contains(QStringLiteral("#set table(fill: none)")) && body.contains(QStringLiteral("- two")));
    CHECK(body.contains(QStringLiteral("start: 3")));
    CHECK(body.contains(QStringLiteral("/ T1: #none")) && body.contains(QStringLiteral("/ T2: shared")));
    CHECK(body.contains(QStringLiteral("#strong[More]")) && body.contains(QStringLiteral("hidden #strong[text]")));
    CHECK(body.contains(QStringLiteral("#align(center)[")) && body.contains(QStringLiteral("== Heading")));
    CHECK(body.contains(QStringLiteral("#align(left)[#set par(justify: false)")));
    CHECK(body.contains(QStringLiteral("#align(left)[#set par(justify: true)")));
    CHECK(body.contains(QStringLiteral("alt: \"Description\"")) && body.contains(QStringLiteral("A #strong[formatted] caption")));
    CHECK(body.contains(QStringLiteral("a < b")) && body.contains(QStringLiteral("#divider()")));
    CHECK(body.contains(QStringLiteral("#text(fill: rgb(\"#ff0000\"))[red]")));
    CHECK(writePng(dir + QStringLiteral("/unused.png"), Qt::red));
    checkCompiles(dir, QStringLiteral("html-blocks"), body);

    // Malformed: nothing is lost and the rest of the document is unaffected.
    body = typstBody(QStringLiteral(
        "<table><tr><td>a<td>b<tr><td colspan=\"9\" rowspan=\"0\">c</table>\n\n</table></ul>\n\n"
        "<table><tr></tr></table>\n\n<table><tr><td>unclosed\n\nAfter *that*.\n"));
    for (const char* text : { "[a], [b]", "[c]", "unclosed", "After #emph[that]." })
        CHECK(body.contains(QLatin1String(text)));
    checkCompiles(dir, QStringLiteral("html-malformed"), body);
}

void definitionLists(const QString& dir)
{
    const QString body = typstBody(QStringLiteral(
        "Apple\n**Pear**\n: A fruit\n: Food\n\nA\n: first\nB\n: second\n\nText line one\nline two\n\n"
        "- [x] done\n- [ ] open\n\n> - [X] quoted\n"));
    CHECK(body.contains(QStringLiteral("/ Apple: #none")));
    CHECK(QRegularExpression(QStringLiteral(R"(/ #strong\[Pear\]: #block\[\s*A fruit\s+Food\s*\])")).match(body).hasMatch());
    CHECK(body.contains(QStringLiteral("/ A: first")) && body.contains(QStringLiteral("/ B: second")));
    CHECK(QRegularExpression(QStringLiteral("Text line one[\\s\\\\]+line two")).match(body).hasMatch());
    CHECK(body.contains(QStringLiteral("☑ done")) && body.contains(QStringLiteral("☐ open"))
          && body.contains(QStringLiteral("☑ quoted")));
    checkCompiles(dir, QStringLiteral("definitions"), body);
}

void mermaidDiagrams(const QString& scratchPath)
{
    const QString out = scratchPath + QStringLiteral("/mermaid/out");
    QDir().mkpath(out);
    TypstExport::Job job;
    job.markdown = QStringLiteral(
        "# Diagrams\n\n```mermaid\nflowchart LR\n  A[\"One\"] --> B{Two}\n```\n\n"
        "- in a list\n\n  ```mermaid\n  sequenceDiagram\n    Alice->>Bob: Hi\n  ```\n\n"
        "```mermaid\nflowchart LR\n  A[\"One\"] --> B{Two}\n```\n\n"
        "```mermaid\nflowchart LR\n  A --> ]][[\n```\n\n"
        "```mermaid\nflowchart TD\n%1```\n\n```js\nlet mermaid = 1;\n```\n\nThe end $\\ce{H2O}$.\n")
        .arg([] {
            QString chain;
            for (int i = 0; i < 40; ++i)
                chain += QStringLiteral("  N%1 --> N%2\n").arg(i).arg(i + 1);
            return chain;
        }());
    job.pdfPath = out + QStringLiteral("/Report.pdf");
    job.compilerPath = g_typst;
    job.templateText = builtInTemplate();
    job.settings = defaultSettings();
    QString error;
    QStringList warnings;
    CHECK(TypstExport::run(job, &error, &warnings));
    if (!error.isEmpty())
        std::printf("  mermaid: %s\n", qPrintable(error));
    const QString typ = readText(out + QStringLiteral("/Report.typ"));
    if (warnings.size() == 1 && warnings.first().contains(QStringLiteral("WebView2"))) {
        ++skipped;
        std::printf("SKIP Mermaid diagrams: no WebView2 Runtime\n");
        CHECK(typ.count(QStringLiteral("lang: \"mermaid\"")) == 5);
        return;
    }
    CHECK(warnings.size() == 1); // the invalid one
    CHECK(!typ.contains(QStringLiteral("fastmd-mermaid:")));
    static const QRegularExpression imageRe(QStringLiteral(
        R"re(#image\("(Report\.assets/diagram-\d+\.pdf)", width: ([\d.]+)pt, alt: "Mermaid diagram: )re"));
    QStringList paths;
    double widest = 0;
    for (auto it = imageRe.globalMatch(typ); it.hasNext();) {
        const QRegularExpressionMatch match = it.next();
        paths << match.captured(1);
        widest = qMax(widest, match.captured(2).toDouble());
    }
    CHECK(paths.size() == 4);
    CHECK(paths.size() == 4 && paths.at(0) == paths.at(2)); // drawn once
    CHECK(widest > 0 && widest <= job.settings.pageSizeMm.width() * 72 / 25.4);
    paths.removeDuplicates();
    CHECK(paths.size() == 3);
    for (const QString& path : paths) {
        QFile file(out + QLatin1Char('/') + path);
        CHECK(file.open(QIODevice::ReadOnly));
        const QByteArray pdf = file.readAll();
        CHECK(pdf.startsWith("%PDF"));
        CHECK(pdf.count("/Type /Page\n") + pdf.count("/Type /Page ") + pdf.count("/Type /Page/") <= 1);
        CHECK(!pdf.contains("/Subtype /Image")); // vector
    }
    CHECK(typ.contains(QStringLiteral("#strong[Mermaid diagram error] <fastmd-callout-title>")));
    CHECK(typ.contains(QStringLiteral("A --> ]][[")));
    CHECK(typ.contains(QStringLiteral("let mermaid = 1;")) && typ.contains(QStringLiteral("The end")));

    // The .typ and its assets work on their own, in another folder.
    const QString moved = scratchPath + QStringLiteral("/mermaid/moved");
    CHECK(QDir().rename(out, moved));
    CHECK(QFile::remove(moved + QStringLiteral("/Report.pdf")));
    const RunResult r = compileTyp(moved + QStringLiteral("/Report.typ"));
    CHECK(r.exitCode == 0);
    if (r.exitCode != 0)
        std::printf("  mermaid standalone: %s\n", qPrintable(r.err));
}

// More nodes than the converter lets a filter change: the block by block route.
void largeDocument()
{
    QString markdown = QStringLiteral("[to the end](#the-end)[^n]\n\n");
    const QString paragraph = QStringLiteral("a b c d e ").repeated(100) + QStringLiteral("\n\n");
    for (int i = 0; i < 1700; ++i)
        markdown += paragraph;
    markdown += QStringLiteral("<table><tr><th>H</th></tr>\n<tr><td>cell <b>x</b></td></tr></table>\n\n"
                               "$$\\ce{H2O}$$\n\n[ref][later]\n\n# The end\n\n[later]: https://a.example\n\n[^n]: Note.\n");
    QString error;
    QString body;
    CHECK(ExportManager::markdownToTypstBody(markdown, TypstExport::luaFilterPath(), &body, &error));
    if (!error.isEmpty())
        std::printf("  large document: %s\n", qPrintable(error));
    CHECK(body.size() > 1600000);
    CHECK(body.contains(QStringLiteral("#link(<the-end>)[to the end]#footnote[Note.")));
    CHECK(body.contains(QStringLiteral("[cell #strong[x]]")));
    CHECK(body.contains(QStringLiteral("$ upright(\"H\"_(2)\"O\") $")));
    CHECK(body.contains(QStringLiteral("#link(\"https://a.example\")[ref]")));
    CHECK(body.trimmed().endsWith(QStringLiteral("<the-end>")));
}

// Each Font profile through the real pipeline: the resolved profile is the
// one written, and the result recompiles with FastMD's fonts and no font
// warnings. Kept for visual inspection with FASTMD_TYPST_TEST_KEEP.
void fontProfileExports(const QString& scratchPath, const QString& keep)
{
    using TypstFonts::Profile;
    const QString outDir = scratchPath + QStringLiteral("/profiles");
    QDir().mkpath(outDir);
    TypstExport::Job base;
    base.markdown = typographyMarkdown();
    base.documentPath = outDir + QStringLiteral("/Typography.md");
    base.compilerPath = g_typst;
    base.templateText = builtInTemplate();
    base.settings = defaultSettings();
    base.settings.headerFooter.headerEnabled = true;
    base.settings.headerFooter.header[HeaderFooterOptions::Left] = QStringLiteral("Báo cáo – {file}");
    base.settings.headerFooter.header[HeaderFooterOptions::Right] = QStringLiteral("Thứ Hai");
    base.settings.headerFooter.footerEnabled = true;
    base.settings.headerFooter.footer[HeaderFooterOptions::Center] = QStringLiteral("Trang {page} / {pages}");
    base.settings.lang = TypstExport::documentLanguage(base.markdown);
    CHECK(base.settings.lang == QStringLiteral("vi"));

    const TypstFonts::Listing listing = TypstFonts::availableFamilies(g_typst, base.fontDir);
    CHECK(listing.ok);
    CHECK(listing.families.contains(QStringLiteral("stix two text"))
          && listing.families.contains(QStringLiteral("stix two math"))
          && listing.families.contains(QStringLiteral("source sans 3")));
    CHECK(listing.families.contains(QStringLiteral("libertinus serif"))
          && listing.families.contains(QStringLiteral("new computer modern math"))
          && listing.families.contains(QStringLiteral("dejavu sans mono")));
    const TypstFonts::Listing again = TypstFonts::availableFamilies(g_typst, base.fontDir);
    CHECK(again.ok && again.cached && again.families == listing.families);
    CHECK(!TypstFonts::availableFamilies(g_typst, base.fontDir, true).cached);

    const QStringList withFonts { QStringLiteral("--font-path"), QDir::toNativeSeparators(base.fontDir) };
    for (const Profile profile : { Profile::Automatic, Profile::Academic, Profile::WindowsNative, Profile::Modern,
                                   Profile::TypstBuiltIn, Profile::TemplateDefined }) {
        TypstExport::Job job = base;
        job.fontProfile = profile;
        const QString name = QStringLiteral("Typography-") + TypstFonts::key(profile);
        job.pdfPath = outDir + QLatin1Char('/') + name + QStringLiteral(".pdf");
        QString error;
        QStringList warnings;
        const bool ok = TypstExport::run(job, &error, &warnings);
        CHECK(ok);
        if (!ok)
            std::printf("  %s: %s\n", qPrintable(name), qPrintable(error));
        const QString typ = readText(outDir + QLatin1Char('/') + name + QStringLiteral(".typ"));
        const TypstFonts::Resolution expected = TypstFonts::resolve(profile, listing.families);
        if (profile == Profile::TemplateDefined) {
            CHECK(typ.contains(QStringLiteral("  fonts: none,")));
        } else {
            CHECK(typ.contains(QStringLiteral("profile: \"%1\",").arg(TypstFonts::key(expected.used))));
        }
        // Official Typst 0.13+ embeds New Computer Modern: no variant needed.
        if (profile == Profile::TypstBuiltIn) {
            CHECK(!expected.compatibility);
            CHECK(typ.contains(QStringLiteral("serif: (\"New Computer Modern\", ")));
        }
        CHECK(warnings.isEmpty() == expected.note.isEmpty());
        std::printf("  %s -> %s\n", qPrintable(TypstFonts::key(profile)), qPrintable(TypstFonts::key(expected.used)));
        const RunResult r = compileTyp(outDir + QLatin1Char('/') + name + QStringLiteral(".typ"), withFonts);
        CHECK(r.exitCode == 0);
        CHECK(!r.err.contains(QStringLiteral("unknown font family")));
        if (!r.err.isEmpty())
            std::printf("  %s recompile: %s\n", qPrintable(name), qPrintable(r.err));
        if (!keep.isEmpty()) {
            QDir().mkpath(keep);
            for (const QString& suffix : { QStringLiteral(".pdf"), QStringLiteral(".typ") }) {
                QFile::remove(keep + QLatin1Char('/') + name + suffix);
                QFile::copy(outDir + QLatin1Char('/') + name + suffix, keep + QLatin1Char('/') + name + suffix);
            }
        }
    }
    CHECK(TypstFonts::resolve(Profile::Automatic, listing.families).used == Profile::Academic);
}

std::pair<bool, TypstFonts::Profile> resolveWith(TypstFonts::Profile profile, const QString& fontDir,
                                                 QString* error, QString* note)
{
    TypstExport::Job job;
    job.compilerPath = g_typst;
    job.fontDir = fontDir;
    job.fontProfile = profile;
    const bool ok = TypstExport::resolveFonts(job, error, note);
    return { ok, job.settings.fontProfile };
}

// Fallback and diagnostics against the real compiler, with Typst's own
// switches hiding system and then embedded fonts.
void fontFallbackWithHiddenFonts()
{
    using TypstFonts::Profile;
    const QString bundled = TypstFonts::bundledFontDir();
    QString error;
    QString note;
    const auto restore = [] {
        qunsetenv("TYPST_IGNORE_EMBEDDED_FONTS");
        qunsetenv("TYPST_IGNORE_SYSTEM_FONTS");
        TypstFonts::clearCache();
    };
    qputenv("TYPST_IGNORE_SYSTEM_FONTS", "true");
    TypstFonts::clearCache();
    // Typst 0.13 has no TYPST_IGNORE_* variables: nothing can be hidden there.
    const TypstFonts::Listing probe = TypstFonts::availableFamilies(g_typst, QString(), true);
    if (!probe.ok || probe.families.contains(QStringLiteral("cambria"))) {
        ++skipped;
        std::printf("SKIP hidden-font fallback cases: this Typst ignores TYPST_IGNORE_SYSTEM_FONTS\n");
        restore();
        return;
    }

    // Only Typst's embedded fonts and FastMD's: Academic is complete.
    auto [ok, used] = resolveWith(Profile::Automatic, bundled, &error, &note);
    CHECK(ok && used == Profile::Academic && note.isEmpty());
    // Windows fonts hidden: the explicit choice falls back and says why.
    std::tie(ok, used) = resolveWith(Profile::WindowsNative, bundled, &error, &note);
    CHECK(ok && used == Profile::Academic);
    CHECK(note.contains(QStringLiteral("Windows Native")) && note.contains(QStringLiteral("Cambria")));
    // FastMD's folder missing too: Typst Built-in, silently for Automatic.
    note.clear();
    std::tie(ok, used) = resolveWith(Profile::Automatic, QString(), &error, &note);
    CHECK(ok && used == Profile::TypstBuiltIn && note.isEmpty());
    std::tie(ok, used) = resolveWith(Profile::Academic, QString(), &error, &note);
    CHECK(ok && used == Profile::TypstBuiltIn && note.contains(QStringLiteral("STIX Two Text")));

    // No embedded fonts either: a clear error, while Template-defined needs
    // no profile and runs no discovery.
    qputenv("TYPST_IGNORE_EMBEDDED_FONTS", "true");
    TypstFonts::clearCache();
    error.clear();
    std::tie(ok, used) = resolveWith(Profile::Automatic, QString(), &error, &note);
    CHECK(!ok && error.contains(QStringLiteral("No complete font profile")));
    error.clear();
    std::tie(ok, used) = resolveWith(Profile::TemplateDefined, QString(), &error, &note);
    CHECK(ok && used == Profile::TemplateDefined && error.isEmpty());
    restore();
}

// A program that cannot list fonts is a discovery failure, not missing
// fonts; a compiler that is gone is reported as missing.
void fontDiscoveryFailures(const QTemporaryDir& scratch)
{
    const QString fake = scratch.filePath(QStringLiteral("fonts-fake/typst.exe"));
    QDir().mkpath(QFileInfo(fake).absolutePath());
    QFile::copy(QStringLiteral("C:/Windows/System32/where.exe"), fake);
    TypstExport::Job job;
    job.compilerPath = fake;
    QString error;
    QString note;
    bool missing = true;
    CHECK(!TypstExport::resolveFonts(job, &error, &note, &missing));
    CHECK(!missing && error.contains(QStringLiteral("could not list the fonts")));
    job.compilerPath = scratch.filePath(QStringLiteral("nothing/typst.exe"));
    CHECK(!TypstExport::resolveFonts(job, &error, &note, &missing));
    CHECK(missing);
}

// Opt-in: FASTMD_TYPST_TEST_DOC=<file.md> FASTMD_TYPST_TEST_OUT=<dir> runs only
// this: a real document through the Professional PDF pipeline, leaving the
// .typ/.pdf there. QT_LOGGING_RULES="fastmd.typst*.debug=true" prints the time
// of each stage; FASTMD_TYPST_TEST_REPEAT=<n> exports n times,
// FASTMD_TYPST_TEST_PROFILE=<key> picks a Font profile.
void realDocumentExport(const QString& markdownPath, const QString& outDir)
{
    QDir().mkpath(outDir);
    TypstExport::Job job;
    job.markdown = readText(markdownPath).replace(QStringLiteral("\r\n"), QStringLiteral("\n"));
    job.documentPath = markdownPath;
    job.pdfPath = outDir + QStringLiteral("/Real.pdf");
    job.compilerPath = g_typst;
    job.templateText = builtInTemplate();
    job.settings = defaultSettings();
    job.settings.lang = TypstExport::documentLanguage(job.markdown);
    if (qEnvironmentVariableIsSet("FASTMD_TYPST_TEST_PROFILE"))
        job.fontProfile = TypstFonts::fromKey(qEnvironmentVariable("FASTMD_TYPST_TEST_PROFILE"));
    QString error;
    QStringList warnings;
    bool ok = false;
    for (int n = qMax(1, qEnvironmentVariableIntValue("FASTMD_TYPST_TEST_REPEAT")); n > 0; --n) {
        QElapsedTimer timer;
        timer.start();
        warnings.clear();
        ok = TypstExport::run(job, &error, &warnings);
        std::printf("  exported in %lld ms\n", timer.elapsed());
    }
    CHECK(ok);
    if (!ok)
        std::printf("  real document: %s\n", qPrintable(error));
    for (const QString& warning : warnings)
        std::printf("  warning: %s\n", qPrintable(warning));
    CHECK(QFileInfo(outDir + QStringLiteral("/Real.pdf")).size() > 1000);
    CHECK(QFileInfo(outDir + QStringLiteral("/Real.typ")).isFile());
}

void remoteImageExport(const QString& dir)
{
    QTcpServer server;
    CHECK(server.listen(QHostAddress::LocalHost));
    if (!server.isListening())
        return;
    QImage image(80, 40, QImage::Format_RGB32);
    image.fill(Qt::red);
    QByteArray png;
    QBuffer buffer(&png);
    CHECK(buffer.open(QIODevice::WriteOnly) && image.save(&buffer, "PNG"));
    const QString base = QStringLiteral("http://127.0.0.1:%1").arg(server.serverPort());
    QHash<QByteArray, int> requests;
    std::atomic_bool cancel{false};
    QObject::connect(&server, &QTcpServer::newConnection, &server, [&] {
        auto* socket = server.nextPendingConnection();
        QObject::connect(socket, &QTcpSocket::disconnected, socket, &QObject::deleteLater);
        QObject::connect(socket, &QTcpSocket::readyRead, socket, [&, socket] {
            if (!socket->canReadLine())
                return;
            const auto path = socket->readLine().split(' ').value(1);
            socket->readAll();
            ++requests[path];
            if (path == "/slow") {
                cancel.store(true);
                return;
            }
            if (path == "/redirect?a=b")
                socket->write("HTTP/1.1 302 Found\r\nLocation: /image?x=1&y=2\r\nContent-Length: 0\r\n\r\n");
            else if (path == "/unsafe")
                socket->write("HTTP/1.1 302 Found\r\nLocation: file:///C:/image.png\r\nContent-Length: 0\r\n\r\n");
            else if (path == "/large")
                socket->write("HTTP/1.1 200 OK\r\nContent-Length: 8388609\r\n\r\n");
            else if (path == "/image?x=1&y=2" || path.startsWith("/signed"))
                socket->write("HTTP/1.1 200 OK\r\nContent-Type: application/octet-stream\r\n\r\n" + png);
            else
                socket->write("HTTP/1.1 200 OK\r\nContent-Type: image/png\r\n\r\n<html>Not an image</html>");
            socket->disconnectFromHost();
        });
    });

    TypstExport::Job job;
    job.pdfPath = dir + QStringLiteral("/Remote.pdf");
    job.compilerPath = g_typst;
    job.templateText = builtInTemplate();
    job.settings = defaultSettings();
    job.markdown = QStringLiteral(
        "Image: <IMG ALT='logo &#38; text' SRC='%1/image?x=1&amp;y=2' WIDTH='120' HEIGHT='120'>.\n\n"
        "![Same reference](%1/image?x=1&y=2#fragment)\n\n"
        "<img src=%1/redirect?a=b height=48 alt=redirected>\n\n"
        "![Invalid](%1/invalid) ![Invalid twice](%1/invalid) ![Unsafe](%1/unsafe) ![Large](%1/large)\n\n"
        "![Credentials](%2/credentials)\n\n"
        "```typst\n#image(\"%1/literal\")\n```\n")
        .arg(base, QString(base).replace(QStringLiteral("//"), QStringLiteral("//user:pass@")));
    job.markdown += QStringLiteral("\n![Signed](<") + base
        + QStringLiteral("/signed%2Fa%20b?sig=ab%2Bcd%3D&u=%23x%26y>)\n");
    QString error;
    QStringList warnings;
    CHECK(TypstExport::run(job, &error, &warnings));
    if (!error.isEmpty())
        qWarning().noquote() << error;
    const QString typPath = dir + QStringLiteral("/Remote.typ");
    const QString typ = readText(typPath);
    CHECK(typ.contains(QStringLiteral("image(\"Remote.assets/image.png\", width: 1.250in, height: 1.250in, fit: \"contain\", alt: \"logo & text\")")));
    CHECK(typ.count(QStringLiteral("image(\"Remote.assets/image.png\"")) == 2);
    CHECK(typ.contains(QStringLiteral("image(\"Remote.assets/image-2.png\", height: 0.500in")));
    CHECK(typ.contains(QStringLiteral("[Image: ") + base + QStringLiteral("/invalid]")));
    CHECK(typ.contains(QStringLiteral("#image(\"") + base + QStringLiteral("/literal\")")));
    CHECK(!typ.contains(QStringLiteral("fastmd-remote:")) && !typ.contains(QStringLiteral("user:pass")));
    CHECK(!warnings.join(QLatin1Char('\n')).contains(QStringLiteral("user:pass")));
    CHECK(requests.value("/image?x=1&y=2") == 2);
    CHECK(requests.value("/redirect?a=b") == 1 && requests.value("/invalid") == 1);
    CHECK(requests.value("/large") == 1 && requests.value("/unsafe") == 1);
    // Escapes in a web address reach the server as written.
    CHECK(requests.value("/signed%2Fa%20b?sig=ab%2Bcd%3D&u=%23x%26y") == 1);
    CHECK(!requests.contains("/credentials") && !requests.contains("/literal"));
    CHECK(warnings.size() == 4);
    CHECK(QImage(dir + QStringLiteral("/Remote.assets/image.png")).size() == QSize(80, 40));

    job.markdown = QStringLiteral("![Slow](%1/slow)").arg(base);
    CHECK(!TypstExport::run(job, &error, nullptr, nullptr, &cancel));
    CHECK(cancel.load() && requests.value("/slow") == 1);
    CHECK(readText(typPath) == typ);
    CHECK(QFileInfo(job.pdfPath).size() > 1000);
    server.close();
    CHECK(compileTyp(typPath).exitCode == 0);
}

void fullExport(const QString& scratchPath, const QString& keep)
{
    const QString docDir = scratchPath + QStringLiteral("/export/doc");
    const QString outDir = scratchPath + QStringLiteral("/export/out");
    QDir().mkpath(outDir);
    CHECK(writePng(docDir + QStringLiteral("/images/chart.png"), QColor(0x2f, 0x6f, 0xb5), 480, 240));
    CHECK(writePng(scratchPath + QStringLiteral("/export/shared/logo.png"), QColor(0xb5, 0x4a, 0x2f), 64, 64));
    CHECK(writeText(docDir + QStringLiteral("/diagram.svg"),
                    QStringLiteral("<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"60\" height=\"20\">"
                                   "<rect width=\"60\" height=\"20\" fill=\"#3a7\"/></svg>")));
    const QString markdown = sampleMarkdown();
    CHECK(writeText(docDir + QStringLiteral("/Report.md"), markdown));

    TypstExport::Job job;
    job.markdown = markdown;
    job.documentPath = docDir + QStringLiteral("/Report.md");
    job.pdfPath = outDir + QStringLiteral("/Report.pdf");
    job.compilerPath = g_typst;
    job.templateText = builtInTemplate();
    job.settings = defaultSettings();
    job.settings.headerFooter.headerEnabled = true;
    job.settings.headerFooter.header[HeaderFooterOptions::Left] = QStringLiteral("{file}");
    job.settings.headerFooter.header[HeaderFooterOptions::Right] = QStringLiteral("{date}");
    job.settings.headerFooter.footerEnabled = true;
    job.settings.headerFooter.footer[HeaderFooterOptions::Center] = QStringLiteral("Page {page} of {pages}");
    job.settings.context = HeaderFooter::makeContext(QStringLiteral("Report.md"), QStringLiteral("Ôn tập học kỳ I"),
                                                     QDateTime(QDate(2026, 12, 19), QTime(9, 30)));
    job.settings.title = job.settings.context.title;
    job.settings.authors = { QStringLiteral("Tổ Toán") };
    job.settings.lang = TypstExport::documentLanguage(markdown);
    CHECK(job.settings.lang == QStringLiteral("vi"));
    CHECK(job.fontProfile == TypstFonts::Profile::Automatic);
    CHECK(!job.fontDir.isEmpty());

    QString error;
    QStringList warnings;
    bool compilerMissing = true;
    const bool ok = TypstExport::run(job, &error, &warnings, &compilerMissing);
    CHECK(ok);
    CHECK(!compilerMissing);
    if (!ok)
        std::printf("  export: %s\n", qPrintable(error));
    CHECK(QFileInfo(outDir + QStringLiteral("/Report.pdf")).size() > 1000);
    const QString typ = readText(outDir + QStringLiteral("/Report.typ"));
    CHECK(typ.startsWith(QStringLiteral("// Written by FastMD")));
    CHECK(typ.contains(QStringLiteral("#let fastmd-template(settings, body)")));
    CHECK(typ.contains(QStringLiteral("#show: fastmd-template.with(fastmd-settings)")));
    CHECK(typ.contains(QStringLiteral("image(\"Report.assets/chart.png\"")));
    CHECK(typ.contains(QStringLiteral("image(\"Report.assets/logo.png\"")));
    CHECK(typ.contains(QStringLiteral("image(\"Report.assets/diagram.svg\"")));
    CHECK(QFileInfo(outDir + QStringLiteral("/Report.assets/chart.png")).isFile());
    CHECK(typ.contains(QStringLiteral("#pagebreak()")));
    CHECK(typ.contains(QStringLiteral("cases(")));
    CHECK(!typ.contains(QStringLiteral("../")));
    // Automatic resolves to Academic (bundled fonts) and no path to FastMD's
    // font folder is written into the source.
    CHECK(typ.contains(QStringLiteral("profile: \"academic\",")));
    CHECK(!typ.contains(QStringLiteral("typst/fonts")) && !typ.contains(QStringLiteral("typst\\\\fonts")));
    CHECK(warnings.isEmpty());
    if (!warnings.isEmpty())
        std::printf("  warnings: %s\n", qPrintable(warnings.join(QStringLiteral(" | "))));
    // Nothing temporary is left behind.
    const QStringList leftovers = QDir(outDir).entryList(QDir::AllEntries | QDir::Hidden | QDir::NoDotAndDotDot);
    CHECK(leftovers == QStringList({ QStringLiteral("Report.assets"), QStringLiteral("Report.pdf"),
                                     QStringLiteral("Report.typ") }));
    if (leftovers.size() != 3)
        std::printf("  left: %s\n", qPrintable(leftovers.join(QStringLiteral(", "))));

    // Exporting next to the document keeps relative paths and needs no assets
    // except the image from outside that folder.
    TypstExport::Job sameFolder = job;
    sameFolder.pdfPath = docDir + QStringLiteral("/Report.pdf");
    warnings.clear();
    CHECK(TypstExport::run(sameFolder, &error, &warnings));
    const QString sameTyp = readText(docDir + QStringLiteral("/Report.typ"));
    CHECK(sameTyp.contains(QStringLiteral("image(\"images/chart.png\"")));
    CHECK(sameTyp.contains(QStringLiteral("image(\"diagram.svg\"")));
    CHECK(sameTyp.contains(QStringLiteral("image(\"Report.assets/logo.png\"")));

    // A failing compile leaves the existing outputs untouched.
    const QByteArray pdfBefore = [&] {
        QFile f(outDir + QStringLiteral("/Report.pdf"));
        return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
    }();
    const std::atomic_bool cancelled{true};
    CHECK(!TypstExport::run(job, &error, nullptr, nullptr, &cancelled));
    TypstExport::Job inaccessible = job;
    inaccessible.pdfPath = job.pdfPath + QStringLiteral("/Report.pdf");
    CHECK(!TypstExport::run(inaccessible, &error, nullptr));
    CHECK(error.contains(QStringLiteral("Could not write")));
    TypstExport::Job broken = job;
    broken.templateText += QStringLiteral("\n#let broken = (\n");
    error.clear();
    CHECK(!TypstExport::run(broken, &error, nullptr));
    CHECK(error.contains(QStringLiteral("Report.typ:")));
    CHECK(!error.contains(QStringLiteral(".fastmd-export-")));
    QFile pdfAfter(outDir + QStringLiteral("/Report.pdf"));
    CHECK(pdfAfter.open(QIODevice::ReadOnly) && pdfAfter.readAll() == pdfBefore);
    CHECK(QDir(outDir).entryList(QDir::AllEntries | QDir::Hidden | QDir::NoDotAndDotDot).size() == 3);

    // A compiler that no longer exists is reported as missing.
    TypstExport::Job gone = job;
    gone.compilerPath = scratchPath + QStringLiteral("/nothing/typst.exe");
    CHECK(!TypstExport::run(gone, &error, nullptr, &compilerMissing));
    CHECK(compilerMissing);

    // The exported .typ compiles on its own after the workspace is gone. With
    // FastMD's font folder (and no system fonts at all) the Academic profile
    // is complete: no font warnings.
    const QString moved = scratchPath + QStringLiteral("/moved");
    QDir().mkpath(moved + QStringLiteral("/Report.assets"));
    QFile::copy(outDir + QStringLiteral("/Report.typ"), moved + QStringLiteral("/Report.typ"));
    for (const QString& name : QDir(outDir + QStringLiteral("/Report.assets")).entryList(QDir::Files))
        QFile::copy(outDir + QStringLiteral("/Report.assets/") + name, moved + QStringLiteral("/Report.assets/") + name);
    QDir(scratchPath + QStringLiteral("/export")).removeRecursively();
    const QStringList bundledOnly { QStringLiteral("--ignore-system-fonts"), QStringLiteral("--font-path"),
                                    QDir::toNativeSeparators(TypstFonts::bundledFontDir()) };
    RunResult r = compileTyp(moved + QStringLiteral("/Report.typ"), bundledOnly);
    CHECK(r.exitCode == 0);
    CHECK(!r.err.contains(QStringLiteral("unknown font family")));
    if (r.exitCode != 0 || !r.err.isEmpty())
        std::printf("  recompile: %s\n", qPrintable(r.err));

    // On a computer without FastMD's fonts it still compiles: each role falls
    // back to the Typst Built-in family (Typst names the missing ones).
    r = compileTyp(moved + QStringLiteral("/Report.typ"), { QStringLiteral("--ignore-system-fonts") });
    CHECK(r.exitCode == 0);
    if (r.exitCode != 0)
        std::printf("  without fonts: %s\n", qPrintable(r.err));
    QFile::rename(moved + QStringLiteral("/Report.pdf"), moved + QStringLiteral("/Embedded.pdf"));
    r = compileTyp(moved + QStringLiteral("/Report.typ"), bundledOnly);
    CHECK(r.exitCode == 0);

    // The Typst Built-in profile needs nothing but Typst.
    QString embeddedOnly = readText(moved + QStringLiteral("/Report.typ"));
    const QRegularExpression fontsRe(QStringLiteral(R"(  fonts: \((.|\n)*?\n  \),\n)"));
    CHECK(fontsRe.match(embeddedOnly).hasMatch());
    embeddedOnly.replace(fontsRe, QStringLiteral("  fonts: ")
                                      + TypstExport::fontsEntry(TypstFonts::Profile::TypstBuiltIn)
                                      + QStringLiteral(",\n"));
    CHECK(embeddedOnly.contains(QStringLiteral("profile: \"typst-built-in\",")));
    writeText(moved + QStringLiteral("/BuiltIn.typ"), embeddedOnly);
    r = compileTyp(moved + QStringLiteral("/BuiltIn.typ"), { QStringLiteral("--ignore-system-fonts") });
    CHECK(r.exitCode == 0);
    CHECK(!r.err.contains(QStringLiteral("unknown font family")));
    if (!r.err.isEmpty())
        std::printf("  embedded fonts: %s\n", qPrintable(r.err));

    if (!keep.isEmpty()) {
        QDir().mkpath(keep);
        for (const QString& name : { QStringLiteral("Report.pdf"), QStringLiteral("Report.typ"),
                                     QStringLiteral("Embedded.pdf"), QStringLiteral("BuiltIn.pdf") }) {
            QFile::remove(keep + QLatin1Char('/') + name);
            QFile::copy(moved + QLatin1Char('/') + name, keep + QLatin1Char('/') + name);
        }
        QDir().mkpath(keep + QStringLiteral("/Report.assets"));
        for (const QString& name : QDir(moved + QStringLiteral("/Report.assets")).entryList(QDir::Files)) {
            QFile::remove(keep + QStringLiteral("/Report.assets/") + name);
            QFile::copy(moved + QStringLiteral("/Report.assets/") + name, keep + QStringLiteral("/Report.assets/") + name);
        }
        // Landscape Letter with custom margins and only a page number.
        TypstExport::Settings landscape = defaultSettings();
        landscape.pageSizeMm = QSizeF(215.9, 279.4);
        landscape.landscape = true;
        landscape.marginsMm = QMarginsF(30, 10, 30, 10);
        landscape.headerFooter.footerEnabled = true;
        landscape.headerFooter.footer[HeaderFooterOptions::Right] = QStringLiteral("{page} / {pages}");
        landscape.lang = QStringLiteral("vi");
        const QString body = typstBody(sampleMarkdown(false));
        const QString lt = buildTyp(keep, QStringLiteral("Landscape"), body, landscape);
        CHECK(compileTyp(lt).exitCode == 0);
    }
}

} // namespace

int main(int argc, char* argv[])
{
    if (QDir(QStringLiteral(FASTMD_QT_PLATFORMS_DIR)).exists(QStringLiteral("qoffscreen.dll")))
        qputenv("QT_QPA_PLATFORM_PLUGIN_PATH", QStringLiteral(FASTMD_QT_PLATFORMS_DIR).toLocal8Bit());
    qputenv("QT_QPA_PLATFORM", "offscreen");
    if (argc == 2 && QByteArray(argv[1]) == "--sleep") {
        QThread::sleep(10);
        return 0;
    }
    QGuiApplication app(argc, argv);
    for (bool cancelled : { false, true }) {
        QProcess child;
        ConverterProcess::Job processJob;
        CHECK(processJob.configure(child));
        child.start(QCoreApplication::applicationFilePath(), { QStringLiteral("--sleep") });
        const std::atomic_bool cancel{cancelled};
        bool timedOut = false;
        CHECK(!ConverterProcess::waitForProcessBounded(child, 5000, cancelled ? 5000 : 100, &cancel, &timedOut));
        CHECK(timedOut == !cancelled);
        CHECK(child.state() == QProcess::NotRunning);
    }
    QCoreApplication::setOrganizationName(QStringLiteral("FastMDTests"));
    QCoreApplication::setApplicationName(QStringLiteral("TypstExportTest"));
    QTemporaryDir scratch;
    QTemporaryDir settingsDir;
    CHECK(scratch.isValid() && settingsDir.isValid());
    if (!scratch.isValid() || !settingsDir.isValid())
        return 1;
    QSettings::setDefaultFormat(QSettings::IniFormat);
    QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, settingsDir.path());

    versionParsing();
    discoveryAndCache(scratch);
    settingsDictionary();
    fontProfiles();
    outputPathsAndPackages();
    imageSizes();
    imageRewriting(scratch);
    publication(scratch);
    templates(scratch);

    g_typst = TypstCompiler::discover().path;
    if (g_typst.isEmpty()) {
        ++skipped;
        std::printf("SKIP real compiles: no Typst %s or later found\n",
                    qPrintable(TypstCompiler::minimumVersion()));
    } else {
        std::printf("  Typst: %s\n", qPrintable(QDir::toNativeSeparators(g_typst)));
        if (qEnvironmentVariableIsSet("FASTMD_TYPST_TEST_DOC") && qEnvironmentVariableIsSet("FASTMD_TYPST_TEST_OUT")) {
            realDocumentExport(qEnvironmentVariable("FASTMD_TYPST_TEST_DOC"), qEnvironmentVariable("FASTMD_TYPST_TEST_OUT"));
            PdfExportHost::shutdown();
            std::printf("%d checks, %d failures, %d skipped\n", checks, failures, skipped);
            return failures ? 1 : 0;
        }
        const QString dir = scratch.filePath(QStringLiteral("regression"));
        QDir().mkpath(dir);
        md2pdfRegressionCases(dir);
        elementRendering(dir);
        chemistryAndMath(dir);
        literalText(dir);
        htmlBlocks(dir);
        definitionLists(dir);
        layoutRules(dir);
        mermaidDiagrams(scratch.path());
        largeDocument();
        fullExport(scratch.path(), qEnvironmentVariable("FASTMD_TYPST_TEST_KEEP"));
        remoteImageExport(dir);
        fontProfileExports(scratch.path(), qEnvironmentVariable("FASTMD_TYPST_TEST_KEEP"));
        fontFallbackWithHiddenFonts();
        fontDiscoveryFailures(scratch);
        PdfExportHost::shutdown();
    }

    std::printf("%d checks, %d failures, %d skipped\n", checks, failures, skipped);
    return failures ? 1 : 0;
}
