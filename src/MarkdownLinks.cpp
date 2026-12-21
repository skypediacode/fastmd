#include "MarkdownLinks.h"

#include <QRegularExpression>
#include <QStringList>
#include <QVector>

namespace MarkdownLinks {
namespace {

// A paragraph longer than this is only searched around the pointer.
constexpr int kMaxLinesEachWay = 40;

bool isAsciiPunct(QChar c)
{
    const char16_t u = c.unicode();
    return (u >= 0x21 && u <= 0x2f) || (u >= 0x3a && u <= 0x40)
        || (u >= 0x5b && u <= 0x60) || (u >= 0x7b && u <= 0x7e);
}

QString unescaped(const QString& text)
{
    QString out;
    out.reserve(text.size());
    for (int i = 0; i < text.size(); ++i) {
        if (text.at(i) == u'\\' && i + 1 < text.size() && isAsciiPunct(text.at(i + 1)))
            ++i;
        out += text.at(i);
    }
    if (out.contains(u'&')) {
        out.replace(QLatin1String("&lt;"), QLatin1String("<"));
        out.replace(QLatin1String("&gt;"), QLatin1String(">"));
        out.replace(QLatin1String("&quot;"), QLatin1String("\""));
        out.replace(QLatin1String("&#39;"), QLatin1String("'"));
        out.replace(QLatin1String("&amp;"), QLatin1String("&"));
    }
    return out;
}

QString normalizedLabel(const QString& label)
{
    return label.simplified().toCaseFolded();
}

QString withoutQuotePrefix(const QString& line)
{
    int i = 0;
    for (;;) {
        int j = i;
        while (j < line.size() && j - i < 4 && line.at(j) == u' ')
            ++j;
        if (j - i >= 4 || j >= line.size() || line.at(j) != u'>')
            break;
        i = j + 1;
        if (i < line.size() && line.at(i) == u' ')
            ++i;
    }
    return i ? line.mid(i) : line;
}

int indentOf(const QString& line)
{
    int width = 0;
    for (const QChar c : line) {
        if (c == u' ')
            ++width;
        else if (c == u'\t')
            width += 4 - width % 4;
        else
            break;
    }
    return width;
}

bool isListItem(const QString& trimmed)
{
    if (trimmed.isEmpty())
        return false;
    int i = 0;
    if (trimmed.at(0) == u'-' || trimmed.at(0) == u'+' || trimmed.at(0) == u'*') {
        i = 1;
    } else {
        while (i < trimmed.size() && i < 9 && trimmed.at(i) >= u'0' && trimmed.at(i) <= u'9')
            ++i;
        if (i == 0 || i >= trimmed.size() || (trimmed.at(i) != u'.' && trimmed.at(i) != u')'))
            return false;
        ++i;
    }
    return i == trimmed.size() || trimmed.at(i).isSpace();
}

int fenceLength(const QString& trimmed)
{
    if (trimmed.size() < 3 || (trimmed.at(0) != u'`' && trimmed.at(0) != u'~'))
        return 0;
    int n = 0;
    while (n < trimmed.size() && trimmed.at(n) == trimmed.at(0))
        ++n;
    if (n < 3 || (trimmed.at(0) == u'`' && trimmed.indexOf(u'`', n) >= 0))
        return 0;
    return n;
}

struct Span {
    QString href;
    int start = 0;
    int end = 0;
};

// Index of the unescaped ']' closing a label opened just before `from`, or -1.
int labelEnd(const QString& text, int from)
{
    for (int i = from; i < text.size(); ++i) {
        if (text.at(i) == u'\\')
            ++i;
        else if (text.at(i) == u'[')
            return -1;
        else if (text.at(i) == u']')
            return i;
    }
    return -1;
}

int skipSpace(const QString& text, int i)
{
    while (i < text.size() && text.at(i).isSpace())
        ++i;
    return i;
}

// Reads a destination at `i`; returns the index after it, or -1.
int readDestination(const QString& text, int i, QString* href)
{
    const int from = i;
    if (i < text.size() && text.at(i) == u'<') {
        for (++i; i < text.size() && text.at(i) != u'\n' && text.at(i) != u'<'; ++i) {
            if (text.at(i) == u'\\') {
                ++i;
            } else if (text.at(i) == u'>') {
                *href = unescaped(text.mid(from + 1, i - from - 1));
                return i + 1;
            }
        }
        return -1;
    }
    int depth = 0;
    for (; i < text.size() && !text.at(i).isSpace(); ++i) {
        const QChar c = text.at(i);
        if (c == u'\\' && i + 1 < text.size() && isAsciiPunct(text.at(i + 1))) {
            ++i;
        } else if (c == u'(') {
            ++depth;
        } else if (c == u')') {
            if (depth == 0)
                break;
            --depth;
        }
    }
    *href = unescaped(text.mid(from, i - from));
    return depth > 0 ? -1 : i;
}

// Returns the index after an optional title, or -1 when it never closes.
int readTitle(const QString& text, int i)
{
    if (i >= text.size())
        return i;
    const QChar open = text.at(i);
    if (open != u'"' && open != u'\'' && open != u'(')
        return i;
    const QChar close = open == u'(' ? QChar(u')') : open;
    for (++i; i < text.size(); ++i) {
        if (text.at(i) == u'\\')
            ++i;
        else if (text.at(i) == close)
            return i + 1;
    }
    return -1;
}

// `open` is the '(' after a label. Returns the index after ')', or -1.
int readInlineTail(const QString& text, int open, QString* href)
{
    // ExportManager's fixUnquotedLinkPaths() runs before MD4C and wraps an
    // unquoted destination holding spaces or brackets in <>.
    bool loose = false;
    for (int i = open + 1; i < text.size(); ++i) {
        const QChar c = text.at(i);
        if (c == u')') {
            if (!loose)
                break;
            *href = unescaped(text.mid(open + 1, i - open - 1).trimmed());
            return i + 1;
        }
        if (c == u'<' || c == u'>' || c == u'"' || c == u'\n')
            break;
        loose = loose || c.isSpace() || c == u'[' || c == u']';
    }

    int i = readDestination(text, skipSpace(text, open + 1), href);
    if (i < 0)
        return -1;
    const int afterSpace = skipSpace(text, i);
    if (afterSpace > i) {
        i = readTitle(text, afterSpace);
        if (i < 0)
            return -1;
        i = skipSpace(text, i);
    }
    return i < text.size() && text.at(i) == u')' ? i + 1 : -1;
}

bool readDefinition(const QString& line, QString* label, Span* span)
{
    int i = 0;
    while (i < line.size() && i < 4 && line.at(i) == u' ')
        ++i;
    if (i > 3 || i + 1 >= line.size() || line.at(i) != u'[' || line.at(i + 1) == u'^')
        return false;
    const int close = labelEnd(line, i + 1);
    if (close < 0 || close + 1 >= line.size() || line.at(close + 1) != u':')
        return false;
    *label = normalizedLabel(line.mid(i + 1, close - i - 1));
    const int from = skipSpace(line, close + 2);
    if (label->isEmpty() || from >= line.size())
        return false;
    const int destinationEnd = readDestination(line, from, &span->href);
    if (destinationEnd < 0)
        return false;
    int end = destinationEnd;
    if (const int titleFrom = skipSpace(line, end); titleFrom > end)
        end = readTitle(line, titleFrom);
    if (end < 0 || skipSpace(line, end) < line.size())
        return false;
    span->start = i;
    span->end = destinationEnd;
    return true;
}

Span autolinkAt(const QString& text, int open)
{
    static const QRegularExpression uri(
        QStringLiteral(R"RX(<([A-Za-z][A-Za-z0-9+.-]{1,31}:[^\s<>]*)>)RX"));
    static const QRegularExpression email(
        QStringLiteral(R"RX(<([A-Za-z0-9.!#$%&'*+/=?^_`{|}~-]+@[A-Za-z0-9-]+(?:\.[A-Za-z0-9-]+)*)>)RX"));
    const auto at = [&](const QRegularExpression& re) {
        return re.match(text, open, QRegularExpression::NormalMatch,
                        QRegularExpression::AnchorAtOffsetMatchOption);
    };
    if (const auto match = at(uri); match.hasMatch())
        return { match.captured(1), open, int(match.capturedEnd()) };
    if (const auto match = at(email); match.hasMatch())
        return { QStringLiteral("mailto:") + match.captured(1), open, int(match.capturedEnd()) };
    return {};
}

// The index after the code span opening at `i`, or after its backticks when
// nothing closes it.
int afterCodeSpan(const QString& text, int i)
{
    const auto runEnd = [&](int from) {
        while (from < text.size() && text.at(from) == u'`')
            ++from;
        return from;
    };
    const int open = runEnd(i);
    for (int j = text.indexOf(u'`', open); j >= 0;) {
        const int close = runEnd(j);
        if (close - j == open - i)
            return close;
        j = text.indexOf(u'`', close);
    }
    return open;
}

Span inlineLinkAt(const QString& text, int position, const QHash<QString, QString>& definitions)
{
    struct Opener {
        int start;    // of '[' or '!['
        int content;  // after '['
        bool image;
        bool active;
    };
    QVector<Opener> openers;

    for (int i = 0; i < text.size();) {
        const QChar c = text.at(i);
        if (c == u'\\') {
            i += 2;
        } else if (c == u'`') {
            i = afterCodeSpan(text, i);
        } else if (c == u'<') {
            const Span link = autolinkAt(text, i);
            if (link.end > 0) {
                if (position >= link.start && position < link.end)
                    return link;
                i = link.end;
                continue;
            }
            const QChar next = i + 1 < text.size() ? text.at(i + 1) : QChar();
            const bool tag = next.isLetter() || next == u'/' || next == u'!';
            const int close = tag ? text.indexOf(u'>', i) : -1;
            i = close > 0 ? close + 1 : i + 1;
        } else if (c == u'!' && i + 1 < text.size() && text.at(i + 1) == u'[') {
            openers.append({ i, i + 2, true, true });
            i += 2;
        } else if (c == u'[') {
            openers.append({ i, i + 1, false, true });
            ++i;
        } else if (c == u']') {
            const int close = i++;
            if (openers.isEmpty())
                continue;
            const Opener opener = openers.takeLast();
            if (!opener.active)
                continue;
            const QString label = text.mid(opener.content, close - opener.content);
            QString href;
            int end = -1;
            if (i < text.size() && text.at(i) == u'(')
                end = readInlineTail(text, i, &href);
            if (end < 0 && !label.startsWith(u'^')) {
                QString key = label;
                end = i;
                if (i < text.size() && text.at(i) == u'[') {
                    const int closeLabel = labelEnd(text, i + 1);
                    if (closeLabel >= 0) {
                        if (closeLabel > i + 1)
                            key = text.mid(i + 1, closeLabel - i - 1);
                        end = closeLabel + 1;
                    }
                }
                const auto definition = definitions.constFind(normalizedLabel(key));
                if (definition == definitions.cend())
                    end = -1;
                else
                    href = *definition;
            }
            if (end < 0)
                continue;
            i = end;
            if (opener.image)
                continue;
            if (position >= opener.start && position < end)
                return { href, opener.start, end };
            // Links do not nest: brackets around this one are plain text.
            for (Opener& outer : openers) {
                if (!outer.image)
                    outer.active = false;
            }
        } else {
            ++i;
        }
    }
    return {};
}

} // namespace

Index buildIndex(const QString& text, int frontMatterLines)
{
    Index index;
    const QStringList lines = text.split(u'\n');
    index.literalLines.resize(lines.size());

    QChar fenceChar;
    int fence = 0;
    bool comment = false;
    bool inList = false;
    // Neither a definition nor an indented code block can interrupt a paragraph.
    bool paragraphOpen = false;
    bool blankBefore = true;

    for (int n = 0; n < lines.size(); ++n) {
        if (n < frontMatterLines) {
            index.literalLines.setBit(n);
            continue;
        }
        const QString line = withoutQuotePrefix(lines.at(n));
        const QString trimmed = line.trimmed();

        if (fence > 0) {
            index.literalLines.setBit(n);
            const int length = fenceLength(trimmed);
            if (length >= fence && trimmed.at(0) == fenceChar && length == trimmed.size())
                fence = 0;
            continue;
        }
        if (comment || trimmed.startsWith(QLatin1String("<!--"))) {
            index.literalLines.setBit(n);
            comment = !trimmed.contains(QLatin1String("-->"));
            paragraphOpen = false;
            continue;
        }
        if (trimmed.isEmpty()) {
            paragraphOpen = false;
            blankBefore = true;
            continue;
        }

        const int indent = indentOf(line);
        const bool listItem = isListItem(trimmed);
        if (indent >= 4 && !inList && !paragraphOpen) {
            index.literalLines.setBit(n);
            continue;
        }
        if (blankBefore && indent == 0 && !listItem)
            inList = false;
        inList = inList || listItem;
        blankBefore = false;

        const int length = fenceLength(trimmed);
        if (length > 0) {
            fence = length;
            fenceChar = trimmed.at(0);
            index.literalLines.setBit(n);
            paragraphOpen = false;
            continue;
        }

        QString label;
        Span definition;
        if (!paragraphOpen && readDefinition(line, &label, &definition)) {
            if (!index.definitions.contains(label))
                index.definitions.insert(label, definition.href);
            continue;
        }
        paragraphOpen = trimmed.at(0) != u'#' && trimmed != QLatin1String("---")
            && trimmed != QLatin1String("***") && trimmed != QLatin1String("___");
    }
    return index;
}

Link linkAt(const std::function<QString(int)>& lineText, int lineCount,
            int line, int column, const Index& index)
{
    if (line < 0 || line >= lineCount || column < 0)
        return {};
    const auto literal = [&](int n) {
        return n < index.literalLines.size() && index.literalLines.testBit(n);
    };
    if (literal(line))
        return {};
    const QString text = lineText(line);
    if (column >= text.size())
        return {};

    const QString unquoted = withoutQuotePrefix(text);
    const int quote = int(text.size() - unquoted.size());
    QString label;
    Span definition;
    if (readDefinition(unquoted, &label, &definition)
        && index.definitions.value(label) == definition.href) {
        if (column < quote + definition.start || column >= quote + definition.end)
            return {};
        return { definition.href, line, quote + definition.start, quote + definition.end };
    }

    // Inline syntax spans the lines of one paragraph, never two blocks.
    const auto standsAlone = [](const QString& trimmed) {
        return trimmed.isEmpty() || trimmed.at(0) == u'#' || trimmed.at(0) == u'|';
    };
    const auto content = [&](int n) { return withoutQuotePrefix(lineText(n)).trimmed(); };
    int first = line;
    while (first > 0 && line - first < kMaxLinesEachWay) {
        const QString current = content(first);
        if (standsAlone(current) || isListItem(current) || literal(first - 1)
            || standsAlone(content(first - 1)))
            break;
        --first;
    }
    QString paragraph;
    int position = column;
    for (int n = first; n < line; ++n) {
        const QString before = lineText(n);
        paragraph += before + u'\n';
        position += int(before.size()) + 1;
    }
    paragraph += text;
    if (!standsAlone(unquoted.trimmed())) {
        for (int n = line + 1; n < lineCount && n - line <= kMaxLinesEachWay; ++n) {
            const QString next = content(n);
            if (literal(n) || standsAlone(next) || isListItem(next))
                break;
            paragraph += u'\n' + lineText(n);
        }
    }
    const Span span = inlineLinkAt(paragraph, position, index.definitions);
    return span.end > span.start ? Link{ span.href, first, span.start, span.end } : Link{};
}

} // namespace MarkdownLinks
