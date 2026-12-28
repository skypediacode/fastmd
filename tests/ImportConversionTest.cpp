#include "ExportManager.h"
#include "ImportManager.h"

#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QSignalSpy>
#include <QStringEncoder>
#include <QTcpServer>
#include <QTemporaryDir>
#include <QtTest>

namespace {

// One page per entry: its lines of text, or a blank picture when empty.
QByteArray samplePdf(const QList<QByteArrayList>& pages)
{
    QByteArrayList objects {
        "<< /Type /Catalog /Pages 2 0 R >>", QByteArray(),
        "<< /Type /Font /Subtype /Type1 /BaseFont /Helvetica /Encoding /WinAnsiEncoding >>",
        "<< /Type /XObject /Subtype /Image /Width 1 /Height 1 /ColorSpace /DeviceGray "
        "/BitsPerComponent 8 /Length 1 >>\nstream\n\xff\nendstream",
    };
    QByteArray kids;
    for (const QByteArrayList& lines : pages) {
        QByteArray content = "q 500 0 0 700 40 60 cm /Im1 Do Q";
        if (!lines.isEmpty()) {
            content = "BT /F1 11 Tf 16 TL 50 780 Td ";
            for (const QByteArray& line : lines)
                content += "(" + line + ") Tj T* ";
            content += "ET";
        }
        const int number = int(objects.size()) + 1;
        kids += QByteArray::number(number) + " 0 R ";
        objects << "<< /Type /Page /Parent 2 0 R /MediaBox [0 0 595 842] /Resources << "
                       + QByteArray(lines.isEmpty() ? "/XObject << /Im1 4 0 R >>" : "/Font << /F1 3 0 R >>")
                       + " >> /Contents " + QByteArray::number(number + 1) + " 0 R >>";
        objects << "<< /Length " + QByteArray::number(content.size()) + " >>\nstream\n" + content + "\nendstream";
    }
    objects[1] = "<< /Type /Pages /Kids [" + kids + "] /Count " + QByteArray::number(pages.size()) + " >>";

    QByteArray pdf = "%PDF-1.4\n";
    QByteArray table = "0000000000 65535 f \n";
    for (int i = 0; i < objects.size(); ++i) {
        table += QByteArray::number(pdf.size()).rightJustified(10, '0') + " 00000 n \n";
        pdf += QByteArray::number(i + 1) + " 0 obj\n" + objects[i] + "\nendobj\n";
    }
    const QByteArray size = QByteArray::number(objects.size() + 1);
    const QByteArray start = QByteArray::number(pdf.size());
    return pdf + "xref\n0 " + size + "\n" + table + "trailer\n<< /Size " + size
        + " /Root 1 0 R >>\nstartxref\n" + start + "\n%%EOF\n";
}

const QByteArrayList kProse {
    "The quarterly report describes how the team improved the import pipeline.",
    "Every page of this sample holds ordinary selectable text in English.",
    "Reliable text layers should be converted without any recognition step.",
};

struct Result {
    bool ok = false;
    QString markdown;
    QString message;
    ImportManager::Outcome outcome;
};

}

class ImportConversionTest : public QObject {
    Q_OBJECT

private slots:
    void initTestCase();
    void everyWeavonExtension_data();
    void everyWeavonExtension();
    void htmlBecomesRenderableMarkdown();
    void latexMathAndTitle();
    void untrustedInputCannotReachOutside();
    void untrustedLinksAndImages();
    void embeddedImagesBecomeAltText();
    void encodingsAndNames();
    void failuresAreNotRetried();
    void unsupportedIsNotAFailedConversion();
    void existingDestinationIsKept();
    void destructionStopsTheConverter();
    void anyDocStillImports();
    void textPdfGoesToWeavon();
    void imagePagesAreNeverDroppedSilently();
    void scannedPdfGoesToAnyDoc();

private:
    QString source(const QString& name, const QByteArray& bytes);
    Result run(const QString& input);

    QTemporaryDir m_dir;
};

void ImportConversionTest::initTestCase()
{
    QVERIFY(m_dir.isValid());
    QVERIFY(QDir(m_dir.path()).mkpath(QStringLiteral("docs")));
    if (!QFileInfo::exists(QCoreApplication::applicationDirPath() + QStringLiteral("/tools/weavon/weavon.exe")))
        QSKIP("Weavon is not staged; run scripts\\sync-bundled-tools.ps1");
}

QString ImportConversionTest::source(const QString& name, const QByteArray& bytes)
{
    const QString path = m_dir.filePath(QStringLiteral("docs/") + name);
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly) || file.write(bytes) != bytes.size())
        qFatal("could not write the sample");
    return path;
}

Result ImportConversionTest::run(const QString& input)
{
    Result result;
    const QString output = ImportManager::destinationFor(input);
    ImportManager manager;
    QEventLoop loop;
    bool done = false;
    connect(&manager, &ImportManager::converted, &loop,
            [&](ImportManager::Purpose, const QString& path, const ImportManager::Outcome& outcome) {
                QFile file(path);
                result.ok = file.open(QIODevice::ReadOnly);
                result.markdown = QString::fromUtf8(file.readAll());
                result.outcome = outcome;
                done = true;
                loop.quit();
            });
    connect(&manager, &ImportManager::conversionFailed, &loop,
            [&](ImportManager::Purpose, const QString&, const QString& message) {
                result.message = message;
                done = true;
                loop.quit();
            });
    if (manager.start(ImportManager::Purpose::ImportDocument, input, output) && !done)
        loop.exec();
    if (!result.ok && QFileInfo::exists(output))
        result.message += QStringLiteral(" [partial output left behind]");
    return result;
}

void ImportConversionTest::everyWeavonExtension_data()
{
    QTest::addColumn<QByteArray>("content");
    const QByteArray plain = "Marker paragraph\n";
    const QByteArray docbook = "<article><para>Marker paragraph</para></article>";
    const QByteArray jats = "<article><body><p>Marker paragraph</p></body></article>";
    const QHash<QString, QByteArray> samples {
        { "html", "<p>Marker paragraph</p>" }, { "htm", "<p>Marker paragraph</p>" },
        { "xhtml", "<html xmlns=\"http://www.w3.org/1999/xhtml\"><body><p>Marker paragraph</p></body></html>" },
        { "xht", "<html><body><p>Marker paragraph</p></body></html>" },
        { "tex", plain }, { "latex", plain }, { "ltx", plain }, { "rst", plain }, { "org", plain },
        { "adoc", plain }, { "asciidoc", plain }, { "typ", plain }, { "typst", plain },
        { "wiki", plain }, { "mediawiki", plain }, { "textile", plain }, { "dokuwiki", plain },
        { "twiki", plain }, { "tikiwiki", plain }, { "jira", plain }, { "creole", plain },
        { "vimwiki", plain }, { "muse", plain }, { "t2t", "\n\n\nMarker paragraph\n" },
        { "pod", "=pod\n\nMarker paragraph\n\n=cut\n" },
        { "man", ".TH X 1\n.SH NAME\nMarker paragraph\n" },
        { "mdoc", ".Dd May 1, 2026\n.Dt X 1\n.Os\n.Sh NAME\nMarker paragraph\n" },
        { "dj", plain }, { "djot", plain }, { "dbk", docbook }, { "docbook", docbook },
        { "jats", jats }, { "nxml", jats },
        { "opml", "<opml version=\"2.0\"><body><outline text=\"Marker paragraph\"/></body></opml>" },
        { "fb2", "<FictionBook xmlns=\"http://www.gribuser.ru/xml/fictionbook/2.0\"><body><section>"
                 "<p>Marker paragraph</p></section></body></FictionBook>" },
        { "fodt", "<office:document xmlns:office=\"urn:oasis:names:tc:opendocument:xmlns:office:1.0\" "
                  "xmlns:text=\"urn:oasis:names:tc:opendocument:xmlns:text:1.0\" "
                  "office:mimetype=\"application/vnd.oasis.opendocument.text\"><office:styles/><office:body><office:text>"
                  "<text:p>Marker paragraph</text:p></office:text></office:body></office:document>" },
        { "ipynb", "{\"cells\":[{\"cell_type\":\"markdown\",\"metadata\":{},\"source\":[\"Marker paragraph\"]}],"
                   "\"metadata\":{},\"nbformat\":4,\"nbformat_minor\":5}" },
        { "tsv", "Marker paragraph\tb\n1\t2\n" },
    };
    for (const QString& extension : ImportManager::weavonExtensions())
        QTest::newRow(qPrintable(extension)) << samples.value(extension);
}

void ImportConversionTest::everyWeavonExtension()
{
    QFETCH(QByteArray, content);
    QVERIFY2(!content.isEmpty(), "a mapped extension has no sample");
    const QString extension = QString::fromLatin1(QTest::currentDataTag());
    const Result result = run(source(QStringLiteral("sample.") + extension.toUpper(), content));
    QVERIFY2(result.ok, qPrintable(result.message));
    QVERIFY2(result.markdown.contains(QStringLiteral("Marker paragraph")), qPrintable(result.markdown));
}

void ImportConversionTest::htmlBecomesRenderableMarkdown()
{
    const Result result = run(source(QStringLiteral("page.html"),
        "<html><head><title>Page title</title><script>alert(1)</script></head><body>"
        "<div class=\"a\"><h2 id=\"x\">Part <span class=\"s\">one</span></h2>"
        "<p>Cost $5 and $6, inline \\(a^2\\), <del>old</del> <mark>hi</mark>.</p>"
        "<ul><li><input type=\"checkbox\" checked>done</li></ul>"
        "<table><tr><th>A</th><th>B</th></tr><tr><td><p>one</p><p>two</p></td><td>x<br>y</td></tr></table>"
        "<table><tr><td><table><tr><td>nested cell</td></tr></table></td><td><ul><li>cell item</li></ul>"
        "<pre><code class=\"language-python\">print(1)</code></pre></td></tr></table></div></body></html>"));
    QVERIFY2(result.ok, qPrintable(result.message));
    const QString& md = result.markdown;
    QVERIFY2(md.startsWith(QStringLiteral("# Page title\n")), qPrintable(md));
    for (const char* expected : { "## Part one", "\\$5 and \\$6", "$a^2$", "~~old~~", "- [x] done",
                                  "one two", "nested cell", "cell item", "``` python" })
        QVERIFY2(md.contains(QLatin1String(expected)), qPrintable(md));
    for (const char* forbidden : { "[TABLE]", "<div", "<span", "<table", "alert(1)" })
        QVERIFY2(!md.contains(QLatin1String(forbidden)), qPrintable(md));

    const QString html = ExportManager::markdownToHtml(md);
    QVERIFY2(html.contains(QStringLiteral("<table>")) && html.contains(QStringLiteral("<del>old</del>"))
                 && html.contains(QStringLiteral("task-list-item")), qPrintable(html));
}

void ImportConversionTest::latexMathAndTitle()
{
    const Result result = run(source(QStringLiteral("paper.tex"),
        "\\documentclass{article}\\title{Paper}\\begin{document}\\maketitle\n"
        "Inline $x<y$.\n\n\\begin{equation}\\label{e}a=b\\end{equation}\n\\end{document}\n"));
    QVERIFY2(result.ok, qPrintable(result.message));
    QVERIFY2(result.markdown.contains(QStringLiteral("# Paper")), qPrintable(result.markdown));
    QVERIFY2(result.markdown.contains(QStringLiteral("$x<y$")), qPrintable(result.markdown));
    QVERIFY2(!result.markdown.contains(QStringLiteral("\\label")), qPrintable(result.markdown));
    const QString html = ExportManager::markdownToHtml(result.markdown);
    QVERIFY2(html.contains(QStringLiteral("a=b")) && !html.contains(QStringLiteral("$$")), qPrintable(html));
}

void ImportConversionTest::untrustedInputCannotReachOutside()
{
    QFile secret(m_dir.filePath(QStringLiteral("secret.txt")));
    QVERIFY(secret.open(QIODevice::WriteOnly));
    secret.write("SECRETMARK\n");
    secret.close();
    source(QStringLiteral("secret.tex"), "SECRETMARK\n");
    source(QStringLiteral("sibling.txt"), "SECRETMARK\n");
    QTcpServer server;
    QVERIFY(server.listen(QHostAddress::LocalHost));
    const QByteArray url = "http://127.0.0.1:" + QByteArray::number(server.serverPort()) + "/x";
    const QByteArray absolute = secret.fileName().toUtf8();

    const QList<std::pair<QString, QByteArray>> attacks {
        { "a.html", "<p>ok</p><iframe src=\"../secret.txt\"></iframe><iframe src=\"sibling.txt\"></iframe>"
                    "<iframe src=\"file:///" + absolute + "\"></iframe><iframe src=\"" + url + "\"></iframe>" },
        { "b.tex", "ok\n\n\\input{secret}\\input{../secret.txt}\\input{" + absolute + "}"
                   "\\verbatiminput{sibling.txt}\\lstinputlisting{../secret.txt}\n" },
        { "c.rst", "ok\n\n.. include:: ../secret.txt\n\n.. raw:: html\n   :url: " + url + "\n" },
        { "d.org", "ok\n\n#+INCLUDE: \"../secret.txt\"\n#+INCLUDE: \"" + absolute + "\" src text\n" },
        { "e.man", ".TH x 1\n.SH A\nok\n.so ../secret.txt\n" },
        { "f.adoc", "ok\n\ninclude::sibling.txt[]\n\ninclude::" + url + "[]\n" },
        { "g.typ", "ok\n\n#include \"../secret.txt\"\n" },
        { "h.docbook", "<!DOCTYPE article [<!ENTITY e SYSTEM \"../secret.txt\">]><article><para>&e;</para></article>" },
    };
    for (const auto& [name, content] : attacks) {
        const Result result = run(source(name, content));
        QVERIFY2(!result.markdown.contains(QStringLiteral("SECRETMARK"))
                     && !result.message.contains(QStringLiteral("SECRETMARK")), qPrintable(name));
        QVERIFY2(result.ok || !result.message.isEmpty(), qPrintable(name));
    }
    QVERIFY2(!server.waitForNewConnection(200), "the converter reached the network");

    const Result skipped = run(source(QStringLiteral("i.tex"), "ok\n\n\\input{secret}\n"));
    QVERIFY(skipped.ok && skipped.outcome.skippedReferences);
    const Result included = run(source(QStringLiteral("k.rst"), "ok\n\n.. include:: sibling.txt\n"));
    QVERIFY(included.ok && included.outcome.skippedReferences);
    const Result refused = run(source(QStringLiteral("j.rst"), "ok\n\n.. csv-table::\n   :file: sibling.txt\n"));
    QVERIFY2(!refused.ok && refused.message.contains(QStringLiteral("another file")), qPrintable(refused.message));
}

void ImportConversionTest::untrustedLinksAndImages()
{
    const Result result = run(source(QStringLiteral("links.html"),
        "<p><a href=\" JavaScript:alert(1)\">one</a> <a href=\"javascript&amp;colon;alert(1)\">two</a> "
        "<a href=\"java&#9;script:alert(1)\">three</a> <a href=\"file:///C:/x.exe\">four</a> "
        "<a href=\"\\\\host\\share\\x\">five</a> <a href=\"https://example.com/a\">six</a></p>"
        "<p><img src=\"file:///C:/a.png\" alt=\"i1\"><img src=\"\\\\host\\s.png\" alt=\"i2\">"
        "<img src=\"%5C%5Chost%5Cs.png\" alt=\"i3\"><img src=\"//host/a.png\" alt=\"i4\">"
        "<img src=\"C:\\a.png\" alt=\"i5\"><img src=\"img/ok.png\" alt=\"i6\">"
        "<img src=\"https://example.com/r.png\" alt=\"i7\"></p>"));
    QVERIFY2(result.ok, qPrintable(result.message));
    const QString& md = result.markdown;
    for (const char* forbidden : { "alert(", "file:", "host", "C:", "%5C" })
        QVERIFY2(!md.contains(QLatin1String(forbidden), Qt::CaseInsensitive), qPrintable(md));
    for (const char* expected : { "one", "five", "i1", "i5", "(https://example.com/a)", "(img/ok.png)",
                                  "(https://example.com/r.png)" })
        QVERIFY2(md.contains(QLatin1String(expected)), qPrintable(md));
}

void ImportConversionTest::embeddedImagesBecomeAltText()
{
    const Result html = run(source(QStringLiteral("data.html"),
        "<p>text <img src=\"data:image/png;base64,iVBORw0KGgo=\" alt=\"Chart\"></p>"));
    QVERIFY2(html.ok && html.markdown.contains(QStringLiteral("Chart")), qPrintable(html.markdown));
    QVERIFY(!html.markdown.contains(QStringLiteral("base64")));
    QCOMPARE(html.outcome.droppedImages, 1);

    const Result book = run(source(QStringLiteral("book.fb2"),
        "<FictionBook xmlns=\"http://www.gribuser.ru/xml/fictionbook/2.0\" "
        "xmlns:l=\"http://www.w3.org/1999/xlink\"><body><section><p>text</p><image l:href=\"#i.png\"/>"
        "</section></body><binary id=\"i.png\" content-type=\"image/png\">iVBORw0KGgo=</binary></FictionBook>"));
    QVERIFY2(book.ok && !book.markdown.contains(QStringLiteral("i.png")), qPrintable(book.markdown));
    QCOMPARE(book.outcome.droppedImages, 1);
}

void ImportConversionTest::encodingsAndNames()
{
    QStringEncoder encoder(QStringEncoder::Utf16LE, QStringEncoder::Flag::WriteBom);
    const QByteArray utf16 = encoder.encode(QStringLiteral("<p>caf\u00e9 \u540d</p>"));
    const Result wide = run(source(QStringLiteral("-x \u00e9 \u540d & (1).html"), utf16));
    QVERIFY2(wide.ok, qPrintable(wide.message));
    QCOMPARE(wide.markdown, QStringLiteral("caf\u00e9 \u540d\n"));
}

void ImportConversionTest::failuresAreNotRetried()
{
    const Result broken = run(source(QStringLiteral("broken.ipynb"), "{bad"));
    QVERIFY(!broken.ok);
    QVERIFY2(broken.message.startsWith(QStringLiteral("The document could not be converted")),
             qPrintable(broken.message));

    const Result empty = run(source(QStringLiteral("empty.html"), "<script>x()</script>"));
    QVERIFY2(!empty.ok && empty.message.startsWith(QStringLiteral("No readable content")),
             qPrintable(empty.message));

    // HTML under an AnyDoc extension stays AnyDoc's failure.
    const Result disguised = run(source(QStringLiteral("disguised.docx"), "<p>Marker paragraph</p>"));
    QVERIFY(!disguised.ok);
    QVERIFY2(!disguised.message.contains(QStringLiteral("[partial")), qPrintable(disguised.message));
}

void ImportConversionTest::unsupportedIsNotAFailedConversion()
{
    const Result result = run(source(QStringLiteral("data.xyz"), "plain"));
    QVERIFY(!result.ok);
    QVERIFY2(result.message.contains(QStringLiteral("not supported")), qPrintable(result.message));
}

void ImportConversionTest::existingDestinationIsKept()
{
    const QString input = source(QStringLiteral("keep.html"), "<p>new</p>");
    const QString output = source(QStringLiteral("keep.md"), "original");
    ImportManager manager;
    QSignalSpy failed(&manager, &ImportManager::conversionFailed);
    QVERIFY(manager.start(ImportManager::Purpose::ImportDocument, input, output));
    QVERIFY(failed.wait(60000));
    QFile file(output);
    QVERIFY(file.open(QIODevice::ReadOnly));
    QCOMPARE(file.readAll(), QByteArray("original"));
}

void ImportConversionTest::destructionStopsTheConverter()
{
    const QString input = source(QStringLiteral("large.html"), QByteArray("<p>word <em>word</em></p>").repeated(200000));
    const QString output = ImportManager::destinationFor(input);
    QElapsedTimer timer;
    timer.start();
    {
        ImportManager manager;
        QVERIFY(manager.start(ImportManager::Purpose::ImportDocument, input, output));
        QVERIFY(manager.isRunning());
    }
    QVERIFY(timer.elapsed() < 5000);
    QVERIFY(!QFileInfo::exists(output));
}

void ImportConversionTest::anyDocStillImports()
{
    if (!QFileInfo::exists(ImportManager::converterPath()))
        QSKIP("AnyDoc is not staged");
    const Result result = run(source(QStringLiteral("table.CSV"), "name,qty\napple,2\n"));
    QVERIFY2(result.ok, qPrintable(result.message));
    QVERIFY2(result.markdown.contains(QStringLiteral("| apple")), qPrintable(result.markdown));
}

void ImportConversionTest::textPdfGoesToWeavon()
{
    if (!QFileInfo::exists(ImportManager::converterPath()))
        QSKIP("AnyDoc is not staged");
    // Spaced leaders used to make AnyDoc treat the page as needing OCR.
    const QByteArrayList form = kProse + QByteArrayList { "Name: " + QByteArray(". ").repeated(80) };
    const Result result = run(source(QStringLiteral("text.PDF"), samplePdf({ form, kProse })));
    QVERIFY2(result.ok, qPrintable(result.message));
    QVERIFY2(result.outcome.textLayer, qPrintable(result.markdown));
    QCOMPARE(result.outcome.ocrPages, 0);
    QCOMPARE(result.outcome.skippedPages, 0);
    QVERIFY2(result.markdown.contains(QStringLiteral("quarterly report")), qPrintable(result.markdown));
}

void ImportConversionTest::imagePagesAreNeverDroppedSilently()
{
    if (!QFileInfo::exists(ImportManager::converterPath()))
        QSKIP("AnyDoc is not staged");
    const Result result = run(source(QStringLiteral("mixed.pdf"), samplePdf({ kProse, {}, kProse })));
    QVERIFY2(result.ok, qPrintable(result.message));
    QVERIFY(!result.outcome.textLayer);
    // The picture holds no words, so its page has to be reported instead.
    QCOMPARE(result.outcome.skippedPages, 1);
    QVERIFY2(result.markdown.contains(QStringLiteral("Page 2 was not fully read")), qPrintable(result.markdown));
    QCOMPARE(result.markdown.count(QStringLiteral("quarterly report")), 2);
}

void ImportConversionTest::scannedPdfGoesToAnyDoc()
{
    if (!QFileInfo::exists(ImportManager::converterPath()))
        QSKIP("AnyDoc is not staged");
    const Result result = run(source(QStringLiteral("scan.pdf"), samplePdf({ {} })));
    QVERIFY(!result.ok);
    // Which of the two depends on whether this Windows has any OCR language.
    QVERIFY2(result.message.startsWith(QStringLiteral("No readable text was found"))
                 || result.message.contains(QStringLiteral("text recognition (OCR)")),
             qPrintable(result.message));
}

QTEST_GUILESS_MAIN(ImportConversionTest)
#include "ImportConversionTest.moc"
