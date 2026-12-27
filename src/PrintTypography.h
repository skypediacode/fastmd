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
inline constexpr int DefaultFontSize = 14;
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

// Opens the browser's print dialog, placed at the end of <body>. A preview
// shell page (data-fastmd-standalone) is still typesetting at that point and
// says when it is done. A Plain Text page has no shell to say so.
inline QString printDialogScript(const QString& nonce)
{
    return QStringLiteral(
        "<script nonce='%1'>(function(){function p(){window.print();}"
        "if(window.fastmdPreviewRendered||!document.documentElement.hasAttribute('data-fastmd-standalone'))p();"
        "else window.addEventListener('fastmd-preview-rendered',p,{once:true});"
        "})();</script>\n").arg(nonce);
}

}
