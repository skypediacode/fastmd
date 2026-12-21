// Which source positions are links. '^' marks the position in each case, and is
// removed before the search.
#include "MarkdownLinks.h"

#include <QStringList>

#include <cstdio>

namespace {
int failures = 0;
int checks = 0;

// `href` null: not a link. `covered` is the source the link must span.
void expect(int testLine, const QString& marked, const char* href, const char* covered = nullptr,
            int frontMatterLines = 0)
{
    ++checks;
    const int caret = int(marked.indexOf(u'^'));
    QString text = marked;
    text.remove(caret, 1);
    const QStringList lines = text.split(u'\n');
    const int line = int(QStringView(text).left(caret).count(u'\n'));
    const int column = caret - int(text.lastIndexOf(u'\n', caret - 1) + 1);
    const MarkdownLinks::Index index = MarkdownLinks::buildIndex(text, frontMatterLines);
    const MarkdownLinks::Link link = MarkdownLinks::linkAt(
        [&](int n) { return lines.at(n); }, int(lines.size()), line, caret ? column : 0, index);

    QString span;
    if (link.isValid())
        span = lines.mid(link.firstLine).join(u'\n').mid(link.start, link.end - link.start);
    const bool ok = href ? link.isValid() && link.href == QString::fromUtf8(href)
                               && (!covered || span == QString::fromUtf8(covered))
                         : !link.isValid();
    if (!ok) {
        ++failures;
        std::printf("FAIL line %d: \"%s\" -> \"%s\" over \"%s\"\n", testLine,
                    qPrintable(QString(marked).replace(u'\n', u'|')),
                    link.isValid() ? qPrintable(link.href) : "(none)", qPrintable(span));
    }
}
#define LINK(source, ...) expect(__LINE__, QStringLiteral(source), __VA_ARGS__)
#define NONE(source) expect(__LINE__, QStringLiteral(source), nullptr)
} // namespace

int main()
{
    // Inline links, on the label, the destination and both edges.
    LINK("see [no^tes](a.md) now", "a.md", "[notes](a.md)");
    LINK("see [notes](a.^md) now", "a.md");
    LINK("see ^[notes](a.md) now", "a.md");
    NONE("see [notes](a.md)^ now");
    NONE("se^e [notes](a.md) now");
    LINK("[a](x.md) and [b^](y.md)", "y.md", "[b](y.md)");
    LINK("[t^](a.md \"A title\")", "a.md", "[t](a.md \"A title\")");
    LINK("[t^](<my file.md>)", "my file.md");
    LINK("[t^](<my file.md> 'title')", "my file.md");
    LINK("[t^](my file.md)", "my file.md");
    LINK("[t^](a(1).md)", "a(1).md");
    LINK("[t^](a\\(1.md)", "a(1.md");
    LINK("[t^](C:\\docs\\a.md)", "C:\\docs\\a.md");
    LINK("[t^](a.md?x=1&amp;y=2)", "a.md?x=1&y=2");
    LINK("[a `]` b^](x.md)", "x.md");
    LINK("[a [b] c^](x.md)", "x.md");
    LINK("- item [t^](a.md)", "a.md");
    LINK("| a | [t^](a.md) |", "a.md");
    LINK("> quoted [t^](a.md)", "a.md");
    LINK("# Head [t^](a.md)", "a.md");
    LINK("one [two\nth^ree](a.md) four", "a.md", "[two\nthree](a.md)");
    LINK("one [tw^o\nthree](a.md) four", "a.md");
    NONE("[unclosed^](a.md");
    NONE("\\[t^](a.md)");
    NONE("plain [t^] text");
    NONE("[ ^] task");

    // Images are not links; a link around an image is.
    NONE("![al^t](a.png)");
    LINK("[![al^t](a.png)](b.md)", "b.md", "[![alt](a.png)](b.md)");
    LINK("[outer [in^ner](a.md) x](b.md)", "a.md", "[inner](a.md)");
    NONE("[ou^ter [inner](a.md) x](b.md)");

    // References.
    LINK("[te^xt][Ref]\n\n[ref]: a.md", "a.md", "[text][Ref]");
    LINK("[Re^f][]\n\n[ref]: a.md", "a.md", "[Ref][]");
    LINK("[Re^f] x\n\n[ref]: <a b.md> \"title\"", "a b.md", "[Ref]");
    LINK("[a  B^]\n\n[A b]: one.md\n[a b]: two.md", "one.md");
    NONE("[te^xt][nope]\n\n[text]: a.md");
    LINK("[ref]: a^.md \"title\"", "a.md", "[ref]: a.md");
    NONE("[ref]: a.md \"ti^tle\"");
    NONE("[re^f]\n\ntext\n[ref]: a.md");
    NONE("[re^f]\n\n```\n[ref]: a.md\n```");
    NONE("note[^^1]\n\n[^1]: text.md");
    LINK("[1^]\n\n[1]: https://example.com", "https://example.com");

    // Autolinks; bare URLs stay text, as in the Preview.
    LINK("<https://exa^mple.com/a>", "https://example.com/a", "<https://example.com/a>");
    LINK("<me@exa^mple.com>", "mailto:me@example.com");
    NONE("https://exa^mple.com");
    NONE("<a href=\"x^.md\">x</a>");

    // Code, front matter and comments.
    NONE("`[t^](a.md)`");
    NONE("``a ` [t^](a.md)``");
    LINK("` [t^](a.md)", "a.md");
    NONE("```\n[t^](a.md)\n```");
    NONE("~~~md\n```\n[t^](a.md)\n~~~");
    LINK("```\ncode\n```\n[t^](a.md)", "a.md");
    NONE("text\n\n    [t^](a.md)");
    LINK("- item\n\n    [t^](a.md)", "a.md");
    LINK("text\n    [t^](a.md)", "a.md");
    NONE("- item\n  ```\n  [t^](a.md)\n  ```");
    NONE("<!-- [t^](a.md) -->");
    NONE("<!--\n[t^](a.md)\n-->");
    expect(__LINE__, QStringLiteral("---\nx: [t^](a.md)\n---\n"), nullptr, nullptr, 3);

    // An unclosed backtick in one item does not reach the next.
    LINK("- a ` b\n- [t^](a.md) ` c", "a.md");

    std::printf("MarkdownLinksTest: %d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
