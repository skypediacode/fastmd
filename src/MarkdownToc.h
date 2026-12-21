#pragma once

#include <QVector>
#include <QString>
#include <QStringList>

namespace MarkdownToc {

struct Heading {
    int level = 0;
    QString title;
    QString slug;
    int line = 0;  // 1-based, in the Markdown passed to analyze()
};

struct Result {
    QString expandedMarkdown;
    // For every line in expandedMarkdown, the 1-based line it originated from
    // in the Markdown passed to analyze(). Generated TOC entries all point at
    // their single [TOC] placeholder.
    QVector<int> expandedLineOrigins;
    QStringList slugs;
    QString tocMarkdown;
    QVector<Heading> headings;
    QVector<int> placeholderLineNumbers;
};

Result analyze(const QString& markdown);
QString render(const Result& result, const QString& lineEnding = QStringLiteral("\n"));
bool hasHeadings(const QString& markdown);
// 1-based line of the heading or HTML id/name anchor a decoded link fragment
// names, or 0. Accepts GitHub's spelling of a slug as well as FastMD's.
int lineForFragment(const QString& markdown, const QString& fragment);

} // namespace MarkdownToc
