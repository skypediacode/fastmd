#pragma once

#include <QLatin1StringView>
#include <QString>

#include <array>

// The body size of pages printed through the browser (Print, Ctrl+P). The page
// itself stays at ScreenFontSize; every rule here is inside @media print, so
// what the browser shows before and after the print dialog does not change.
// Preview, HTML export and both PDF exports do not use this.
namespace PrintTypography {

inline constexpr QLatin1StringView FontSizeKey{"print/fontSize"};

inline constexpr int ScreenFontSize = 16;
inline constexpr int DefaultFontSize = 13;
inline constexpr std::array<int, 8> FontSizePresets{10, 11, 12, 13, 14, 15, 16, 18};

inline int normalizedFontSize(int size)
{
    for (const int preset : FontSizePresets) {
        if (preset == size)
            return size;
    }
    return DefaultFontSize;
}

// Zoom rather than a smaller --fs: paddings, gaps, borders, math and diagrams
// are partly in pixels and have to shrink with the text. preview.css keeps
// fenced code on one line with a scrollbar, which paper does not have.
inline QString markdownPrintCss(int fontSize)
{
    const double scale = double(normalizedFontSize(fontSize)) / ScreenFontSize;
    return QStringLiteral("<style>@media print{#content{zoom:%1;}"
                          "pre,pre code{white-space:pre-wrap;overflow-wrap:anywhere;}}</style>")
        .arg(QString::number(scale, 'g', 6));
}

// For the Plain Text page, whose <pre> carries the editor's size inline and
// whose stylesheet (ExportManager's buildCss) zooms the printed body.
inline QString plainTextPrintCss(int fontSize)
{
    return QStringLiteral("<style>@media print{body{zoom:1;}body>pre{font-size:%1px!important;}}</style>")
        .arg(normalizedFontSize(fontSize));
}

}
