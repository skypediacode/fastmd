#pragma once

// Finds the Markdown link at a source position for the Editor's Ctrl+Click.
// Pure text algorithms (Qt Core only) that follow what the Preview renders as a
// link; what the destination means is LinkNavigation's business.

#include <QBitArray>
#include <QHash>
#include <QString>

#include <functional>

namespace MarkdownLinks {

// What one line cannot tell about itself. O(document): build it on demand and
// keep it per document revision.
struct Index {
    QBitArray literalLines;  // front matter, code blocks, HTML comments
    QHash<QString, QString> definitions;
};
Index buildIndex(const QString& text, int frontMatterLines);

struct Link {
    QString href;  // unescaped, still percent-encoded as authored
    int firstLine = 0;
    int start = 0;  // offsets from the start of firstLine; a line break counts 1
    int end = 0;
    bool isValid() const { return end > start; }
};

// Zero-based line and column of the character pointed at.
Link linkAt(const std::function<QString(int)>& lineText, int lineCount,
            int line, int column, const Index& index);

} // namespace MarkdownLinks
