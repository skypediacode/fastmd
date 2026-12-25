#include "TypstDiagrams.h"

#include "ExportManager.h"
#include "PdfExportHost.h"
#include "TypstExport.h"

#include <QDir>
#include <QFile>
#include <QHash>
#include <QObject>
#include <QUrl>

namespace {

const QString& marker()
{
    static const QString text = QStringLiteral("#image(\"fastmd-mermaid:");
    return text;
}

// Pages stay small enough to render well inside the host's load timeout.
constexpr int kDiagramsPerPage = 25;
// Mermaid draws 16 px labels: 80 % of natural size matches the body text.
constexpr double kPointsPerPixel = 0.75 * 0.8;

// `widthPx` is what diagrams that fill their container (Gantt charts) get.
QList<PdfExportHost::Diagram> draw(const QStringList& sources, int widthPx, const QString& workDir,
                                   const std::atomic_bool* cancel, QString* error)
{
    QList<PdfExportHost::Diagram> diagrams;
    for (qsizetype first = 0; first < sources.size(); first += kDiagramsPerPage) {
        const QStringList batch = sources.mid(first, kDiagramsPerPage);
        const QDir dir(QDir(workDir).filePath(QStringLiteral("batch-%1").arg(first)));
        QString body;
        for (const QString& source : batch) {
            body += QStringLiteral("<div class=\"fastmd-diagram-job\" style=\"width:%1px\">"
                                   "<pre><code class=\"language-mermaid\">").arg(widthPx)
                  + source.toHtmlEscaped() + QStringLiteral("</code></pre></div>\n");
        }
        const QByteArray html = ExportManager::buildPreviewHtml(
            body, false, FastMdDefaults::PreviewFontSize, true, QString(), {}, QString(), {},
            ExportManager::createScriptNonce()).toUtf8();
        QFile page(dir.filePath(QStringLiteral("diagrams.html")));
        if (!QDir().mkpath(dir.path()) || !page.open(QIODevice::WriteOnly) || page.write(html) != html.size()) {
            *error = QObject::tr("Could not write a temporary file.");
            return {};
        }
        page.close();
        QList<PdfExportHost::Diagram> drawn;
        if (!PdfExportHost::renderDiagrams(QUrl::fromLocalFile(page.fileName()).toString(QUrl::FullyEncoded),
                                           dir.path(), &drawn, cancel, error)
            || drawn.size() != batch.size())
            return {};
        diagrams += drawn;
    }
    return diagrams;
}

QString sourceListing(const QString& source)
{
    return QStringLiteral("#raw(block: true, lang: \"mermaid\", %1)").arg(TypstExport::stringLiteral(source));
}

QString markup(const PdfExportHost::Diagram& diagram, const QString& source, const QSizeF& maxSizePt)
{
    if (!diagram.pdfPath.isEmpty()) {
        const QSizeF natural = diagram.sizePx * kPointsPerPixel;
        const double scale = qMin(1.0, qMin(maxSizePt.width() / natural.width(),
                                            maxSizePt.height() / natural.height()));
        QString kind;
        for (const QString& line : source.split(QLatin1Char('\n'))) {
            kind = line.trimmed();
            if (!kind.isEmpty() && !kind.startsWith(QStringLiteral("%%")) && kind != QStringLiteral("---"))
                break;
        }
        return QStringLiteral("#align(center)[#image(%1, width: %2pt, alt: %3)]")
            .arg(TypstExport::stringLiteral(diagram.pdfPath),
                 QString::number(natural.width() * scale, 'f', 1),
                 TypstExport::stringLiteral(QObject::tr("Mermaid diagram: %1").arg(kind.left(80))));
    }
    const QString message = diagram.error.isEmpty() ? QObject::tr("The diagram could not be drawn.")
                                                    : diagram.error;
    return QStringLiteral("#quote(block: true)[#strong[%1] <fastmd-callout-title>#parbreak()"
                          "#raw(block: true, %2)#parbreak()%3] <fastmd-callout-caution>")
        .arg(QObject::tr("Mermaid diagram error"), TypstExport::stringLiteral(message), sourceListing(source));
}

} // namespace

namespace TypstDiagrams {

bool isPresent(const QString& body)
{
    return body.contains(marker());
}

QString render(const QString& body, const QString& workDir, const QSizeF& maxSizePt,
               QStringList* warnings, const std::atomic_bool* cancel)
{
    struct Place { qsizetype start; qsizetype end; int diagram; };
    QList<Place> places;
    QStringList sources;
    QHash<QString, int> known;
    for (qsizetype at = body.indexOf(marker()); at >= 0; at = body.indexOf(marker(), at)) {
        const qsizetype text = at + marker().size();
        qsizetype close = text;
        while (close < body.size() && body.at(close) != u'"')
            close += body.at(close) == u'\\' ? 2 : 1;
        if (close + 1 >= body.size())
            break;
        const QString source = TypstExport::unescapeString(QStringView(body).mid(text, close - text));
        auto it = known.find(source);
        if (it == known.end()) {
            it = known.insert(source, int(sources.size()));
            sources << source;
        }
        places.append({ at, close + 2, *it });
        at = close + 2;
    }
    if (places.isEmpty())
        return body;

    QString error;
    const QList<PdfExportHost::Diagram> diagrams = draw(sources, qRound(maxSizePt.width() / kPointsPerPixel), workDir,
                                                       cancel, &error);
    QStringList replacements;
    int failed = 0;
    for (qsizetype i = 0; i < sources.size(); ++i) {
        if (diagrams.isEmpty()) {
            replacements << sourceListing(sources.at(i));
            continue;
        }
        if (diagrams.at(i).pdfPath.isEmpty())
            ++failed;
        replacements << markup(diagrams.at(i), sources.at(i), maxSizePt);
    }
    if (diagrams.isEmpty()) {
        qWarning("Professional PDF: Mermaid diagrams not drawn: %s", qPrintable(error));
        if (warnings)
            *warnings << QObject::tr("Mermaid diagrams are shown as code. Drawing them needs the Microsoft Edge WebView2 Runtime. %1")
                             .arg(error).trimmed();
    } else if (failed > 0 && warnings) {
        *warnings << QObject::tr("Mermaid diagrams with errors, shown with their source: %1").arg(failed);
    }

    QString out;
    out.reserve(body.size());
    qsizetype last = 0;
    for (const Place& place : places) {
        out += QStringView(body).mid(last, place.start - last);
        out += replacements.at(place.diagram);
        last = place.end;
    }
    out += QStringView(body).mid(last);
    return out;
}

} // namespace TypstDiagrams
