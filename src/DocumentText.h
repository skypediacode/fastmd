#pragma once

#include <QString>
#include <QTextDocument>

// The document's text exactly as the user has it, with '\n' between lines.
// QTextDocument::toPlainText() is meant for display: it turns non-breaking
// spaces into spaces and line separators into line breaks, which would then be
// saved. Offsets are the same in both.
inline QString exactDocumentText(const QTextDocument* document)
{
    QString text = document->toRawText();
    // Runs on every preview refresh; the unconditional store lets it vectorize.
    auto* data = reinterpret_cast<char16_t*>(text.data());
    for (qsizetype i = 0, size = text.size(); i < size; ++i)
        data[i] = data[i] == u'\u2029' ? u'\n' : data[i];
    return text;
}
