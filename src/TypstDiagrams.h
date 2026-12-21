#pragma once

#include <QSizeF>
#include <QString>
#include <QStringList>

#include <atomic>

// Mermaid diagrams for Professional PDF. fastmd-typst.lua leaves each fence
// as `#image("fastmd-mermaid:<source>")`; here the sources are drawn by the
// preview's own Mermaid in the PDF export WebView2 and every diagram becomes a
// one-page vector PDF that Typst embeds like any other image.
namespace TypstDiagrams {

bool isPresent(const QString& body);

// The body with every diagram replaced by its image, at most `maxSizePt`
// large, or by its error and source when Mermaid rejects it, or by its source
// when it could not be drawn at all. The files are written to `workDir`.
QString render(const QString& body, const QString& workDir, const QSizeF& maxSizePt,
               QStringList* warnings, const std::atomic_bool* cancel = nullptr);

} // namespace TypstDiagrams
