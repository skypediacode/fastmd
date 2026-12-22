// End-to-end coverage of the document-converter exports (DOCX, EPUB, ODT, RTF,
// LaTeX, Plain Text) through ExportManager::exportViaConverter -- the same
// preprocessing, bundled converter, arguments and post-processing the GUI uses.
// The bundled tools/weavon and export-styling assets must sit beside the test
// executable, which the FastMD target's POST_BUILD steps provide.
//
// FASTMD_EXPORT_OUTPUT_DIR, when set, receives a copy of every output so they
// can be inspected or compared by hand. FASTMD_EXPORT_PERF_DOCUMENT names a
// Markdown file to time through the pipeline (skipped when unset).

#include "BundledToolVersions.h"
#include "AppShutdown.h"
#include "ExportManager.h"
#include "ExportFormats.h"

#include <QCoreApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QImage>
#include <QProcess>
#include <QRegularExpression>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTemporaryDir>
#include <QXmlStreamReader>
#include <QtTest>
#include <QtConcurrentRun>

#include <QtCore/private/qzipreader_p.h>

namespace {

struct Format {
    const char* label;
    const char* extension;
    const char* writer;
    QStringList args;
};

// The arguments MainWindow passes for each Export As command.
QList<Format> formats()
{
    return {
        { "DOCX", ".docx", "", {} },
        { "EPUB", ".epub", "", ExportFormats::byId(QStringLiteral("epub"))->args },
        { "ODT", ".odt", "", {} },
        { "RTF", ".rtf", "", ExportFormats::byId(QStringLiteral("rtf"))->args },
        { "LaTeX", ".tex", "", ExportFormats::byId(QStringLiteral("latex"))->args },
        { "TXT", ".txt", "plain", {} },
        { "Typst", ".typ", "typst", ExportFormats::byId(QStringLiteral("typst"))->args },
    };
}

const Format& formatFor(const QList<Format>& all, const QString& label)
{
    for (const Format& f : all)
        if (QLatin1String(f.label) == label)
            return f;
    return all.first();
}

QHash<QString, QByteArray> readZip(const QString& path)
{
    QHash<QString, QByteArray> entries;
    QZipReader reader(path);
    for (const auto& info : reader.fileInfoList())
        if (info.isFile)
            entries.insert(info.filePath, reader.fileData(info.filePath));
    return entries;
}

QByteArray readFile(const QString& path)
{
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
}

void writeText(const QString& path, const QString& text)
{
    QFile f(path);
    QVERIFY(f.open(QIODevice::WriteOnly));
    const QByteArray bytes = text.toUtf8();
    QCOMPARE(f.write(bytes), bytes.size());
}

void writePng(const QString& path, const QColor& color)
{
    QImage image(24, 16, QImage::Format_RGB32);
    image.fill(color);
    QVERIFY(image.save(path, "PNG"));
}

// The text of an RTF file with \uN escapes decoded, so Vietnamese can be
// searched for directly.
QString rtfText(const QByteArray& rtf)
{
    static const QRegularExpression unicodeEscape(QStringLiteral(R"(\\u(-?\d+) ?\??)"));
    QString text = QString::fromLatin1(rtf);
    QString out;
    qsizetype last = 0;
    auto it = unicodeEscape.globalMatch(text);
    while (it.hasNext()) {
        const auto m = it.next();
        out += text.mid(last, m.capturedStart() - last);
        int code = m.captured(1).toInt();
        if (code < 0) code += 65536;
        out += QChar(code);
        last = m.capturedEnd();
    }
    out += text.mid(last);
    return out;
}

QString fixtureMarkdown()
{
    return QStringLiteral(
        "# Tiêu đề chính — Main Heading\n"
        "\n"
        "Paragraph with **bold**, *italic*, <mark>highlighted words</mark> and "
        "Tiếng Việt: Xin chào thế giới. MARKER_ALPHA\n"
        "\n"
        "> [!NOTE]\n"
        "> Callout body MARKER_CALLOUT\n"
        "\n"
        "- Level one\n"
        "  - Level two MARKER_NESTED\n"
        "\n"
        "1. First\n"
        "2. Second\n"
        "\n"
        "| Cột A | Column B |\n"
        "|-------|----------|\n"
        "| ô 1   | cell MARKER_TABLE |\n"
        "\n"
        "Footnote here[^fn].\n"
        "\n"
        "[^fn]: Footnote text MARKER_FOOTNOTE.\n"
        "\n"
        "Inline math $a^2 + b^2 = c^2$ in text.\n"
        "\n"
        "Line directly before display math\n"
        "$$\n"
        "\\int_0^1 x\\,dx = \\frac{1}{2}\n"
        "$$\n"
        "Line directly after display math MARKER_AFTERMATH\n"
        "\n"
        "![Red local](red.png)\n"
        "\n"
        "![Blue svg](blue.svg)\n"
        "\n"
        "![Green relative](sub/green.png)\n"
        "\n"
        "<div style=\"break-after: page;\"></div>\n"
        "\n"
        "## Second section MARKER_B\n"
        "\n"
        "```python\n"
        "price = \"$$not math$$\"\n"
        "```\n");
}

} // namespace

class ConverterExportTest : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase();
    void bundledConverterIdentity();
    void allFormatsThroughPipeline();
    void epubTitleAndPrivacy();
    void epubTitleMetadataEscapes();
    void odtDisplayMath();
    void odtHighlight();
    void remoteImages();
    void encodedImagePaths();
    void minimalDocuments();
    void largeDocument();
    void timedDocument();
    void cancelledRtfPreservesDestination();
    void typstExport();
    void registryMatchesBundledConverter();
    void registryFormatsWriteTheirOwnFormat();
    void extensionResolution_data();
    void extensionResolution();
    void formatSelectionResolution_data();
    void formatSelectionResolution();
    void conflictResolution();
    void failedConversionKeepsDestination();

private:
    bool exportTo(const QString& label, const QString& markdown, const QString& docPath,
                  const QString& outPath);
    void keep(const QString& path);
    void assertNoPrivatePaths(const QString& label, const QString& outPath);

    QTemporaryDir m_root;
    QString m_docDir;
    QString m_docPath;
    QString m_outDir;
    QList<Format> m_formats;
};

void ConverterExportTest::initTestCase()
{
    QVERIFY(m_root.isValid());
    m_formats = formats();
    m_docDir = m_root.filePath(QStringLiteral("Thư mục có dấu cách"));
    m_outDir = m_root.filePath(QStringLiteral("Đầu ra"));
    QVERIFY(QDir().mkpath(m_docDir + QStringLiteral("/sub")));
    QVERIFY(QDir().mkpath(m_outDir));
    m_docPath = m_docDir + QStringLiteral("/Tài liệu thử nghiệm.md");
    writeText(m_docPath, fixtureMarkdown());
    writePng(m_docDir + QStringLiteral("/red.png"), Qt::red);
    writePng(m_docDir + QStringLiteral("/sub/green.png"), Qt::green);
    writeText(m_docDir + QStringLiteral("/blue.svg"),
              QStringLiteral("<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"20\" height=\"20\">"
                             "<rect width=\"20\" height=\"20\" fill=\"blue\"/></svg>"));
}

bool ConverterExportTest::exportTo(const QString& label, const QString& markdown,
                                   const QString& docPath, const QString& outPath)
{
    const Format& f = formatFor(m_formats, label);
    return ExportManager::exportViaConverter(markdown, outPath, docPath,
                                             QString::fromLatin1(f.writer), label, f.args);
}

void ConverterExportTest::keep(const QString& path)
{
    const QString dir = qEnvironmentVariable("FASTMD_EXPORT_OUTPUT_DIR");
    if (dir.isEmpty())
        return;
    QDir().mkpath(dir);
    const QString target = QDir(dir).filePath(QFileInfo(path).fileName());
    QFile::remove(target);
    QFile::copy(path, target);
}

// Nothing the converter writes may name FastMD's temporary input, the temp
// folder or the folder the document lives in.
void ConverterExportTest::assertNoPrivatePaths(const QString& label, const QString& outPath)
{
    QList<QPair<QString, QByteArray>> parts;
    if (outPath.endsWith(QStringLiteral(".docx")) || outPath.endsWith(QStringLiteral(".epub"))
        || outPath.endsWith(QStringLiteral(".odt"))) {
        const auto entries = readZip(outPath);
        QVERIFY2(!entries.isEmpty(), qPrintable(label + QStringLiteral(": unreadable archive")));
        for (auto it = entries.cbegin(); it != entries.cend(); ++it)
            parts.append({ it.key(), it.value() });
    } else {
        parts.append({ QFileInfo(outPath).fileName(), readFile(outPath) });
    }
    const QStringList needles = {
        QStringLiteral(".fastmd_export"),
        QStringLiteral("fastmd_meta"),
        QDir::toNativeSeparators(QDir::tempPath()),
        QDir::tempPath(),
        QDir::toNativeSeparators(m_docDir),
        m_docDir,
        QDir::toNativeSeparators(QDir::homePath()),
    };
    for (const auto& part : parts) {
        const QString text = outPath.endsWith(QStringLiteral(".rtf")) ? rtfText(part.second)
                                                                      : QString::fromUtf8(part.second);
        for (const QString& needle : needles) {
            QVERIFY2(!text.contains(needle, Qt::CaseInsensitive),
                     qPrintable(QStringLiteral("%1: %2 contains %3").arg(label, part.first, needle)));
        }
    }
}

void ConverterExportTest::bundledConverterIdentity()
{
    const QString converter = ExportManager::converterExecutablePath();
    QVERIFY2(!converter.isEmpty(), "tools/weavon/weavon.exe is not beside the test executable");
    QCOMPARE(QFileInfo(converter).fileName(), QStringLiteral("weavon.exe"));
    QVERIFY(QDir::fromNativeSeparators(converter).endsWith(QStringLiteral("/tools/weavon/weavon.exe")));

    // The Pandoc-compatible interface also reports the Pandoc version it
    // follows; the bundled release must be identified by its own version.
    QProcess p;
    p.start(converter, { QStringLiteral("--compat=pandoc"), QStringLiteral("--version") });
    QVERIFY(p.waitForFinished(10000));
    const QString firstLine = QString::fromUtf8(p.readAllStandardOutput()).section(QLatin1Char('\n'), 0, 0);
    QVERIFY2(firstLine.startsWith(QStringLiteral("weavon %1 ").arg(QStringLiteral(FASTMD_WEAVON_VERSION))),
             qPrintable(firstLine));

    QVERIFY(!QFileInfo::exists(QCoreApplication::applicationDirPath() + QStringLiteral("/tools/pandoc")));
    QVERIFY(QFileInfo::exists(ExportManager::docxReferenceDocPath()));
    QVERIFY(QFileInfo::exists(ExportManager::odtReferenceDocPath()));
}

void ConverterExportTest::allFormatsThroughPipeline()
{
    const QString markdown = fixtureMarkdown();
    const QStringList order = { QStringLiteral("MARKER_ALPHA"), QStringLiteral("MARKER_CALLOUT"),
        QStringLiteral("MARKER_NESTED"), QStringLiteral("MARKER_TABLE"),
        QStringLiteral("MARKER_AFTERMATH"), QStringLiteral("MARKER_B") };
    auto checkOrder = [&](const QString& label, const QString& text) {
        qsizetype last = -1;
        for (const QString& marker : order) {
            const qsizetype at = text.indexOf(marker);
            QVERIFY2(at > last, qPrintable(QStringLiteral("%1: %2 missing or out of order").arg(label, marker)));
            QCOMPARE(text.count(marker), 1);
            last = at;
        }
    };

    for (const Format& f : std::as_const(m_formats)) {
        const QString label = QString::fromLatin1(f.label);
        const QString out = m_outDir + QStringLiteral("/Kết quả ") + label + QString::fromLatin1(f.extension);
        QVERIFY2(exportTo(label, markdown, m_docPath, out), qPrintable(label));
        QVERIFY(QFileInfo(out).size() > 0);
        keep(out);
        assertNoPrivatePaths(label, out);
    }

    // DOCX: reference styles, native equations, footnotes, images, tables.
    {
        const auto docx = readZip(m_outDir + QStringLiteral("/Kết quả DOCX.docx"));
        const QString doc = QString::fromUtf8(docx.value(QStringLiteral("word/document.xml")));
        const QString styles = QString::fromUtf8(docx.value(QStringLiteral("word/styles.xml")));
        checkOrder(QStringLiteral("DOCX"), doc);
        QVERIFY(doc.contains(QStringLiteral("Tiêu đề chính")));
        QVERIFY(doc.contains(QStringLiteral("Xin chào thế giới")));
        QVERIFY(doc.contains(QStringLiteral("w:val=\"Heading1\"")));
        QVERIFY(doc.contains(QStringLiteral("w:val=\"Heading2\"")));
        QVERIFY(doc.contains(QStringLiteral("<m:oMath")));
        QVERIFY(doc.contains(QStringLiteral("<m:oMathPara")));
        QVERIFY(doc.contains(QStringLiteral("w:tblStyle w:val=\"Table\"")));
        QVERIFY(doc.contains(QStringLiteral("highlighted words")));
        QVERIFY(doc.contains(QStringLiteral("$$not math$$")));
        // The bundled reference document gives tables a bordered grid.
        const qsizetype tableStyle = styles.indexOf(QStringLiteral("w:styleId=\"Table\""));
        QVERIFY(tableStyle >= 0);
        QVERIFY(styles.indexOf(QStringLiteral("w:tblBorders"), tableStyle) > tableStyle);
        QVERIFY(QString::fromUtf8(docx.value(QStringLiteral("word/footnotes.xml"))).contains(QStringLiteral("MARKER_FOOTNOTE")));
        int images = 0;
        for (auto it = docx.cbegin(); it != docx.cend(); ++it)
            if (it.key().startsWith(QStringLiteral("word/media/")))
                ++images;
        QVERIFY2(images >= 3, qPrintable(QString::number(images)));
    }

    // ODT: reference styles, patched table borders, formulas, images.
    {
        const auto odt = readZip(m_outDir + QStringLiteral("/Kết quả ODT.odt"));
        const QString content = QString::fromUtf8(odt.value(QStringLiteral("content.xml")));
        checkOrder(QStringLiteral("ODT"), content);
        QVERIFY(content.contains(QStringLiteral("Xin chào thế giới")));
        QVERIFY(content.contains(QStringLiteral("0.5pt solid #D0D7DE")));
        QVERIFY(content.contains(QStringLiteral("FastMDCenteredMath")));
        QVERIFY(content.contains(QStringLiteral("$$not math$$")));
        QVERIFY(content.contains(QStringLiteral("<text:span text:style-name=\"Highlighted\">highlighted words</text:span>")));
        QVERIFY(QString::fromUtf8(odt.value(QStringLiteral("styles.xml"))).contains(QStringLiteral("FastMDCenteredMath")));
        int pictures = 0, formulas = 0;
        for (auto it = odt.cbegin(); it != odt.cend(); ++it) {
            if (it.key().startsWith(QStringLiteral("Pictures/"))) ++pictures;
            if (it.key().endsWith(QStringLiteral("/content.xml")) && it.key().startsWith(QStringLiteral("Formula"))) ++formulas;
        }
        QVERIFY(pictures >= 3);
        QCOMPARE(formulas, 2);
    }

    // EPUB: stylesheet, images, navigation, content.
    {
        const auto epub = readZip(m_outDir + QStringLiteral("/Kết quả EPUB.epub"));
        QString body;
        int images = 0;
        bool fastmdCss = false;
        for (auto it = epub.cbegin(); it != epub.cend(); ++it) {
            if (it.key().startsWith(QStringLiteral("EPUB/text/"))) body += QString::fromUtf8(it.value());
            if (it.key().startsWith(QStringLiteral("EPUB/media/"))) ++images;
            if (it.key().endsWith(QStringLiteral(".css")) && it.value().contains("FastMD EPUB stylesheet")) fastmdCss = true;
        }
        checkOrder(QStringLiteral("EPUB"), body);
        QVERIFY(fastmdCss);
        QVERIFY(images >= 3);
        QVERIFY(body.contains(QStringLiteral("<math")));
        QVERIFY(body.contains(QStringLiteral("MARKER_FOOTNOTE")));
        QVERIFY(QString::fromUtf8(epub.value(QStringLiteral("EPUB/nav.xhtml"))).contains(QStringLiteral("Second section")));
    }

    // RTF: FastMD template, table grid, mark highlight, page break, images.
    {
        const QByteArray raw = readFile(m_outDir + QStringLiteral("/Kết quả RTF.rtf"));
        const QString rtf = rtfText(raw);
        QVERIFY(raw.startsWith("{\\rtf1"));
        checkOrder(QStringLiteral("RTF"), rtf);
        QVERIFY(rtf.contains(QStringLiteral("Segoe UI")));
        QVERIFY(rtf.contains(QStringLiteral("Xin chào thế giới")));
        QVERIFY(rtf.contains(QStringLiteral("\\brdrcf3")));
        QVERIFY(rtf.contains(QStringLiteral("\\highlight")));
        QVERIFY(rtf.contains(QStringLiteral("\\page")));
        QVERIFY(rtf.contains(QStringLiteral("MARKER_FOOTNOTE")));
        QCOMPARE(rtf.count(QStringLiteral("\\pngblip")), 2); // red.png, sub/green.png
        // SVG cannot be embedded in RTF (as before); its placeholder must not
        // name a private folder.
        QVERIFY(rtf.contains(QStringLiteral("[image: media/blue.svg]")));
    }

    // LaTeX: FastMD header, page break, math.
    {
        const QString tex = QString::fromUtf8(readFile(m_outDir + QStringLiteral("/Kết quả LaTeX.tex")));
        checkOrder(QStringLiteral("LaTeX"), QString(tex).replace(QStringLiteral("\\_"), QStringLiteral("_")));
        QVERIFY(tex.contains(QStringLiteral("\\documentclass")));
        QVERIFY(tex.contains(QStringLiteral("FastMDLink")));
        QVERIFY(tex.contains(QStringLiteral("\\newpage")));
        QVERIFY(tex.contains(QStringLiteral("\\int_0^1")));
        QVERIFY(tex.contains(QStringLiteral("Xin chào thế giới")));
        QVERIFY(tex.contains(QStringLiteral("\\includegraphics")));
    }

    // Plain text.
    {
        // Plain text is wrapped at 72 columns.
        const QString txt = QString::fromUtf8(readFile(m_outDir + QStringLiteral("/Kết quả TXT.txt"))).simplified();
        checkOrder(QStringLiteral("TXT"), txt);
        QVERIFY(txt.contains(QStringLiteral("Xin chào thế giới")));
        QVERIFY(txt.contains(QStringLiteral("MARKER_FOOTNOTE")));
    }

    // Typst: standalone source, native math/table/image, page break.
    {
        const QString typ = QString::fromUtf8(readFile(m_outDir + QStringLiteral("/Kết quả Typst.typ")));
        checkOrder(QStringLiteral("Typst"), QString(typ).replace(QStringLiteral("\\_"), QStringLiteral("_")));
        QVERIFY(typ.contains(QStringLiteral("#show: doc =>")) || typ.contains(QStringLiteral("#let conf(")));
        QVERIFY(typ.contains(QStringLiteral("= Tiêu đề chính")));
        QVERIFY(typ.contains(QStringLiteral("Xin chào thế giới")));
        QVERIFY(typ.contains(QStringLiteral("$a^2 + b^2 = c^2$")));
        QVERIFY(typ.contains(QStringLiteral("integral_0^1")) || typ.contains(QStringLiteral("int_0^1")));
        QVERIFY(typ.contains(QStringLiteral("#table(")));
        QVERIFY(typ.contains(QStringLiteral("#pagebreak()")));
        QVERIFY(typ.contains(QStringLiteral("image(\"red.png\"")));
        QVERIFY(typ.contains(QStringLiteral("#footnote[")));
    }

    // Temporary inputs are cleaned up.
    const QStringList leftovers = QDir(m_docDir).entryList({ QStringLiteral(".fastmd_export_*") },
                                                           QDir::Files | QDir::Hidden);
    QVERIFY2(leftovers.isEmpty(), qPrintable(leftovers.join(QLatin1Char(','))));
}

void ConverterExportTest::typstExport()
{
    const QString out = m_outDir + QStringLiteral("/dedicated.typ");
    QVERIFY(exportTo(QStringLiteral("Typst"), fixtureMarkdown(), m_docPath, out));
    const QByteArray raw = readFile(out);
    QVERIFY(raw.size() > 0);
    // Source text, not a compiled document.
    QVERIFY(!raw.startsWith("%PDF"));
    QVERIFY(!raw.startsWith("PK"));
    assertNoPrivatePaths(QStringLiteral("Typst"), out);
}

void ConverterExportTest::registryMatchesBundledConverter()
{
    QProcess p;
    p.start(ExportManager::converterExecutablePath(),
            { QStringLiteral("--compat=pandoc"), QStringLiteral("--list-output-formats") });
    QVERIFY(p.waitForFinished(10000));
    const QStringList writers = QString::fromUtf8(p.readAllStandardOutput()).split(QRegularExpression(QStringLiteral("\\s+")), Qt::SkipEmptyParts);
    QSet<QString> ids;
    for (const ExportFormats::Format& f : ExportFormats::all()) {
        QVERIFY2(!ids.contains(f.id), qPrintable(f.id));
        ids.insert(f.id);
        QVERIFY2(writers.contains(f.writer), qPrintable(f.id + QStringLiteral(": unknown writer ") + f.writer));
        QVERIFY(!f.extensions.isEmpty());
        for (const QString& ext : f.extensions)
            QCOMPARE(ext, ext.toLower());
    }
    // PDF and HTML keep their dedicated commands.
    QVERIFY(!ExportFormats::byId(QStringLiteral("pdf")));
    QVERIFY(!ExportFormats::byId(QStringLiteral("html")));
}

// Every registry format must write its own format: check the content, not
// the extension.
void ConverterExportTest::registryFormatsWriteTheirOwnFormat()
{
    const QString markdown = QStringLiteral(
        "# Tiêu đề MARKERH\n\nBody text MARKER_BODY with $x^2$.\n\n"
        "| A | B |\n|---|---|\n| 1 | 2 |\n");
    const QHash<QString, QByteArray> signature = {
        { QStringLiteral("epub"), "application/epub+zip" },
        { QStringLiteral("plain"), "MARKER_BODY" },
        { QStringLiteral("rtf"), "{\\rtf1" },
        { QStringLiteral("odt"), "application/vnd.oasis.opendocument.text" },
        { QStringLiteral("latex"), "\\documentclass" },
        { QStringLiteral("typst"), "= Tiêu đề MARKERH" },
        { QStringLiteral("docx"), "<w:document" },
        { QStringLiteral("fodt"), "<office:document " },
        { QStringLiteral("asciidoc"), "== Tiêu đề MARKERH" },
        { QStringLiteral("rst"), "==========" },
        { QStringLiteral("org"), "* Tiêu đề MARKERH" },
        { QStringLiteral("mediawiki"), "= Tiêu đề MARKERH =" },
        { QStringLiteral("textile"), "h1(#" },
        { QStringLiteral("djot"), "# Tiêu đề MARKERH" },
        { QStringLiteral("gfm"), "# Tiêu đề MARKERH" },
        { QStringLiteral("docbook"), "http://docbook.org/ns/docbook" },
        { QStringLiteral("jats"), "JATS" },
        { QStringLiteral("opml"), "<opml" },
        { QStringLiteral("texinfo"), "\\input texinfo" },
        { QStringLiteral("context"), "\\starttext" },
        { QStringLiteral("fb2"), "<FictionBook" },
        { QStringLiteral("icml"), "<Document " },
        { QStringLiteral("jira"), "h1." },
    };
    for (const ExportFormats::Format& f : ExportFormats::all()) {
        QVERIFY2(signature.contains(f.id), qPrintable(f.id + QStringLiteral(": no content signature")));
        const QString out = m_outDir + QStringLiteral("/registry-") + f.id + QLatin1Char('.') + f.extensions.first();
        QVERIFY2(ExportManager::exportViaConverter(markdown, out, QString(), f.writer, f.label, f.args),
                 qPrintable(f.id));
        QByteArray content = readFile(out);
        if (content.startsWith("PK")) {
            const auto zip = readZip(out);
            content.clear();
            for (auto it = zip.cbegin(); it != zip.cend(); ++it)
                if (!it.key().contains(QLatin1Char('/')) || it.key() == QStringLiteral("word/document.xml"))
                    content += it.value();
        }
        QVERIFY2(content.contains(signature.value(f.id)),
                 qPrintable(f.id + QStringLiteral(": missing ") + QString::fromUtf8(signature.value(f.id))));
        // Not the Markdown source, and no leftover converter staging.
        if (f.id != QStringLiteral("gfm"))
            QVERIFY2(!content.contains("|---|"), qPrintable(f.id));
    }
    QVERIFY(QDir(m_outDir).entryList({ QStringLiteral(".fastmd-export-*") },
                                     QDir::Dirs | QDir::Hidden | QDir::NoDotAndDotDot).isEmpty());
}

void ConverterExportTest::extensionResolution_data()
{
    using S = ExportFormats::Resolution::Status;
    QTest::addColumn<QString>("path");
    QTest::addColumn<int>("status");
    QTest::addColumn<QString>("formatId");
    QTest::addColumn<QString>("expectedPath");

    QTest::newRow("typ") << "C:/out/a.typ" << int(S::Ok) << "typst" << "C:/out/a.typ";
    QTest::newRow("typst alias") << "C:/out/a.typst" << int(S::Ok) << "typst" << "C:/out/a.typst";
    QTest::newRow("uppercase") << "C:/out/A.TYP" << int(S::Ok) << "typst" << "C:/out/A.TYP";
    QTest::newRow("mixed case") << "C:/out/A.Org" << int(S::Ok) << "org" << "C:/out/A.Org";
    QTest::newRow("latex alias") << "C:/out/a.latex" << int(S::Ok) << "latex" << "C:/out/a.latex";
    QTest::newRow("text alias") << "C:/out/a.TEXT" << int(S::Ok) << "plain" << "C:/out/a.TEXT";
    QTest::newRow("adoc alias") << "C:/out/a.adoc" << int(S::Ok) << "asciidoc" << "C:/out/a.adoc";
    QTest::newRow("md") << "C:/out/a.md" << int(S::Ok) << "gfm" << "C:/out/a.md";
    QTest::newRow("dotted name") << "C:/out/v1.2.org" << int(S::Ok) << "org" << "C:/out/v1.2.org";
    QTest::newRow("no extension") << "C:/out/a" << int(S::NeedFormat) << "" << "";
    QTest::newRow("trailing dot") << "C:/out/a." << int(S::NeedFormat) << "" << "";
    QTest::newRow("unsupported") << "C:/out/a.xyz" << int(S::Unsupported) << "" << "";
    QTest::newRow("ambiguous xml") << "C:/out/a.xml" << int(S::Ambiguous) << "" << "";
    QTest::newRow("ambiguous XML upper") << "C:/out/a.XML" << int(S::Ambiguous) << "" << "";
    QTest::newRow("html is dedicated") << "C:/out/a.html" << int(S::Dedicated) << "" << "";
    QTest::newRow("pdf is dedicated") << "C:/out/a.PDF" << int(S::Dedicated) << "" << "";
}

void ConverterExportTest::extensionResolution()
{
    QFETCH(QString, path);
    QFETCH(int, status);
    QFETCH(QString, formatId);
    QFETCH(QString, expectedPath);
    // "All Files": only the extension decides.
    const auto r = ExportFormats::resolve(path, nullptr);
    QCOMPARE(int(r.status), status);
    if (status == int(ExportFormats::Resolution::Status::Ok)) {
        QVERIFY(r.format);
        QCOMPARE(r.format->id, formatId);
        QCOMPARE(r.path, expectedPath);
    } else {
        QVERIFY(!r.format);
        QVERIFY(r.path.isEmpty());
        QVERIFY(!ExportFormats::describeFailure(r).isEmpty());
    }
    if (status == int(ExportFormats::Resolution::Status::Ambiguous))
        QVERIFY(r.candidates.size() > 1);
}

void ConverterExportTest::formatSelectionResolution_data()
{
    using S = ExportFormats::Resolution::Status;
    QTest::addColumn<QString>("selectedId");
    QTest::addColumn<QString>("path");
    QTest::addColumn<int>("status");
    QTest::addColumn<QString>("expectedPath");

    QTest::newRow("append default") << "typst" << "C:/out/a" << int(S::Ok) << "C:/out/a.typ";
    QTest::newRow("append default, dotted") << "org" << "C:/out/Report 1.2" << int(S::Ok) << "C:/out/Report 1.2.org";
    QTest::newRow("unknown ext appended") << "rst" << "C:/out/a.final" << int(S::Ok) << "C:/out/a.final.rst";
    QTest::newRow("matching ext") << "typst" << "C:/out/a.typ" << int(S::Ok) << "C:/out/a.typ";
    QTest::newRow("alias matches") << "typst" << "C:/out/a.TYPST" << int(S::Ok) << "C:/out/a.TYPST";
    QTest::newRow("shared ext, selected wins") << "jats" << "C:/out/a.xml" << int(S::Ok) << "C:/out/a.xml";
    QTest::newRow("conflict") << "typst" << "C:/out/a.odt" << int(S::Conflict) << "";
    QTest::newRow("conflict upper") << "typst" << "C:/out/a.DOCX" << int(S::Conflict) << "";
    QTest::newRow("conflict ambiguous ext") << "typst" << "C:/out/a.xml" << int(S::Conflict) << "";
    QTest::newRow("html redirected") << "typst" << "C:/out/a.html" << int(S::Dedicated) << "";
}

void ConverterExportTest::formatSelectionResolution()
{
    QFETCH(QString, selectedId);
    QFETCH(QString, path);
    QFETCH(int, status);
    QFETCH(QString, expectedPath);
    const ExportFormats::Format* selected = ExportFormats::byId(selectedId);
    QVERIFY(selected);
    const auto r = ExportFormats::resolve(path, selected);
    QCOMPARE(int(r.status), status);
    if (status == int(ExportFormats::Resolution::Status::Ok)) {
        QCOMPARE(r.format, selected);
        QCOMPARE(r.path, expectedPath);
    } else if (status == int(ExportFormats::Resolution::Status::Conflict)) {
        QCOMPARE(r.format, selected);
        QVERIFY(r.path.isEmpty());
    }
}

void ConverterExportTest::conflictResolution()
{
    const ExportFormats::Format* typst = ExportFormats::byId(QStringLiteral("typst"));
    const QString path = QStringLiteral("C:/out/report.odt");
    const auto conflict = ExportFormats::resolve(path, typst);
    QCOMPARE(conflict.status, ExportFormats::Resolution::Status::Conflict);
    QVERIFY(conflict.extensionFormat);
    QCOMPARE(conflict.extensionFormat->id, QStringLiteral("odt"));

    const auto asExtension = ExportFormats::resolveConflictAsExtension(conflict, path);
    QCOMPARE(asExtension.status, ExportFormats::Resolution::Status::Ok);
    QCOMPARE(asExtension.format->id, QStringLiteral("odt"));
    QCOMPARE(asExtension.path, path);

    const auto asSelected = ExportFormats::resolveConflictAsSelected(conflict, path);
    QCOMPARE(asSelected.status, ExportFormats::Resolution::Status::Ok);
    QCOMPARE(asSelected.format->id, QStringLiteral("typst"));
    QCOMPARE(asSelected.path, QStringLiteral("C:/out/report.odt.typ"));

    // An extension shared by several formats has no single "extension format".
    QVERIFY(!ExportFormats::resolve(QStringLiteral("C:/out/a.xml"), typst).extensionFormat);
}

// A converter failure reports false and leaves an existing file untouched,
// never replacing it with partial output.
void ConverterExportTest::failedConversionKeepsDestination()
{
    const QString out = m_outDir + QStringLiteral("/keep.typ");
    writeText(out, QStringLiteral("ORIGINAL"));
    QVERIFY(!ExportManager::exportViaConverter(QStringLiteral("# x\n"), out, QString(),
                                               QStringLiteral("no-such-writer"), QStringLiteral("Bogus"), {}));
    QCOMPARE(readFile(out), QByteArray("ORIGINAL"));
    QVERIFY(QDir(m_outDir).entryList({ QStringLiteral(".fastmd-export-*") },
                                     QDir::Dirs | QDir::Hidden | QDir::NoDotAndDotDot).isEmpty());
}

void ConverterExportTest::epubTitleAndPrivacy()
{
    auto titles = [](const QString& path) {
        const auto epub = readZip(path);
        static const QRegularExpression dcTitle(QStringLiteral("<dc:title[^>]*>([^<]*)<"));
        static const QRegularExpression navTitle(QStringLiteral("<title>([^<]*)</title>"));
        return qMakePair(dcTitle.match(QString::fromUtf8(epub.value(QStringLiteral("EPUB/content.opf")))).captured(1),
                         navTitle.match(QString::fromUtf8(epub.value(QStringLiteral("EPUB/nav.xhtml")))).captured(1));
    };

    // Saved document without a title: its file name.
    const QString saved = m_outDir + QStringLiteral("/saved.epub");
    QVERIFY(exportTo(QStringLiteral("EPUB"), QStringLiteral("Body text.\n"), m_docPath, saved));
    QCOMPARE(titles(saved).first, QStringLiteral("Tài liệu thử nghiệm"));
    QCOMPARE(titles(saved).second, QStringLiteral("Tài liệu thử nghiệm"));
    assertNoPrivatePaths(QStringLiteral("EPUB saved"), saved);

    // Unsaved document: the exported file's name.
    const QString unsaved = m_outDir + QStringLiteral("/Ghi chú [nháp] $x$ (1) _a_.epub");
    QVERIFY(exportTo(QStringLiteral("EPUB"), QStringLiteral("Body text.\n"), QString(), unsaved));
    QCOMPARE(titles(unsaved).first, QStringLiteral("Ghi chú [nháp] $x$ (1) _a_"));
    QCOMPARE(titles(unsaved).second, QStringLiteral("Ghi chú [nháp] $x$ (1) _a_"));
    assertNoPrivatePaths(QStringLiteral("EPUB unsaved"), unsaved);

    // A title in the document's own metadata wins.
    const QString own = m_outDir + QStringLiteral("/own.epub");
    QVERIFY(exportTo(QStringLiteral("EPUB"),
                     QStringLiteral("---\ntitle: Own Title\n---\n\nBody text.\n"), m_docPath, own));
    QCOMPARE(titles(own).first, QStringLiteral("Own Title"));
    QCOMPARE(titles(own).second, QStringLiteral("Own Title"));
}

void ConverterExportTest::epubTitleMetadataEscapes()
{
    QCOMPARE(ExportManager::epubTitleMetadata(QStringLiteral("Plain")),
             QStringLiteral("---\ntitle: \"Plain\"\n---\n"));
    QCOMPARE(ExportManager::epubTitleMetadata(QStringLiteral("a_b [c]")),
             QStringLiteral("---\ntitle: \"a&#95;b &#91;c&#93;\"\n---\n"));
    QCOMPARE(ExportManager::epubTitleMetadata(QStringLiteral("q\"\\$")),
             QStringLiteral("---\ntitle: \"q&#34;&#92;&#36;\"\n---\n"));
    QCOMPARE(ExportManager::epubTitleMetadata(QStringLiteral("Tiếng\nViệt")),
             QStringLiteral("---\ntitle: \"TiếngViệt\"\n---\n"));
}

void ConverterExportTest::odtHighlight()
{
    // <mark> from the editor command, native ==mark== and a mark that spans
    // paragraphs (left as text): highlighted where valid, always well-formed.
    const QString out = m_outDir + QStringLiteral("/mark-span.odt");
    QVERIFY(exportTo(QStringLiteral("ODT"),
                     QStringLiteral("<mark>one\n\ntwo</mark> and <mark>**inline** mark</mark>\n\n"
                                    "Native ==double== mark.\n\n"
                                    "==before $$x$$ after==\n\n"
                                    "[anchored]{#an-anchor .mark custom-style=Emphasis} [link](#an-anchor).\n"),
                     m_docPath, out));
    const QByteArray content = readZip(out).value(QStringLiteral("content.xml"));
    QXmlStreamReader xml(content);
    while (!xml.atEnd())
        xml.readNext();
    QVERIFY2(!xml.hasError(), qPrintable(xml.errorString()));
    QVERIFY(content.contains("<text:span text:style-name=\"Highlighted\"><text:span text:style-name=\"Strong_20_Emphasis\">inline</text:span> mark</text:span>"));
    QVERIFY(content.contains("<text:span text:style-name=\"Highlighted\">double</text:span>"));
    QVERIFY(content.contains("text:bookmark-start text:name=\"an-anchor\""));
    QVERIFY(content.contains("text:style-name=\"Emphasis\">anchored"));
}

void ConverterExportTest::odtDisplayMath()
{
    auto paragraphs = [this](const QString& markdown, const QString& name) {
        const QString out = m_outDir + QLatin1Char('/') + name + QStringLiteral(".odt");
        if (!exportTo(QStringLiteral("ODT"), markdown, m_docPath, out))
            return QStringList();
        keep(out);
        const QString content = QString::fromUtf8(readZip(out).value(QStringLiteral("content.xml")));
        static const QRegularExpression para(QStringLiteral("<text:p\\b[^>]*>.*?</text:p>"),
                                             QRegularExpression::DotMatchesEverythingOption);
        QStringList result;
        auto it = para.globalMatch(content);
        while (it.hasNext())
            result << it.next().captured(0);
        return result;
    };
    auto find = [](const QStringList& paras, const QString& text) {
        for (const QString& p : paras)
            if (p.contains(text))
                return p;
        return QString();
    };

    const QStringList variants = {
        QStringLiteral("Before text\n$$\nE = mc^2\n$$\nAfter text\n"),
        QStringLiteral("Before text\n\n$$\nE = mc^2\n$$\n\nAfter text\n"),
        QStringLiteral("Before text\n\\[\nE = mc^2\n\\]\nAfter text\n"),
        QStringLiteral("Before text\n$$E = mc^2$$\nAfter text\n"),
        // Display math inside a paragraph, which no text-level wrapping reaches.
        QStringLiteral("Before text \\[E = mc^2\\], After text\n"),
        QStringLiteral("- Before text\n  $$E = mc^2$$\n  After text\n- other\n"),
    };
    for (int i = 0; i < variants.size(); ++i) {
        const QStringList paras = paragraphs(variants.at(i), QStringLiteral("math-%1").arg(i));
        QVERIFY2(!paras.isEmpty(), qPrintable(variants.at(i)));
        const QString before = find(paras, QStringLiteral("Before text"));
        const QString after = find(paras, QStringLiteral("After text"));
        QVERIFY2(!before.contains(QStringLiteral("draw:object")), qPrintable(before));
        QVERIFY2(!after.contains(QStringLiteral("draw:object")), qPrintable(after));
        QString mathPara;
        for (const QString& p : paras)
            if (p.contains(QStringLiteral("draw:object")))
                mathPara = p;
        QVERIFY2(mathPara.contains(QStringLiteral("FastMDCenteredMath")), qPrintable(mathPara));
    }

    // Inline math stays inline; math inside code is untouched.
    const QStringList inlineParas = paragraphs(
        QStringLiteral("Inline $x^2$ stays here.\n\n```\n$$\nnot math\n$$\n```\n\nText `$$code$$` end.\n"),
        QStringLiteral("math-inline"));
    const QString inlinePara = find(inlineParas, QStringLiteral("stays here"));
    QVERIFY(inlinePara.contains(QStringLiteral("draw:object")));
    QVERIFY(inlinePara.contains(QStringLiteral("as-char")));
    QVERIFY(!find(inlineParas, QStringLiteral("not math")).isEmpty());
    QVERIFY(!find(inlineParas, QStringLiteral("$$code$$")).isEmpty());
    for (const QString& p : inlineParas)
        QVERIFY2(!p.contains(QStringLiteral("FastMDCenteredMath")), qPrintable(p));

    const auto adjacent = paragraphs(QStringLiteral("$$x^2$$ $$y^2$$\n"), QStringLiteral("math-adjacent"));
    QCOMPARE(adjacent.filter(QStringLiteral("FastMDCenteredMath")).size(), 2);
}

void ConverterExportTest::remoteImages()
{
    // A failed fetch is non-fatal and must preserve the surrounding text.
    const QString broken = m_outDir + QStringLiteral("/broken.rtf");
    QVERIFY(exportTo(QStringLiteral("RTF"),
                     QStringLiteral("![gone](http://127.0.0.1:1/none.png)\n\nText survives.\n"),
                     m_docPath, broken));
    QVERIFY(rtfText(readFile(broken)).contains(QStringLiteral("Text survives.")));

    // Needs the network: skipped when the image cannot be fetched at all.
    const QString url = QStringLiteral(
        "https://upload.wikimedia.org/wikipedia/commons/4/47/PNG_transparency_demonstration_1.png");
    const QString markdown = QStringLiteral("Remote image:\n\n![remote](%1)\n\n![local](red.png)\n").arg(url);

    const QString docx = m_outDir + QStringLiteral("/remote.docx");
    QVERIFY(exportTo(QStringLiteral("DOCX"), markdown, m_docPath, docx));
    int docxImages = 0;
    const auto entries = readZip(docx);
    for (auto it = entries.cbegin(); it != entries.cend(); ++it)
        if (it.key().startsWith(QStringLiteral("word/media/")))
            ++docxImages;
    if (docxImages < 2)
        QSKIP("Remote image could not be fetched (offline?)");

    const QString rtfPath = m_outDir + QStringLiteral("/remote.rtf");
    QVERIFY(exportTo(QStringLiteral("RTF"), markdown, m_docPath, rtfPath));
    keep(rtfPath);
    const QString rtf = rtfText(readFile(rtfPath));
    QVERIFY2(!rtf.contains(QStringLiteral("[image:")), "remote image left as a placeholder");
    QCOMPARE(rtf.count(QStringLiteral("\\pngblip")), 2);
    assertNoPrivatePaths(QStringLiteral("RTF remote"), rtfPath);

    // Unsaved document: relative images resolve against nothing, remote ones still embed.
    const QString unsaved = m_outDir + QStringLiteral("/remote-unsaved.rtf");
    QVERIFY(exportTo(QStringLiteral("RTF"), QStringLiteral("![remote](%1)\n").arg(url), QString(), unsaved));
    QCOMPARE(rtfText(readFile(unsaved)).count(QStringLiteral("\\pngblip")), 1);

}

void ConverterExportTest::encodedImagePaths()
{
    writePng(m_docDir + QStringLiteral("/sub/my picture.png"), Qt::blue);
    const QString markdown = QStringLiteral("![angle](<sub/my picture.png>)\n\n![escaped](sub/my%20picture.png)\n");

    const QString docx = m_outDir + QStringLiteral("/spaced.docx");
    QVERIFY(exportTo(QStringLiteral("DOCX"), markdown, m_docPath, docx));
    QCOMPARE(QString::fromUtf8(readZip(docx).value(QStringLiteral("word/document.xml")))
                 .count(QStringLiteral("<w:drawing>")), 2);

    const QString odt = m_outDir + QStringLiteral("/spaced.odt");
    QVERIFY(exportTo(QStringLiteral("ODT"), markdown, m_docPath, odt));
    QCOMPARE(QString::fromUtf8(readZip(odt).value(QStringLiteral("content.xml")))
                 .count(QStringLiteral("<draw:image ")), 2);

    const QString rtf = m_outDir + QStringLiteral("/spaced.rtf");
    QVERIFY(exportTo(QStringLiteral("RTF"), markdown, m_docPath, rtf));
    QCOMPARE(rtfText(readFile(rtf)).count(QStringLiteral("\\pngblip")), 2);
}

void ConverterExportTest::cancelledRtfPreservesDestination()
{
    QTcpServer server;
    QVERIFY(server.listen(QHostAddress::LocalHost));
    const QString out = m_outDir + QStringLiteral("/cancelled.rtf");
    writeText(out, QStringLiteral("existing export"));
    const QString markdown = QStringLiteral("![slow](http://127.0.0.1:%1/stall.png)\n")
        .arg(server.serverPort());
    auto future = QtConcurrent::run([this, markdown, out] {
        return exportTo(QStringLiteral("RTF"), markdown, m_docPath, out);
    });
    const bool connected = server.waitForNewConnection(5000);
    auto* socket = server.nextPendingConnection();
    AppShutdown::begin();
    future.waitForFinished();
    AppShutdown::flag().storeRelease(0);

    QVERIFY(connected);
    QVERIFY(socket);
    QVERIFY(socket->state() == QAbstractSocket::UnconnectedState || socket->waitForDisconnected(3000));
    QVERIFY(!future.result());
    QCOMPARE(readFile(out), QByteArray("existing export"));
    const auto scratch = QDir(QFileInfo(m_docPath).absolutePath()).entryList(
        {QStringLiteral(".fastmd_rtf_*"), QStringLiteral(".fastmd_export_*")},
        QDir::AllEntries | QDir::Hidden);
    QVERIFY2(scratch.isEmpty(), qPrintable(scratch.join(u' ')));
}

void ConverterExportTest::minimalDocuments()
{
    for (const Format& f : std::as_const(m_formats)) {
        const QString label = QString::fromLatin1(f.label);
        for (const QString& md : { QStringLiteral("x"), QStringLiteral("\n"), QStringLiteral("# Only a heading\n") }) {
            const QString out = m_outDir + QStringLiteral("/minimal-") + label + QString::fromLatin1(f.extension);
            QVERIFY2(exportTo(label, md, QString(), out), qPrintable(label + QStringLiteral(": ") + md));
            QVERIFY(QFileInfo(out).size() > 0);
            assertNoPrivatePaths(label + QStringLiteral(" minimal"), out);
        }
    }
}

void ConverterExportTest::largeDocument()
{
    constexpr int sections = 3000;
    QString md;
    md.reserve(sections * 200);
    for (int i = 0; i < sections; ++i) {
        md += QStringLiteral("## Section %1\n\nParagraph %1 with **bold**, Tiếng Việt ữ and $x_{%1}$ LARGE_%1_END.\n\n"
                             "| a | b |\n|---|---|\n| %1 | cell |\n\n").arg(i);
    }
    for (const QString& label : { QStringLiteral("DOCX"), QStringLiteral("ODT"), QStringLiteral("TXT") }) {
        const QString out = m_outDir + QStringLiteral("/large-") + label + QString::fromLatin1(formatFor(m_formats, label).extension);
        QElapsedTimer timer;
        timer.start();
        QVERIFY2(exportTo(label, md, m_docPath, out), qPrintable(label));
        qInfo().noquote() << label << "large export:" << timer.elapsed() << "ms";
        QString text;
        if (label == QStringLiteral("DOCX"))
            text = QString::fromUtf8(readZip(out).value(QStringLiteral("word/document.xml")));
        else if (label == QStringLiteral("ODT"))
            text = QString::fromUtf8(readZip(out).value(QStringLiteral("content.xml")));
        else
            text = QString::fromUtf8(readFile(out));
        // Every section present exactly once, in order: nothing lost,
        // truncated, duplicated, reordered or replaced.
        qsizetype last = -1;
        for (int i = 0; i < sections; ++i) {
            const QString marker = QStringLiteral("LARGE_%1_END").arg(i);
            const qsizetype at = text.indexOf(marker, last + 1);
            QVERIFY2(at > last, qPrintable(QStringLiteral("%1: %2").arg(label, marker)));
            last = at;
        }
        QCOMPARE(text.count(QStringLiteral("_END")), sections);
    }
}

void ConverterExportTest::timedDocument()
{
    const QString path = qEnvironmentVariable("FASTMD_EXPORT_PERF_DOCUMENT");
    if (path.isEmpty())
        QSKIP("FASTMD_EXPORT_PERF_DOCUMENT not set");
    const QString markdown = QString::fromUtf8(readFile(path));
    QVERIFY(!markdown.isEmpty());
    for (const Format& f : std::as_const(m_formats)) {
        const QString label = QString::fromLatin1(f.label);
        const QString out = m_outDir + QStringLiteral("/timed-") + label + QString::fromLatin1(f.extension);
        QElapsedTimer timer;
        timer.start();
        const bool ok = exportTo(label, markdown, path, out);
        qInfo().noquote() << QFileInfo(path).fileName() << label << (ok ? "ok" : "FAILED")
                          << timer.elapsed() << "ms" << QFileInfo(out).size() << "bytes";
        if (ok)
            keep(out);
    }
}

QTEST_GUILESS_MAIN(ConverterExportTest)
#include "ConverterExportTest.moc"
