#include "ExportManager.h"
#include "ThemedMessageBox.h"
#include "MarkdownToc.h"
#include "AppShutdown.h"
#include "ConverterProcess.h"

#include <QFile>
#include <QTextStream>
#include <QRegularExpression>
#include <QStringList>
#include <QFileInfo>
#include <QDir>
#include <QCoreApplication>
#include <QProcess>
#include <QSaveFile>
#include <QTemporaryFile>
#include <QTemporaryDir>
#include <QThread>
#include <QMessageBox>
#include <QHash>
#include <QDebug>
#include <QElapsedTimer>
#include <QLoggingCategory>
#include <optional>
#include <vector>

#include <QtCore/private/qzipreader_p.h>
#include <QtCore/private/qzipwriter_p.h>

using ConverterProcess::waitForProcessBounded;

Q_LOGGING_CATEGORY(lcConverter, "fastmd.typst.converter", QtWarningMsg)

namespace {

// Wraps standalone $$...$$ / \[...\] display-math blocks in a fenced div with
// a "FastMDCenteredMath" custom-style attribute. The ODT writer
// otherwise centers display math purely via frame positioning
// (style:horizontal-pos="center"); LibreOffice honors that, but Word's ODT
// import flattens the frame and left-aligns the resulting paragraph. The
// custom-style forces an explicit fo:text-align="center" on the paragraph
// itself (defined in the bundled reference-fastmd.odt), which survives that
// flattening. Only block-form math -- delimiter alone at the start of a line
// -- is wrapped, so inline math running alongside text is left untouched.
static QString wrapOdtDisplayMath(const QString& markdown)
{
    QString out;
    out.reserve(markdown.size());

    bool inFence = false;
    QChar fenceChar;
    bool inInlineCode = false;
    const int n = markdown.size();

    int i = 0;
    while (i < n) {
        if (!inInlineCode && (i == 0 || markdown.at(i - 1) == QLatin1Char('\n'))) {
            int lineEnd = markdown.indexOf(QLatin1Char('\n'), i);
            if (lineEnd < 0) lineEnd = n;
            int j = i;
            while (j < lineEnd && markdown.at(j).isSpace())
                ++j;
            int fenceCount = 0;
            while (j + fenceCount < lineEnd && markdown.at(j + fenceCount) == markdown.at(j))
                ++fenceCount;
            if (fenceCount >= 3 && j < lineEnd
                && (markdown.at(j) == QLatin1Char('`') || markdown.at(j) == QLatin1Char('~'))) {
                if (!inFence) { inFence = true; fenceChar = markdown.at(j); }
                else if (fenceChar == markdown.at(j)) inFence = false;
                // Consume the leading whitespace + fence run as one step so the
                // fence's own backtick/tilde characters never reach the inline-
                // code toggle below -- otherwise the closing fence (inFence
                // just turned false here, in the same iteration) falls through
                // to that toggle and its 3 backticks flip inInlineCode on.
                out += markdown.mid(i, j + fenceCount - i);
                i = j + fenceCount;
                continue;
            }
        }

        const bool atLineStart = (i == 0 || markdown.at(i - 1) == QLatin1Char('\n'));
        const QChar ch = markdown.at(i);

        if (!inFence && ch == QLatin1Char('`')) {
            inInlineCode = !inInlineCode;
            out += ch;
            ++i;
            continue;
        }

        if (!inFence && !inInlineCode && atLineStart) {
            const bool dollarBlock = ch == QLatin1Char('$') && i + 1 < n && markdown.at(i + 1) == QLatin1Char('$');
            const bool bracketBlock = ch == QLatin1Char('\\') && i + 1 < n && markdown.at(i + 1) == QLatin1Char('[');
            if (dollarBlock || bracketBlock) {
                const QString closeDelim = dollarBlock ? QStringLiteral("$$") : QStringLiteral("\\]");
                const int end = markdown.indexOf(closeDelim, i + 2);
                // Only wrap when the block is "clean": the closer is followed
                // by end-of-string or a newline, matching the conventional
                // display-math-as-its-own-paragraph form.
                if (end > i && (end + 2 == n || markdown.at(end + 2) == QLatin1Char('\n'))) {
                    const QString block = markdown.mid(i, end + 2 - i);
                    // Fenced divs are a block-level construct and (unlike bare
                    // $$ math, which the reader special-cases) are only
                    // recognized when blank-line-separated from surrounding
                    // text -- without it the ":::" markers stay literal
                    // paragraph text instead of becoming a Div. The blank lines
                    // also end a preceding paragraph, so math written directly
                    // below a line of text becomes its own display block.
                    out += QStringLiteral("\n\n::: {custom-style=\"FastMDCenteredMath\"}\n")
                         + block + QStringLiteral("\n:::\n\n");
                    i = end + 2;
                    continue;
                }
            }
        }

        out += ch;
        ++i;
    }
    return out;
}

// Resolve a FastMD export-styling asset bundled next to the executable (copied
// there at build/deploy time by CMake). Returns empty if it isn't present, so
// every call site degrades to the converter's own defaults instead of failing.
static QString bundledExportAsset(const QString& relPath)
{
    const QString path = QCoreApplication::applicationDirPath()
        + QLatin1Char('/') + relPath;
    return QFileInfo::exists(path) ? path : QString();
}

// The RTF writer hardcodes table appearance directly into the generated
// row/cell control words (no template lever exists, unlike DOCX/ODT), emitting
// only a plain black rule under the header row and no grid at all. This patches
// the already-written .rtf text to add a uniform light-gray grid on every cell,
// header shading + bold, matching the app's HTML/PDF table look as closely as
// RTF's per-cell (not per-table) border model allows.
static QString patchRtfTableStyling(const QString& rtf)
{
    static const QString colorTblOld = QStringLiteral("{\\colortbl;\\red255\\green0\\blue0;\\red9\\green105\\blue218;}");
    static const QString colorTblNew = QStringLiteral("{\\colortbl;\\red255\\green0\\blue0;\\red9\\green105\\blue218;\\red208\\green215\\blue222;\\red240\\green242\\blue244;}");
    if (!rtf.contains(colorTblOld))
        return rtf; // Converter/template output changed shape -- leave untouched.

    // The writer emits CRLF line endings; normalize to bare \n for matching below
    // and restore CRLF on the way out.
    QString patched = rtf;
    patched.replace(QStringLiteral("\r\n"), QStringLiteral("\n"));
    patched.replace(colorTblOld, colorTblNew);
    // Color index 3 = grid border (#D0D7DE), index 4 = header shading (#F0F2F4).

    static const QString rowPrefix = QStringLiteral("\\trowd \\trgaph120\n");
    static const QString rowMiddleEnd = QStringLiteral("\n\\trkeep\\intbl");
    static const QString headerMarker = QStringLiteral("\\clbrdrb\\brdrs");
    static const QString cellxTok = QStringLiteral("\\cellx");
    static const QString borderCodes = QStringLiteral(
        "\\clbrdrt\\brdrs\\brdrw10\\brdrcf3"
        "\\clbrdrl\\brdrs\\brdrw10\\brdrcf3"
        "\\clbrdrb\\brdrs\\brdrw10\\brdrcf3"
        "\\clbrdrr\\brdrs\\brdrw10\\brdrcf3");
    static const QString headerShade = QStringLiteral("\\clshdng10000\\clcbpat4");
    static const QString rowTerminator = QStringLiteral("\\intbl\\row}");
    static const QString cellParaPrefix = QStringLiteral("\\pard\\intbl \\ql \\f0 \\sa0 \\li0 \\fi0 ");
    static const QString parEnd = QStringLiteral("\\par");

    QString out;
    out.reserve(patched.size() + 4096);
    int pos = 0;
    while (true) {
        const int start = patched.indexOf(rowPrefix, pos);
        if (start < 0) { out += patched.mid(pos); break; }
        const int midStart = start + rowPrefix.size();
        const int midEnd = patched.indexOf(rowMiddleEnd, midStart);
        if (midEnd < 0) { out += patched.mid(pos); break; }
        const int termPos = patched.indexOf(rowTerminator, midEnd);
        if (termPos < 0) { out += patched.mid(pos); break; }

        out += patched.mid(pos, start - pos);

        const QString middle = patched.mid(midStart, midEnd - midStart);
        const bool isHeader = middle.contains(headerMarker);

        QString newMiddle;
        int p = 0;
        while (true) {
            const int c = middle.indexOf(cellxTok, p);
            if (c < 0) break;
            int numEnd = c + cellxTok.size();
            while (numEnd < middle.size() && middle.at(numEnd).isDigit()) ++numEnd;
            if (isHeader) newMiddle += headerShade;
            newMiddle += borderCodes;
            newMiddle += middle.mid(c, numEnd - c);
            p = numEnd;
        }

        QString cellContent = patched.mid(midEnd + rowMiddleEnd.size(), termPos - (midEnd + rowMiddleEnd.size()));
        if (isHeader) {
            QString bolded;
            int cp = 0;
            while (true) {
                const int pfx = cellContent.indexOf(cellParaPrefix, cp);
                if (pfx < 0) { bolded += cellContent.mid(cp); break; }
                const int textStart = pfx + cellParaPrefix.size();
                const int parPos = cellContent.indexOf(parEnd, textStart);
                if (parPos < 0) { bolded += cellContent.mid(cp); break; }
                bolded += cellContent.mid(cp, pfx - cp);
                bolded += cellParaPrefix;
                bolded += QStringLiteral("\\b ");
                bolded += cellContent.mid(textStart, parPos - textStart);
                bolded += QStringLiteral("\\b0");
                bolded += parEnd;
                cp = parPos + parEnd.size();
            }
            cellContent = bolded;
        }

        out += rowPrefix + newMiddle + rowMiddleEnd + cellContent + rowTerminator;
        pos = termPos + rowTerminator.size();
    }
    out.replace(QStringLiteral("\n"), QStringLiteral("\r\n"));
    return out;
}

// The ODT writer hardcodes each table's per-cell border styles directly
// into content.xml (fo:border="none"), ignoring --reference-doc entirely for
// this -- unlike named paragraph/character styles (e.g. header bold comes from
// the reference doc's "Table Heading" style and needs no patching). This
// rewrites the just-written .odt in place to give cells a uniform light-gray
// border and the header row a background fill, matching the HTML/PDF look.
static void patchOdtTableBorders(const QString& odtPath)
{
    QZipReader reader(odtPath);
    if (!reader.isReadable())
        return;

    const QList<QZipReader::FileInfo> entries = reader.fileInfoList();
    QHash<QString, QByteArray> data;
    for (const auto& info : entries) {
        if (info.isFile)
            data.insert(info.filePath, reader.fileData(info.filePath));
    }
    reader.close();

    QString content = QString::fromUtf8(data.value(QStringLiteral("content.xml")));
    if (content.isEmpty())
        return;

    static const QRegularExpression headerCellStyleRe(
        QStringLiteral(R"(<style:style style:name="TableHeaderRowCell" style:family="table-cell">\s*<style:table-cell-properties fo:border="none"\s*/>\s*</style:style>)"));
    static const QRegularExpression rowCellStyleRe(
        QStringLiteral(R"(<style:style style:name="TableRowCell" style:family="table-cell">\s*<style:table-cell-properties fo:border="none"\s*/>\s*</style:style>)"));

    if (!content.contains(headerCellStyleRe) || !content.contains(rowCellStyleRe))
        return; // Converter output changed shape -- leave the file untouched.

    content.replace(headerCellStyleRe, QStringLiteral(
        "<style:style style:name=\"TableHeaderRowCell\" style:family=\"table-cell\">"
        "<style:table-cell-properties fo:border=\"0.5pt solid #D0D7DE\" fo:background-color=\"#F0F2F4\" />"
        "</style:style>"));
    content.replace(rowCellStyleRe, QStringLiteral(
        "<style:style style:name=\"TableRowCell\" style:family=\"table-cell\">"
        "<style:table-cell-properties fo:border=\"0.5pt solid #D0D7DE\" />"
        "</style:style>"));
    data[QStringLiteral("content.xml")] = content.toUtf8();

    const QString tempPath = odtPath + QStringLiteral(".tmp");
    QFile::remove(tempPath);
    {
        QZipWriter writer(tempPath);
        for (const auto& info : entries) {
            if (info.isDir) {
                writer.addDirectory(info.filePath);
            } else if (info.isFile) {
                writer.setCompressionPolicy(info.filePath == QStringLiteral("mimetype")
                    ? QZipWriter::NeverCompress : QZipWriter::AutoCompress);
                writer.addFile(info.filePath, data.value(info.filePath));
            }
        }
        writer.close();
        if (writer.status() != QZipWriter::NoError) {
            QFile::remove(tempPath);
            return;
        }
    }

    QFile::remove(odtPath);
    QFile::rename(tempPath, odtPath);
}

// The editor command deliberately writes literal HTML because that is the
// portable source representation used by the live renderer. The converter's
// Pandoc-Markdown reader recognizes ==mark== as a native Span, however, whereas
// raw HTML is discarded by several non-HTML writers. Convert only exact, balanced <mark> tags outside code.
// Attribute-bearing HTML is left alone: it was authored markup, not the
// command's wire format, and rewriting it could lose semantics.
static QString normalizeMarksForConverter(const QString& markdown, bool rtf)
{
    const QString open = QStringLiteral("<mark>");
    const QString close = QStringLiteral("</mark>");
    if (!markdown.contains(open, Qt::CaseInsensitive))
        return markdown;
    QString out;
    out.reserve(markdown.size());
    bool inFence = false;
    QChar fence;

    for (int i = 0; i < markdown.size();) {
        const bool lineStart = i == 0 || markdown.at(i - 1) == QLatin1Char('\n');
        if (lineStart) {
            int first = i;
            while (first < markdown.size() && (markdown.at(first) == QLatin1Char(' ') || markdown.at(first) == QLatin1Char('\t')))
                ++first;
            if (first + 2 < markdown.size()
                && (markdown.at(first) == QLatin1Char('`') || markdown.at(first) == QLatin1Char('~'))
                && markdown.at(first + 1) == markdown.at(first) && markdown.at(first + 2) == markdown.at(first)) {
                const QChar currentFence = markdown.at(first);
                if (!inFence) { inFence = true; fence = currentFence; }
                else if (fence == currentFence) inFence = false;
            }
        }

        if (inFence) {
            out += markdown.at(i++);
            continue;
        }

        // Copy complete inline-code spans unchanged. A run length is used so
        // code containing a literal single backtick remains protected too.
        if (markdown.at(i) == QLatin1Char('`')) {
            int run = 1;
            while (i + run < markdown.size() && markdown.at(i + run) == QLatin1Char('`'))
                ++run;
            const QString delimiter(run, QLatin1Char('`'));
            const int end = markdown.indexOf(delimiter, i + run);
            if (end >= 0) {
                out += markdown.mid(i, end + run - i);
                i = end + run;
                continue;
            }
        }

        if (markdown.at(i) == QLatin1Char('<') && (i == 0 || markdown.at(i - 1) != QLatin1Char('\\'))
            && QStringView(markdown).mid(i, open.size()).compare(open, Qt::CaseInsensitive) == 0) {
            const int closeAt = markdown.indexOf(close, i + open.size(), Qt::CaseInsensitive);
            if (closeAt >= 0) {
                const QString content = markdown.mid(i + open.size(), closeAt - i - open.size());
                // The == delimiter is unambiguous only when it is not
                // already part of the selected source. Keep exotic/manual HTML
                // intact instead of risking a different parse.
                if (!content.contains(QStringLiteral("=="))) {
                    if (rtf) {
                        // The RTF writer drops native mark Spans. Raw RTF
                        // controls survive; patchRtfMarkHighlight() resolves
                        // this sentinel to a real color-table index afterward.
                        out += QStringLiteral("`\\highlight9999 `{=rtf}") + content
                            + QStringLiteral("`\\highlight0`{=rtf}");
                    } else {
                        out += QStringLiteral("==") + content + QStringLiteral("==");
                    }
                    i = closeAt + close.size();
                    continue;
                }
            }
        }
        out += markdown.at(i++);
    }
    return out;
}

// Replace the RTF sentinel emitted above with a real highlight color. Appending
// to an existing table avoids perturbing the writer's own text/link color indices;
// documents with no table receive the smallest valid one.
static QString patchRtfMarkHighlight(QString rtf)
{
    static const QString sentinel = QStringLiteral("\\highlight9999");
    if (!rtf.contains(sentinel))
        return rtf;

    const QString color = QStringLiteral("\\red255\\green243\\blue184;");
    const int colorStart = rtf.indexOf(QStringLiteral("{\\colortbl"));
    int index = 1;
    if (colorStart >= 0) {
        const int colorEnd = rtf.indexOf(QLatin1Char('}'), colorStart);
        if (colorEnd >= 0) {
            const QString table = rtf.mid(colorStart, colorEnd - colorStart);
            index = table.count(QLatin1Char(';'));
            rtf.insert(colorEnd, color);
        }
    } else {
        const int headerEnd = rtf.indexOf(QLatin1Char(' '));
        const int insertAt = headerEnd >= 0 ? headerEnd : 0;
        rtf.insert(insertAt, QStringLiteral("{\\colortbl;") + color + QStringLiteral("}"));
    }
    rtf.replace(sentinel, QStringLiteral("\\highlight%1").arg(index));
    return rtf;
}

static QString normalizeCalloutsForConverter(const QString& markdown)
{
    QStringList lines = markdown.split(QLatin1Char('\n'), Qt::KeepEmptyParts);
    static const QRegularExpression marker(
        QStringLiteral(R"(^([ \t]*>[ \t]*)\\?\[!([A-Za-z]+)\\?\][ \t]*$)"),
        QRegularExpression::CaseInsensitiveOption);
    static const QStringList supported = { QStringLiteral("NOTE"), QStringLiteral("TIP"),
        QStringLiteral("WARNING"), QStringLiteral("IMPORTANT"), QStringLiteral("CAUTION") };
    bool inFence = false;
    QChar fence;
    for (int i = 0; i < lines.size(); ++i) {
        const QString trimmed = lines.at(i).trimmed();
        if (trimmed.startsWith(QStringLiteral("```")) || trimmed.startsWith(QStringLiteral("~~~"))) {
            const QChar current = trimmed.at(0);
            if (!inFence) { inFence = true; fence = current; }
            else if (fence == current) inFence = false;
            continue;
        }
        if (inFence) continue;
        const QRegularExpressionMatch match = marker.match(lines.at(i));
        if (!match.hasMatch() || !supported.contains(match.captured(2).toUpper())) continue;
        const QString previous = i > 0 ? lines.at(i - 1).trimmed() : QString();
        if (!previous.isEmpty() && previous.startsWith(QLatin1Char('>'))) continue;
        lines[i] = match.captured(1) + QStringLiteral("**")
            + match.captured(2).toUpper() + QStringLiteral("**");
    }
    return lines.join(QLatin1Char('\n'));
}

// The Pandoc-Markdown dialect FastMD writes, as the converter's reader name.
QString converterReaderFormat()
{
    return QStringLiteral("markdown+autolink_bare_uris+definition_lists+emoji+fenced_divs+footnotes+gfm_auto_identifiers+mark+pipe_tables+raw_attribute+raw_html+strikeout+subscript+superscript+task_lists+tex_math_dollars+tex_math_single_backslash")
        + (ExportManager::renderSingleLineBreaksEnabled() ? QStringLiteral("+hard_line_breaks") : QString());
}

// The converter's dialect has features FastMD's Markdown does not: "@name"
// became a bibliography citation, which stops Typst, "\word" outside math was
// taken for LaTeX and dropped, and "| text" and "(@)" changed meaning. They are
// text in the preview, which also reads "\\(...\\)" as math.
QString typstReaderFormat()
{
    return converterReaderFormat() + QStringLiteral("+tex_math_double_backslash-citations-raw_tex-line_blocks-example_lists");
}

// Tags fastmd-html.lua rebuilds; other documents do not pay for that filter.
bool hasBlockHtml(const QString& markdown)
{
    if (!markdown.contains(QStringLiteral("</")) && !markdown.contains(QStringLiteral("<hr")))
        return false;
    static const QRegularExpression blockRe(
        QStringLiteral(R"(<(?:table|ul|ol|dl|details|blockquote|center|figure|pre|hr|p|h[1-6])\b)"),
        QRegularExpression::CaseInsensitiveOption);
    return blockRe.match(markdown).hasMatch();
}

// The converter's names for shortcodes it does not know or draws differently
// from the preview (emojiNames() in MarkdownExtensions.cpp), outside code spans.
QString renameEmojiForTypst(const QString& line)
{
    static const QRegularExpression emojiRe(QStringLiteral(R"(`+|:(folder|globe|phone|email):)"));
    QString out;
    qsizetype last = 0;
    qsizetype at = 0;
    for (;;) {
        const QRegularExpressionMatch match = emojiRe.match(line, at);
        if (!match.hasMatch())
            break;
        at = match.capturedEnd();
        const QStringView name = match.capturedView(1);
        if (name.isEmpty()) {
            // A code span ends at the next run of as many backticks.
            const qsizetype ticks = match.capturedLength();
            for (qsizetype i = at; i < line.size(); ++i) {
                qsizetype run = 0;
                while (i + run < line.size() && line.at(i + run) == u'`')
                    ++run;
                if (run == ticks) {
                    at = i + run;
                    break;
                }
                i += run;
            }
            continue;
        }
        out += QStringView(line).mid(last, match.capturedStart() - last);
        out += name == u"folder" ? QStringLiteral(":file_folder:")
             : name == u"globe"  ? QStringLiteral(":earth_africa:")
             : name == u"phone"  ? QStringLiteral(":iphone:")
                                 : QStringLiteral(":envelope:");
        last = at;
    }
    return out + QStringView(line).mid(last);
}

// Any plain line can be a term unless it starts another block or introduces
// something with a colon, as in MarkdownExtensions.
bool isDefinitionTerm(const QString& text)
{
    static const QString starters = QStringLiteral(":#>|<");
    static const QString bullets = QStringLiteral("-*+");
    const bool list = bullets.contains(text.at(0)) && (text.size() == 1 || text.at(1).isSpace());
    return !list && !starters.contains(text.at(0)) && !text.endsWith(u':')
        && !text.contains(QStringLiteral("```")) && !text.contains(QStringLiteral("~~~"));
}

// Blocks that interrupt a paragraph in CommonMark (and so in the preview and
// Standard PDF) need a blank line before them in the converter's dialect, which
// otherwise runs "Intro:\n- a\n- b" together. Adds only those blank lines:
// bullets and lists starting at 1 after paragraph text, headings and quotes
// after anything. A wrapped line such as "1986. A year" stays text. It also
// tags each footnote definition with its number ("`n`{=fastmd-note}", read and
// removed by fastmd-typst.lua) so a note cited twice is one footnote, and joins
// the terms that share a definition ("A\nB\n: text"), of which the converter
// knows only one. Finished tasks become "\u2611", as in the preview.
QString prepareBlocksForTypst(const QString& markdown)
{
    static const QRegularExpression listRe(QStringLiteral(R"(^(?:[-*+]|1[.)])[ \t]+\S)"));
    static const QRegularExpression anyListRe(QStringLiteral(R"(^(?:[-*+]|\d{1,9}[.)])(?:[ \t]|$))"));
    static const QRegularExpression headingRe(QStringLiteral(R"(^#{1,6}[ \t]+\S)"));
    static const QRegularExpression ruleRe(QStringLiteral(R"(^([-*_])(?:[ \t]*\1){2,}[ \t]*$)"));
    static const QRegularExpression escapedAlertRe(QStringLiteral(R"(\\\[!([A-Za-z]+)\\\])"));
    static const QRegularExpression noteRe(QStringLiteral(R"(^\[\^[^\]\s]+\]:[ \t]*)"));
    static const QRegularExpression taskRe(QStringLiteral(R"(^(?:[-*+]|\d{1,9}[.)])[ \t]+(\[[xX]\]) )"));
    static const QRegularExpression notePlainRe(QStringLiteral(R"(^[^\s\-*+>#`~|:<$\d])"));

    const qsizetype bodyOffset = ExportManager::findYamlFrontMatter(markdown).bodyOffset;
    const QStringList lines = markdown.mid(bodyOffset).split(QLatin1Char('\n'));
    QStringList out;
    out.reserve(lines.size() + 16);

    enum class Block { None, Paragraph, Note, Html, Other };
    Block block = Block::None;
    QString previousPrefix;
    QChar fence;
    int fenceLength = 0;
    bool inDisplayMath = false;
    int notes = 0;
    const bool hasOwnEmoji = markdown.contains(QStringLiteral(":folder:")) || markdown.contains(QStringLiteral(":globe:"))
        || markdown.contains(QStringLiteral(":phone:")) || markdown.contains(QStringLiteral(":email:"));
    qsizetype termsStart = -1; // first line in `out` of a paragraph that may be terms
    bool afterDefinition = false;
    bool termAfterDefinition = false;
    for (const QString& line : lines) {
        // Quote markers, then the indentation and text after them.
        qsizetype start = 0;
        for (qsizetype i = 0; i < line.size(); ++i) {
            const QChar c = line.at(i);
            if (c == u'>' && i - start <= 3)
                start = i + 1;
            else if (c != u' ')
                break;
        }
        const QString prefix = line.left(start).remove(u' ');
        const QString text = line.mid(start).trimmed();
        qsizetype indent = 0;
        while (start + indent < line.size() && line.at(start + indent) == u' ')
            ++indent;
        if (start > 0 && indent > 0)
            --indent; // the space that belongs to ">"

        int run = 0;
        if (text.startsWith(u'`') || text.startsWith(u'~')) {
            while (run < text.size() && text.at(run) == text.at(0))
                ++run;
        }
        if (fenceLength > 0) {
            if (run >= fenceLength && text.at(0) == fence && run == text.size())
                fenceLength = 0;
            out << line;
            continue;
        }
        if (run >= 3 && !(text.at(0) == u'`' && text.indexOf(u'`', run) >= 0)) {
            fence = text.at(0);
            fenceLength = run;
            block = Block::None;
            previousPrefix = prefix;
            out << line;
            continue;
        }
        if (inDisplayMath) {
            inDisplayMath = text.count(QStringLiteral("$$")) % 2 == 0;
            out << line;
            continue;
        }
        if (text.isEmpty()) {
            block = Block::None;
            termsStart = -1;
            afterDefinition = false;
            previousPrefix = prefix;
            out << line;
            continue;
        }

        const bool heading = indent <= 3 && text.startsWith(u'#') && headingRe.match(text).hasMatch();
        const bool deeperQuote = prefix.size() > previousPrefix.size();
        const bool list = !ruleRe.match(text).hasMatch() && listRe.match(text).hasMatch();
        const bool interrupts = heading || deeperQuote
            || (list && ((block == Block::Paragraph && indent <= 3)
                         || (block == Block::Note && indent <= 7)
                         || prefix.size() < previousPrefix.size()));
        if (block != Block::None && block != Block::Html && interrupts) {
            out << (deeperQuote ? previousPrefix : prefix);
            block = Block::None;
        }

        const bool definition = indent <= 3 && text.size() > 2 && text.at(0) == u':' && text.at(1).isSpace();
        if (definition && termsStart >= 0 && (termAfterDefinition || out.size() - termsStart > 1)) {
            QStringList terms = out.mid(termsStart);
            for (QString& term : terms)
                term = term.mid(start).trimmed();
            out.resize(termsStart);
            if (termAfterDefinition)
                out << prefix; // otherwise text of the definition above
            out << line.left(start) + terms.join(QStringLiteral("`#linebreak()`{=typst}"));
        }
        termAfterDefinition = afterDefinition && !definition && indent <= 3;
        afterDefinition = definition || (afterDefinition && indent > 3);
        if (definition || indent > 3 || !isDefinitionTerm(text))
            termsStart = -1;
        else if (block == Block::None || termAfterDefinition)
            termsStart = out.size();

        QString emitted = line;
        // The converter would read an escaped "\\[!NOTE\\]" as display math.
        if (start > 0 && text.startsWith(QStringLiteral("\\[!")))
            emitted.replace(escapedAlertRe, QStringLiteral("[!\\1]"));
        if (indent <= 3 && text.startsWith(QStringLiteral("[^"))) {
            const QRegularExpressionMatch note = noteRe.match(text);
            if (note.hasMatch()) {
                block = Block::Note;
                const qsizetype at = line.indexOf(u'[', start) + note.capturedLength();
                if (notePlainRe.match(text.mid(note.capturedLength())).hasMatch())
                    emitted.insert(at, QStringLiteral("`%1`{=fastmd-note}").arg(++notes));
            }
        }
        if (text.contains(QStringLiteral("[x] "), Qt::CaseInsensitive)) {
            const QRegularExpressionMatch task = taskRe.match(text);
            if (task.hasMatch())
                emitted.replace(line.indexOf(text.at(0), start) + task.capturedStart(1), 3, QChar(0x2611));
        }
        const bool indentedCode = indent > 3 && block == Block::None;
        if (hasOwnEmoji && !indentedCode && text.contains(u':'))
            emitted = renameEmojiForTypst(emitted);
        if (heading && block != Block::Html)
            block = Block::None;
        else if (block == Block::None)
            block = text.startsWith(u'<') ? Block::Html
                : text.startsWith(u':') || anyListRe.match(text).hasMatch() ? Block::Other : Block::Paragraph;
        inDisplayMath = text.count(QStringLiteral("$$")) % 2 != 0;
        previousPrefix = prefix;
        out << emitted;
    }
    return markdown.left(bodyOffset) + out.join(QLatin1Char('\n'));
}

// The editor text as every converter export receives it. Professional PDF
// keeps the [!NOTE] markers: its Lua filter turns them into styled callouts.
QString converterInputMarkdown(const QString& markdown, const QString& formatLabel,
                               bool professionalPdf = false)
{
    // Keep the inline [TOC] placeholder non-destructive in the editor while
    // giving the converter the same generated list used by the MD4C HTML paths.
    QString effectiveMarkdown = MarkdownToc::analyze(markdown).expandedMarkdown;
    effectiveMarkdown = professionalPdf ? prepareBlocksForTypst(effectiveMarkdown)
                                        : normalizeCalloutsForConverter(effectiveMarkdown);
    effectiveMarkdown = normalizeMarksForConverter(effectiveMarkdown,
                                                   formatLabel == QStringLiteral("RTF"));
    // FastMD's page-break command inserts a raw-HTML div that only the WebView2
    // preview/HTML/PDF paths understand. The LaTeX, RTF and Typst writers drop
    // unrecognized raw HTML silently, so translate it into a writer-specific
    // raw block (consumed via the raw_attribute reader extension) that
    // actually forces a page break in the generated document.
    static const QRegularExpression pageBreakDivRe(
        QStringLiteral(R"(<div\s+style\s*=\s*"break-after:\s*page;?"\s*>\s*</div>)"),
        QRegularExpression::CaseInsensitiveOption);
    if (formatLabel == QStringLiteral("LaTeX"))
        effectiveMarkdown.replace(pageBreakDivRe, QStringLiteral("\n\n```{=latex}\n\\newpage\n```\n\n"));
    else if (formatLabel == QStringLiteral("RTF"))
        effectiveMarkdown.replace(pageBreakDivRe, QStringLiteral("\n\n```{=rtf}\n\\page\n```\n\n"));
    else if (formatLabel == QStringLiteral("Typst"))
        effectiveMarkdown.replace(pageBreakDivRe, QStringLiteral("\n\n```{=typst}\n#pagebreak()\n```\n\n"));
    return effectiveMarkdown;
}

} // namespace

// ---------------------------------------------------------------------------
QString ExportManager::odtReferenceDocPath()
{
    // Bundled next to the executable (copied there at build/deploy time). This
    // is Pandoc's default reference.odt plus one extra paragraph style,
    // "FastMDCenteredMath" -- see resources/odt/reference-fastmd.odt.
    const QString path = QCoreApplication::applicationDirPath()
        + QStringLiteral("/odt/reference-fastmd.odt");
    return QFileInfo::exists(path) ? path : QString();
}

// ---------------------------------------------------------------------------
QString ExportManager::docxReferenceDocPath()
{
    // Bundled next to the executable (copied there at build/deploy time). This
    // is Pandoc's default reference.docx with the "Table" style given a
    // bordered grid + header shading matching the app's HTML/PDF table look --
    // see resources/docx/reference-fastmd.docx.
    const QString path = QCoreApplication::applicationDirPath()
        + QStringLiteral("/docx/reference-fastmd.docx");
    return QFileInfo::exists(path) ? path : QString();
}

// ---------------------------------------------------------------------------
QString ExportManager::converterExecutablePath()
{
    // Only the copy bundled next to the executable. A converter found on PATH
    // would be an unpinned, unverified program of unknown version.
    const QString bundled = QCoreApplication::applicationDirPath()
        + QStringLiteral("/tools/weavon/weavon.exe");
    return QFileInfo::exists(bundled) ? bundled : QString();
}

// ---------------------------------------------------------------------------
bool ExportManager::markdownToTypstBody(const QString& markdown, const QString& luaFilter,
                                        QString* body, QString* error, QString* warnings,
                                        const std::atomic_bool* cancel)
{
    const auto fail = [error](const QString& message) {
        if (error)
            *error = message;
        return false;
    };
    const QString converter = converterExecutablePath();
    if (converter.isEmpty())
        return fail(QObject::tr("The bundled document converter (tools\\weavon\\weavon.exe) is missing. "
                                "Repair or reinstall FastMD."));

    // Image paths stay as written: the Typst writer does not read images, and
    // TypstExport resolves them against the document's folder afterwards.
    QTemporaryDir workDir;
    if (!workDir.isValid())
        return fail(QObject::tr("Could not create a temporary folder."));
    const QString inputPath = workDir.filePath(QStringLiteral("document.md"));
    const QString outputPath = workDir.filePath(QStringLiteral("document.typ"));
    QElapsedTimer stage;
    stage.start();
    const QString text = converterInputMarkdown(markdown, QStringLiteral("Typst"), true);
    {
        QFile input(inputPath);
        const QByteArray bytes = text.toUtf8();
        if (!input.open(QIODevice::WriteOnly) || input.write(bytes) != bytes.size())
            return fail(QObject::tr("Could not write a temporary file."));
    }

    // The converter refuses to change a document of more than 1.5 million nodes;
    // fastmd-large.lua is a slower way around that.
    QStringList filters;
    QString largeFilter;
    if (!luaFilter.isEmpty()) {
        const QDir filterDir = QFileInfo(luaFilter).dir();
        const QString htmlFilter = filterDir.filePath(QStringLiteral("fastmd-html.lua"));
        if (hasBlockHtml(text) && QFileInfo::exists(htmlFilter))
            filters << htmlFilter;
        filters << luaFilter;
        largeFilter = filterDir.filePath(QStringLiteral("fastmd-large.lua"));
        if (!QFileInfo::exists(largeFilter))
            largeFilter.clear();
    }
    bool large = !largeFilter.isEmpty() && text.size() > 6000000;
    qCDebug(lcConverter, "preprocessing: %lld ms", stage.restart());

    QString stderrText;
    for (;;) {
#ifdef Q_OS_WIN
        ConverterProcess::Job job;
#endif
        QProcess proc;
#ifdef Q_OS_WIN
        if (!job.configure(proc))
            return fail(QObject::tr("Could not start the document converter."));
#endif
        QStringList args;
        args << QStringLiteral("--compat=pandoc") << QDir::toNativeSeparators(inputPath)
             << QStringLiteral("-f") << typstReaderFormat()
             << QStringLiteral("-t") << QStringLiteral("typst")
             << QStringLiteral("--wrap=none");
        for (const QString& filter : large ? QStringList { largeFilter } : filters)
            args << QStringLiteral("--lua-filter=") + QDir::toNativeSeparators(filter);
        args << QStringLiteral("-o") << QDir::toNativeSeparators(outputPath);
        if (AppShutdown::started() || (cancel && cancel->load()))
            return false;
        proc.setWorkingDirectory(workDir.path());
        proc.start(converter, args);
        // A few seconds even for 14 MB; the margin is for slow machines.
        const int timeoutMs = 60000 + int(qMin<qsizetype>(text.size() / 1000 * 20, 600000));
        bool ok = waitForProcessBounded(proc, 10000, timeoutMs, cancel);
        const bool timedOut = !ok && proc.error() == QProcess::Timedout;
#ifdef Q_OS_WIN
        if (!ok)
            job.stop();
#endif
        if (ok)
            ok = proc.exitStatus() == QProcess::NormalExit && proc.exitCode() == 0;
        qCDebug(lcConverter, "converter%s: %lld ms", large ? " (large document)" : "", stage.restart());
        stderrText = QString::fromUtf8(proc.readAllStandardError()).trimmed();
        if (ok)
            break;
        if (cancel && cancel->load())
            return false;
        const bool limit = stderrText.contains(QStringLiteral("the Lua AST reached the"));
        if (limit && !large && !largeFilter.isEmpty()) {
            large = true;
            continue;
        }
        qWarning("Professional PDF: converter failed (exit %d): %s", proc.exitCode(),
                 qPrintable(stderrText.right(4000)));
        if (timedOut)
            return fail(QObject::tr("The document converter took too long and was stopped. The document may be "
                                    "too large: export it in parts, or use the standard PDF export."));
        if (limit)
            return fail(QObject::tr("The document is too large for the document converter: export it in parts, "
                                    "or use the standard PDF export."));
        return fail(QObject::tr("The document converter failed.\n\n%1").arg(stderrText.right(2000)));
    }
    if (!stderrText.isEmpty()) {
        qWarning("Professional PDF: %s", qPrintable(stderrText.left(4000)));
        if (warnings)
            *warnings = stderrText;
    }

    QFile output(large ? outputPath + QStringLiteral(".parts") : outputPath);
    if (!output.open(QIODevice::ReadOnly))
        return fail(QObject::tr("The document converter produced no output."));
    if (body)
        *body = QString::fromUtf8(output.readAll());
    return true;
}

// ---------------------------------------------------------------------------
bool ExportManager::exportDocx(const QString& markdown, const QString& filePath, const QString& docPath, QWidget* parent)
{
    return exportViaConverter(markdown, filePath, docPath, QString(), QStringLiteral("DOCX"), {}, parent);
}

// ---------------------------------------------------------------------------
QString ExportManager::epubTitleMetadata(const QString& title)
{
    // The value is read as Markdown with FastMD's extensions, where a
    // backslash escape is not enough: "\[" opens TeX display math. A numeric
    // character reference is always literal text, so every ASCII punctuation
    // character is written as one (which also keeps quotes and backslashes out
    // of the YAML scalar).
    QString escaped;
    escaped.reserve(title.size() * 2);
    for (const QChar ch : title) {
        if (ch.unicode() < 0x20 || ch.unicode() == 0x7F)
            continue;
        if (ch.unicode() < 0x80 && (ch.isPunct() || ch.isSymbol()))
            escaped += QStringLiteral("&#%1;").arg(int(ch.unicode()));
        else
            escaped += ch;
    }
    return QStringLiteral("---\ntitle: \"") + escaped + QStringLiteral("\"\n---\n");
}

// ---------------------------------------------------------------------------
bool ExportManager::exportViaConverter(const QString& markdown, const QString& filePath, const QString& docPath,
                                       const QString& writerFormat, const QString& formatLabel,
                                       const QStringList& extraArgs, QWidget* parent)
{
    const QString converter = converterExecutablePath();
    if (converter.isEmpty()) {
        qWarning("%s export: bundled converter tools/weavon/weavon.exe is missing", qPrintable(formatLabel));
        if (parent) {
            themedWarning(parent, QObject::tr("Export Failed"),
                QObject::tr("The document converter could not be found.\n\n"
                            "FastMD needs its bundled copy at tools\\weavon\\weavon.exe "
                            "next to the application. Repair or reinstall FastMD to restore it."));
        }
        return false;
    }

    // Write the raw Markdown to a temp .md file next to the source document (if
    // any) so relative image paths resolve, then let the converter convert it.
    const QString tempDir = docPath.isEmpty()
        ? QDir::tempPath()
        : QFileInfo(docPath).absolutePath();
    QTemporaryFile tempMd(QDir(tempDir).filePath(QStringLiteral(".fastmd_export_XXXXXX.md")));
    tempMd.setAutoRemove(true);

    QString effectiveMarkdown = converterInputMarkdown(markdown, formatLabel);

    // Inject the bundled FastMD styling asset for each format so exported
    // documents share the app's visual identity (sans typography, blue links,
    // light code blocks, clean tables) instead of the converter's generic
    // defaults. Each is optional: a missing asset falls back to those defaults.
    QStringList effectiveExtraArgs = extraArgs;
    if (formatLabel == QStringLiteral("DOCX")) {
        const QString refDoc = docxReferenceDocPath();
        if (!refDoc.isEmpty())
            effectiveExtraArgs << QStringLiteral("--reference-doc=") + QDir::toNativeSeparators(refDoc);
    } else if (formatLabel == QStringLiteral("ODT")) {
        // Force display math to stay centered even in viewers (Word) that flatten
        // the centered math frame back to a plain paragraph -- see
        // wrapOdtDisplayMath() above. The reference doc also carries FastMD styles.
        const bool mayHaveDisplayMath = effectiveMarkdown.contains(QStringLiteral("$$"))
            || effectiveMarkdown.contains(QStringLiteral("\\["));
        if (mayHaveDisplayMath)
            effectiveMarkdown = wrapOdtDisplayMath(effectiveMarkdown);
        const QString refDoc = odtReferenceDocPath();
        if (!refDoc.isEmpty())
            effectiveExtraArgs << QStringLiteral("--reference-doc=") + QDir::toNativeSeparators(refDoc);
        // Lua filters restore ==mark== highlighting and give display math
        // written inside a paragraph its own centered paragraph. Each is passed
        // only when the text can contain what it fixes: the math filter visits
        // every paragraph, so the cost depends on paragraph density.
        const QString mathFilter = bundledExportAsset(QStringLiteral("odt/fastmd-odt-math.lua"));
        if (!mathFilter.isEmpty() && mayHaveDisplayMath)
            effectiveExtraArgs << QStringLiteral("--lua-filter=") + QDir::toNativeSeparators(mathFilter);
        const QString highlightFilter = bundledExportAsset(QStringLiteral("odt/fastmd-odt-highlight.lua"));
        if (!highlightFilter.isEmpty() && effectiveMarkdown.contains(QStringLiteral("==")))
            effectiveExtraArgs << QStringLiteral("--lua-filter=") + QDir::toNativeSeparators(highlightFilter);
    } else if (formatLabel == QStringLiteral("EPUB")) {
        const QString css = bundledExportAsset(QStringLiteral("epub/fastmd-epub.css"));
        if (!css.isEmpty())
            effectiveExtraArgs << QStringLiteral("--css=") + QDir::toNativeSeparators(css);
    } else if (formatLabel == QStringLiteral("LaTeX")) {
        const QString header = bundledExportAsset(QStringLiteral("latex/fastmd-header.tex"));
        if (!header.isEmpty())
            effectiveExtraArgs << QStringLiteral("--include-in-header=") + QDir::toNativeSeparators(header);
    } else if (formatLabel == QStringLiteral("RTF")) {
        // The RTF writer hardcodes heading sizes/weights, so the only real
        // lever is the standalone template's font table + default size — swap
        // Helvetica/Courier for the app's Segoe UI / Consolas at 11pt.
        const QString tmpl = bundledExportAsset(QStringLiteral("rtf/fastmd.rtf"));
        if (!tmpl.isEmpty())
            effectiveExtraArgs << QStringLiteral("--template=") + QDir::toNativeSeparators(tmpl);
    }

    // Without a title the EPUB writer names the navigation document after its
    // input file -- the full path of the temporary copy, which would publish
    // the user's profile folder inside the book. A metadata file supplies one
    // without overriding a title the document sets itself.
    QTemporaryFile titleMetadata(QDir(QDir::tempPath()).filePath(QStringLiteral("fastmd_meta_XXXXXX.yaml")));
    if (formatLabel == QStringLiteral("EPUB")) {
        const QString title = QFileInfo(docPath.isEmpty() ? filePath : docPath).completeBaseName();
        if (!titleMetadata.open()) {
            qWarning("EPUB export: could not create the title metadata file");
            return false;
        }
        const QByteArray metadata = epubTitleMetadata(
            title.isEmpty() ? QStringLiteral("Untitled") : title).toUtf8();
        if (titleMetadata.write(metadata) != metadata.size() || !titleMetadata.flush()) {
            qWarning("EPUB export: could not write the title metadata file");
            return false;
        }
        titleMetadata.close();
        effectiveExtraArgs << QStringLiteral("--metadata-file=") + QDir::toNativeSeparators(titleMetadata.fileName());
    }

    if (!tempMd.open()) {
            if (parent)
                themedWarning(parent, QObject::tr("Export Failed"),
                                     QObject::tr("Could not create a temporary file for %1 export.").arg(formatLabel));
            return false;
    }
    QTextStream out(&tempMd);
    out.setEncoding(QStringConverter::Utf8);
    // The converter must receive the editor's original Markdown so it can parse
    // TeX math and emit native equations in formats that support them.
    out << effectiveMarkdown;
    out.flush();
    if (out.status() != QTextStream::Ok || !tempMd.flush()) {
        qWarning("%s export: could not write temporary Markdown", qPrintable(formatLabel));
        return false;
    }
    tempMd.close();

    // Keep an existing export intact until conversion and postprocessing finish.
    const QFileInfo destination(filePath);
    QTemporaryDir outputDir(destination.absolutePath() + QStringLiteral("/.fastmd-export-XXXXXX"));
    if (!outputDir.isValid()) {
        qWarning("%s export: could not create a staging directory", qPrintable(formatLabel));
        return false;
    }
    const QString stagedPath = outputDir.filePath(destination.fileName());

    // The converter resolves relative resource paths (images, includes) against
    // its *working directory*, not the input file, so writing tempMd beside the
    // source document only pays off if the process runs from there too. Without
    // this every relative image is dropped with "Could not fetch resource" --
    // reported as a warning while still exiting 0.
    QString workingDir = tempDir;
    // The RTF writer does not download remote images itself; --extract-media
    // makes the converter fetch them (as it already does for DOCX, ODT and
    // EPUB) into a private folder before writing. That folder's relative name
    // is resolved from a private working directory, with the document's
    // folder as the resource path instead, because the RTF writer prints the
    // rewritten path of an image it cannot embed (SVG): an absolute one would
    // publish the user's temp folder in the document.
    std::optional<QTemporaryDir> rtfMediaDir;
    if (formatLabel == QStringLiteral("RTF")) {
        rtfMediaDir.emplace(QDir(tempDir).filePath(QStringLiteral(".fastmd_rtf_XXXXXX")));
        if (!rtfMediaDir->isValid()) {
            qWarning("RTF export: could not create a temporary media folder");
            return false;
        }
        workingDir = rtfMediaDir->path();
        effectiveExtraArgs << QStringLiteral("--resource-path=..")
                           << QStringLiteral("--extract-media=media");
    }

#ifdef Q_OS_WIN
    ConverterProcess::Job job;
#endif
    QProcess proc;
#ifdef Q_OS_WIN
    if (!job.configure(proc)) {
        qWarning("%s export: could not prepare the converter process job", qPrintable(formatLabel));
        return false;
    }
#endif
    QStringList args;
    // Weavon's Pandoc-compatible interface: the arguments below are Pandoc's.
    args << QStringLiteral("--compat=pandoc")
         << QDir::toNativeSeparators(tempMd.fileName())
         << QStringLiteral("-f") << converterReaderFormat();
    if (!writerFormat.isEmpty())
        args << QStringLiteral("-t") << writerFormat;
    args << effectiveExtraArgs;
    args << QStringLiteral("-o") << QDir::toNativeSeparators(stagedPath);

    if (AppShutdown::started())
        return false;
    proc.setWorkingDirectory(workingDir);
    proc.start(converter, args);
    bool ok = waitForProcessBounded(proc, 10000, 60000);
#ifdef Q_OS_WIN
    if (!ok) {
        job.stop();
        // Windows may still hold the working directory briefly after the job
        // is empty. Retry removal before the temporary directory goes away.
        if (rtfMediaDir) {
            QDir media(rtfMediaDir->path());
            for (int attempt = 0; attempt < 50; ++attempt) {
                if (media.removeRecursively())
                    break;
                QThread::msleep(20);
            }
        }
    }
#endif
    // waitForFinished() reports only that the process ended. A converter that
    // exits non-zero after writing a partial file would otherwise pass.
    if (ok)
        ok = proc.exitStatus() == QProcess::NormalExit && proc.exitCode() == 0;

    const QString stderrText = QString::fromUtf8(proc.readAllStandardError()).trimmed();
    const bool produced = QFileInfo(stagedPath).size() > 0;

    if (!ok || !produced) {
        qWarning("%s export: converter failed (exit %d): %s", qPrintable(formatLabel),
                 proc.exitCode(), qPrintable(stderrText));
        if (parent)
            themedWarning(parent, QObject::tr("Export Failed"),
                                 QObject::tr("The document converter failed to generate the %1 file.\n\n%2")
                                     .arg(formatLabel, stderrText));
        return false;
    }
    if (!stderrText.isEmpty())
        qWarning("%s export: %s", qPrintable(formatLabel), qPrintable(stderrText));

    // The converter warns rather than fails when an image does not make it in -- the
    // file could not be resolved, or it could not be rasterized (what an SVG
    // hits without rsvg-convert). Both leave a document that is structurally
    // fine and visually empty, so say so instead of reporting a plain success.
    if (parent && (stderrText.contains(QStringLiteral("Could not convert image"))
                   || stderrText.contains(QStringLiteral("Could not fetch resource")))) {
        themedWarning(parent, QObject::tr("Image Not Embedded"),
                             QObject::tr("The %1 file was created, but one or more images could not be "
                                         "embedded and will appear blank.\n\n%2")
                                 .arg(formatLabel, stderrText));
    }

    // The writers bake borderless table styling directly into RTF/ODT output
    // regardless of --reference-doc/--template, so patch the written file
    // afterward to add FastMD's table grid. Best-effort: leaves the file
    // untouched if the output shape doesn't match what we expect.
    if (formatLabel == QStringLiteral("RTF")) {
        QFile rtfFile(stagedPath);
        if (rtfFile.open(QIODevice::ReadOnly)) {
            const QString original = QString::fromLatin1(rtfFile.readAll());
            rtfFile.close();
            const QString patched = patchRtfMarkHighlight(patchRtfTableStyling(original));
            QSaveFile patchedFile(stagedPath);
            const QByteArray bytes = patched.toLatin1();
            if (patchedFile.open(QIODevice::WriteOnly) && patchedFile.write(bytes) == bytes.size())
                patchedFile.commit();
        }
    } else if (formatLabel == QStringLiteral("ODT")) {
        patchOdtTableBorders(stagedPath);
    }

    QFile staged(stagedPath);
    QSaveFile output(filePath);
    if (AppShutdown::started() || !staged.open(QIODevice::ReadOnly) || !output.open(QIODevice::WriteOnly))
        return false;
    while (!staged.atEnd()) {
        const QByteArray chunk = staged.read(1024 * 1024);
        if (AppShutdown::started() || chunk.isEmpty() || output.write(chunk) != chunk.size())
            return false;
    }
    return output.commit();
}
