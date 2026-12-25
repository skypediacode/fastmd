// Differential tests for the optimized text paths: each is compared with the
// straightforward implementation it replaced.

#include <QCoreApplication>
#include <QRandomGenerator>
#include <QStringList>

#include <cstdio>
#include <vector>

#include "DocumentSummary.h"
#include "ExportManager.h"
#include "MainWindowTextIO.h"
#include "TextScan.h"

namespace {

int g_failures = 0;

#define CHECK(condition, context)                                                   \
    do {                                                                            \
        if (!(condition) && ++g_failures <= 20)                                     \
            std::printf("FAIL line %d: %s [%s]\n", __LINE__, #condition,            \
                        qPrintable(QString(context)));                              \
    } while (false)

QString hex(const QString& s)
{
    return QString::fromLatin1(s.toUtf8().toHex(' '));
}

int referenceWordCount(QStringView text)
{
    int words = 0;
    bool inWord = false;
    for (QChar ch : text) {
        if (ch.isSpace()) {
            inWord = false;
            continue;
        }
        if (!inWord) {
            ++words;
            inWord = true;
        }
    }
    return words;
}

QString referenceDetectLineEnding(const QString& text)
{
    if (text.contains(QStringLiteral("\r\n")))
        return windowsLineEnding();
    if (text.contains(QLatin1Char('\r')))
        return classicMacLineEnding();
    if (text.contains(QLatin1Char('\n')))
        return unixLineEnding();
    return windowsLineEnding();
}

QString referenceNormalize(QString text)
{
    text.replace(QStringLiteral("\r\n"), QStringLiteral("\n"));
    text.replace(QLatin1Char('\r'), QLatin1Char('\n'));
    return text;
}

QByteArray referenceEncodeUtf8(QString text, const QString& lineEnding, TextEncoding encoding)
{
    if (!lineEnding.isEmpty() && lineEnding != unixLineEnding())
        text.replace(QStringLiteral("\n"), lineEnding);
    const QByteArray bom = encoding == TextEncoding::Utf8Bom ? QByteArray("\xEF\xBB\xBF", 3)
                                                             : QByteArray();
    return bom + text.toUtf8();
}

void checkText(const QString& text)
{
    const char16_t* units = reinterpret_cast<const char16_t*>(text.utf16());
    const int expected = referenceWordCount(text);
    CHECK(TextScan::countWords(units, text.size()) == expected, hex(text));
    CHECK(TextScan::countWordsScalar(units, text.size()) == expected, hex(text));
    CHECK(DocumentSummaryAnalyzer::countWords(text) == expected, hex(text));

    CHECK(detectLineEnding(text) == referenceDetectLineEnding(text), hex(text));
    const QString shared = text;
    CHECK(normalizeLoadedText(shared) == referenceNormalize(text), hex(text));
    CHECK(shared == text, hex(text));

    for (const QString& ending : {unixLineEnding(), windowsLineEnding(), classicMacLineEnding(),
                                  QString()}) {
        for (TextEncoding encoding : {TextEncoding::Utf8, TextEncoding::Utf8Bom}) {
            CHECK(encodeWithLineEnding(text, ending, encoding)
                      == referenceEncodeUtf8(text, ending, encoding), hex(text));
        }
    }

    for (const char16_t* needle : {u"<blockquote", u"</blockquote>"}) {
        const QStringView tag(needle);
        for (qsizetype from = 0; from <= text.size(); from += 7) {
            CHECK(TextScan::indexOfTag(text, tag, from)
                      == QStringView(text).indexOf(tag, from, Qt::CaseInsensitive), hex(text));
        }
    }
}

void testRandomTexts()
{
    const QStringList pieces = {
        "a", "word", " ", "  ", "\t", "\n", "\r", "\r\n", "\v", "\f", QString(QChar(0)),
        "\x1c", QString(QChar(0x85)), QString(QChar(0xA0)), QString(QChar(0x1680)),
        QString(QChar(0x2003)), QString(QChar(0x200B)), QString(QChar(0x2028)),
        QString(QChar(0x3000)), QString::fromUtf8("Tiếng Việt"), QString::fromUtf8("🚀"),
        QString(QChar(0xD800)), QString(QChar(0xDC00)), "<blockquote", "</BlockQuote>",
        "<", ">",
    };
    QRandomGenerator random(1);
    for (int length = 0; length < 200; ++length) {
        for (int round = 0; round < 40; ++round) {
            QString text;
            while (text.size() < length)
                text += pieces.at(random.bounded(int(pieces.size())));
            text.truncate(length);
            checkText(text);
        }
    }
    checkText(QString(100000, QLatin1Char('\r')));
    checkText(QString(QStringLiteral("line\r\n")).repeated(20000));
}

// Every code unit, at every position of a vector block, in a buffer of exactly
// its size so that AddressSanitizer sees any read past the end.
void testEveryCodeUnit()
{
    for (int unit = 0; unit <= 0xFFFF; ++unit) {
        const size_t at = size_t(unit % 33);
        std::vector<char16_t> buffer(at + 1 + size_t(unit % 17), u'x');
        buffer[at] = char16_t(unit);
        const QStringView view(buffer.data(), qsizetype(buffer.size()));
        CHECK(TextScan::countWords(buffer.data(), view.size()) == referenceWordCount(view),
              QString::number(unit, 16));
    }
    for (size_t size = 0; size < 80; ++size) {
        for (size_t offset = 0; offset < 8; ++offset) {
            std::vector<char16_t> buffer(offset + size);
            for (size_t i = 0; i < buffer.size(); ++i)
                buffer[i] = i % 3 ? u'a' : u' ';
            const QStringView view(buffer.data() + offset, qsizetype(size));
            CHECK(TextScan::countWords(buffer.data() + offset, view.size())
                      == referenceWordCount(view), QString::number(size));
        }
    }
}

QString html(const char* markdown)
{
    return ExportManager::markdownToHtml(QString::fromUtf8(markdown), MathRenderMode::KatexOutput);
}

QString preview(const char* markdown)
{
    return ExportManager::markdownToPreviewHtml(QString::fromUtf8(markdown), nullptr, false);
}

void testRendering()
{
    // Numeric reference links: shortcut uses become superscripts, on every
    // anchor with that label, and nothing else does.
    const QString refs = html("[1] [<b>x</b>](#a) <a\nhref=\"#b\">1</a> <abbr>1</abbr> "
                              "<a href=\"#c\"> 1 </a>\n\n[1]: http://x.y/\n");
    CHECK(refs.count(QStringLiteral("reference-link")) == 3, refs);
    CHECK(refs.contains(QStringLiteral(
              "<sup class=\"reference-link\"><a href=\"http://x.y/\">[1]</a></sup>")), refs);
    CHECK(refs.contains(QStringLiteral("<abbr>1</abbr>")), refs);
    CHECK(preview("see [2]\n\n[2]: http://x.y/\n").contains(QStringLiteral("reference-link")),
          QStringLiteral("preview reference"));

    // Task lists, including raw HTML in another letter case.
    // The pass only runs on a body that mentions a checkbox.
    const QString raw = html("<ul class=\"Task-List\">\n<LI class=\"TASK-LIST-ITEM\">checkbox</LI>\n</ul>\n");
    CHECK(raw.contains(QStringLiteral("data-fastmd-task-list=\"1\"")), raw);
    CHECK(raw.contains(QStringLiteral("data-fastmd-task-item=\"1\"")), raw);
    const QString tasks = preview("- [x] done\n- [ ] todo\n");
    CHECK(tasks.contains(QStringLiteral("data-fastmd-task-item")), tasks);
    CHECK(!preview("a checkbox - list\n").contains(QStringLiteral("data-fastmd-task")),
          QStringLiteral("prose"));

    CHECK(html("> [!NOTE]\n> body\n").contains(QStringLiteral("fastmd-callout-note")),
          QStringLiteral("callout"));
    CHECK(html("<BLOCKQUOTE>\n<p>[!TIP]</p>\n<p>b</p>\n</BLOCKQUOTE>\n")
              .contains(QStringLiteral("fastmd-callout-tip")), QStringLiteral("raw callout"));

    // Extension markers next to lines without any.
    const QString marks = html("plain `==code==` $a=b$\n\n==m== ^s^ ~b~ :rocket:\n\n[^n] x\n\n[^n]: note\n");
    CHECK(marks.contains(QStringLiteral("<code>==code==</code>")), marks);
    CHECK(marks.contains(QStringLiteral("<mark>m</mark> <sup>s</sup> <sub>b</sub> ")), marks);
    CHECK(marks.contains(QStringLiteral("fn-n")), marks);

    // Escaping and per-line source spans.
    const QString escaped = preview("a & \"b\" <\nnext > line\n\n```\n<&>\n```\n");
    CHECK(escaped.contains(QStringLiteral("<span data-src-line=\"1\">a &amp; &quot;b&quot; &lt;</span>")), escaped);
    CHECK(escaped.contains(QStringLiteral("&quot;b&quot;")), escaped);
    CHECK(escaped.contains(QStringLiteral("<span data-src-line=\"2\">next &gt; line</span>")), escaped);
    CHECK(escaped.contains(QStringLiteral("&lt;&amp;&gt;")), escaped);

    // Math found after long copied runs, and not inside code.
    const QString math = html("a long run of prose before $x$ and `$y$` then \\(z\\)\n");
    CHECK(math.contains(QStringLiteral("\\(x\\)")), math);
    CHECK(math.contains(QStringLiteral("<code>$y$</code>")), math);
    CHECK(math.contains(QStringLiteral("\\(z\\)")), math);
}

void testExactDecoding()
{
    // Every byte value, then every pair with a lead byte: whatever is accepted
    // must come back unchanged.
    QByteArray all;
    for (int i = 1; i < 256; ++i)
        all.append(char(i));
    QList<QByteArray> samples{ QByteArray(), "plain", "Ti\xE1\xBA\xBFng", all, "\xEF\xBB\xBF" "a",
                               "\xEF\xBB\xBF\xE9", QByteArray("\xFF\xFE" "a\0", 4),
                               QByteArray("\xFF\xFE" "a", 3), QByteArray("\xFF\xFE\0\xD8", 4),
                               QByteArray("a\0b", 3) };
    for (int lead = 0x80; lead < 256; ++lead) {
        for (int trail : { 0x20, 0x41, 0x80, 0xA4, 0xE9, 0xFF })
            samples << QByteArray(1, char(lead)) + char(trail);
    }
    int ansi = 0;
    for (const QByteArray& raw : std::as_const(samples)) {
        QString text;
        TextEncoding encoding = TextEncoding::Utf8;
        if (!decodeExactText(raw, &text, &encoding))
            continue;
        ansi += encoding == TextEncoding::Ansi;
        CHECK(textFitsEncoding(text, encoding), QString::fromLatin1(raw.toHex()));
        CHECK(encodeWithLineEnding(text, unixLineEnding(), encoding) == raw, QString::fromLatin1(raw.toHex()));
    }
    CHECK(ansi > 0, QString::number(ansi));

    QString text;
    TextEncoding encoding = TextEncoding::Utf8;
    CHECK(!decodeExactText(samples.at(5), &text, &encoding), QStringLiteral("bad UTF-8 after a BOM"));
    CHECK(!decodeExactText(samples.at(7), &text, &encoding), QStringLiteral("half a UTF-16 unit"));
    CHECK(!decodeExactText(samples.at(9), &text, &encoding), QStringLiteral("NUL"));

    const QString rocket = QString::fromUtf8("a🚀");
    CHECK(!textFitsEncoding(rocket, TextEncoding::Ansi), rocket);
    CHECK(textFitsEncoding(rocket, TextEncoding::Utf8), rocket);
    CHECK(encodeWithLineEnding(rocket, unixLineEnding(), TextEncoding::Ansi) == rocket.toUtf8(), rocket);
}

} // namespace

int main(int argc, char** argv)
{
    QCoreApplication app(argc, argv);
    testRandomTexts();
    testEveryCodeUnit();
    testRendering();
    testExactDecoding();
    if (g_failures) {
        std::printf("%d failure(s)\n", g_failures);
        return 1;
    }
    std::printf("all text path tests passed\n");
    return 0;
}
