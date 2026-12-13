// Times the text paths behind open, save, preview refresh and word count.
// Usage: TextPathBench <large markdown file> [reps] [filter]
// Prints median [min..max] in milliseconds per operation and workload.

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QFile>
#include <QStringList>

#include <algorithm>
#include <cstdio>
#include <functional>
#include <vector>

#include "DocumentSummary.h"
#include "ExportManager.h"
#include "MainWindowTextIO.h"
#include "MarkdownExtensions.h"
#include "MarkdownPreviewRenderer.h"
#include "MarkdownToc.h"
#include "MathRenderer.h"
#include "PreviewPatch.h"
#include "TextScan.h"
#include "md4c.h"

namespace {

volatile qsizetype g_sink;
int g_reps = 7;
QString g_filter;

void bench(const QString& label, const std::function<qsizetype()>& fn)
{
    if (!g_filter.isEmpty() && !label.contains(g_filter))
        return;
    g_sink = fn(); // warm-up
    std::vector<double> ms;
    for (int i = 0; i < g_reps; ++i) {
        QElapsedTimer t;
        t.start();
        g_sink = fn();
        ms.push_back(double(t.nsecsElapsed()) / 1e6);
    }
    std::sort(ms.begin(), ms.end());
    std::printf("%-46s %10.3f  [%.3f .. %.3f]\n", qPrintable(label), ms[ms.size() / 2],
                ms.front(), ms.back());
    std::fflush(stdout);
}

QString repeatTo(const QString& unit, qsizetype chars)
{
    QString out;
    out.reserve(chars + unit.size());
    while (out.size() < chars)
        out += unit;
    return out;
}

const QString kAscii = QStringLiteral(
    "## Section heading\n\n"
    "Some **bold** and *italic* text with `code`, a [link](https://x.y/a?b=1) and a \"quote\".\n"
    "More prose to make the paragraph realistic and reasonably long for wrapping here.\n\n"
    "```cpp\nif (a < b && c > d) { return \"x\"; }\n```\n\n"
    "| a | b | c |\n|---|---|---|\n| 1 | y | z |\n\n"
    "Inline $E = mc^2$ and display:\n\n$$\\sum_{k=0}^{n} k^2$$\n\n");

const QString kVietnamese = QString::fromUtf8(
    "## Tiêu đề chương\n\n"
    "Đây là một đoạn văn bản **tiếng Việt** có *dấu* và `mã`, kèm [liên kết](https://x.y) 🚀.\n"
    "Thêm vài câu nữa để đoạn văn đủ dài giống như tài liệu thực tế của người dùng.\n\n"
    "- mục thứ nhất\n- mục thứ hai với ~chỉ số~ và ^mũ^\n\n");

struct Workload {
    QString name;
    QString text; // LF
};

void run(const Workload& w)
{
    const QString& md = w.text;
    QString crlf = md;
    crlf.replace(QLatin1Char('\n'), QStringLiteral("\r\n"));
    const QByteArray crlfBytes = crlf.toUtf8();
    const QByteArray lfBytes = md.toUtf8();
    const auto name = [&](const char* op) { return w.name + QLatin1Char(' ') + QLatin1String(op); };

    bench(name("load CRLF"), [&] {
        const QString t = decodeAutoText(crlfBytes);
        const QString ending = detectLineEnding(t);
        return normalizeLoadedText(t).size() + ending.size();
    });
    bench(name("load LF"), [&] {
        const QString t = decodeAutoText(lfBytes);
        const QString ending = detectLineEnding(t);
        return normalizeLoadedText(t).size() + ending.size();
    });
    bench(name("save CRLF"), [&] {
        return encodeWithLineEnding(md, QStringLiteral("\r\n")).size();
    });
    const char16_t* units = reinterpret_cast<const char16_t*>(md.utf16());
    bench(name("kernel words scalar"), [&] { return TextScan::countWordsScalar(units, md.size()); });
    bench(name("kernel words"), [&] { return TextScan::countWords(units, md.size()); });
    bench(name("word count"), [&] {
        return qsizetype(DocumentSummaryAnalyzer::countWords(md));
    });
    bench(name("preview convert"), [&] {
        return ExportManager::markdownToPreviewHtml(md, nullptr, true).size();
    });

    const MarkdownToc::Result toc = MarkdownToc::analyze(md);
    bench(name("  stage math preprocess"), [&] {
        QStringList s;
        QVector<MathLineShift> sh;
        return FastMdMath::preprocess(toc.expandedMarkdown, MathRenderMode::KatexOutput, &s, &sh).size();
    });
    QStringList mathSnippets;
    QVector<MathLineShift> shifts;
    const QString mathPre = FastMdMath::preprocess(toc.expandedMarkdown, MathRenderMode::KatexOutput,
                                                   &mathSnippets, &shifts);
    bench(name("  stage extensions preprocess"), [&] {
        QStringList s;
        return MarkdownExtensions::preprocess(mathPre, &s).size();
    });
    QStringList extSnippets;
    const QByteArray utf8 = MarkdownExtensions::preprocess(mathPre, &extSnippets).toUtf8();
    const unsigned flags = MD_FLAG_TABLES | MD_FLAG_STRIKETHROUGH | MD_FLAG_TASKLISTS;
    bench(name("  stage md4c parse alone"), [&] {
        MD_PARSER parser = {};
        parser.flags = flags;
        parser.enter_block = [](MD_BLOCKTYPE, void*, void*) { return 0; };
        parser.leave_block = [](MD_BLOCKTYPE, void*, void*) { return 0; };
        parser.enter_span = [](MD_SPANTYPE, void*, void*) { return 0; };
        parser.leave_span = [](MD_SPANTYPE, void*, void*) { return 0; };
        parser.text = [](MD_TEXTTYPE, const MD_CHAR*, MD_SIZE, void*) { return 0; };
        return qsizetype(md_parse(utf8.constData(), MD_SIZE(utf8.size()), &parser, nullptr));
    });
    bench(name("  stage renderer"), [&] {
        return MarkdownPreviewRenderer::render(utf8, flags, shifts).size();
    });

    const QString html = ExportManager::markdownToPreviewHtml(md, nullptr, true);
    bench(name("transport split"), [&] {
        const PreviewBlocksPtr b = PreviewPatch::split(html);
        return b ? b->count() : -1;
    });
    bench(name("transport full JSON"), [&] {
        return PreviewPatch::contentFields(html, 1).size();
    });
}

} // namespace

int main(int argc, char** argv)
{
    QCoreApplication app(argc, argv);
    const QStringList args = app.arguments();
    if (args.size() < 2) {
        std::fprintf(stderr, "usage: TextPathBench <large markdown file> [reps] [filter]\n");
        return 2;
    }
    QFile f(args.at(1));
    if (!f.open(QIODevice::ReadOnly)) {
        std::fprintf(stderr, "cannot open %s\n", qPrintable(args.at(1)));
        return 1;
    }
    if (args.size() > 2)
        g_reps = qMax(1, args.at(2).toInt());
    if (args.size() > 3)
        g_filter = args.at(3);
    const QString large = normalizeLoadedText(QString::fromUtf8(f.readAll()));

    const std::vector<Workload> workloads = {
        { QStringLiteral("10K-ascii"), repeatTo(kAscii, 10 * 1024) },
        { QStringLiteral("10K-viet"), repeatTo(kVietnamese, 10 * 1024) },
        { QStringLiteral("1M-ascii"), repeatTo(kAscii, 1024 * 1024) },
        { QStringLiteral("1M-viet"), repeatTo(kVietnamese, 1024 * 1024) },
        { QStringLiteral("1M-longline"),
          repeatTo(QStringLiteral("word <tag> & \"q\" "), 1024 * 1024) },
        { QStringLiteral("14M-file"), large },
    };
    for (const Workload& w : workloads) {
        std::printf("--- %s: %lld chars, %lld lines\n", qPrintable(w.name), qint64(w.text.size()),
                    qint64(w.text.count(QLatin1Char('\n'))));
        run(w);
    }
    return 0;
}
