// Large-document guard for the Standard PDF (WebView2) export.
//
// A 14 MB Markdown file used to be printed under fixed 15 s and 30 s deadlines
// that a healthy render cannot meet, then again by a browser fallback with the
// same problem. Checks the watchdog that replaced them, and exports a document
// whose print outlasts a shortened idle limit.
//
// Usage: PdfLargeExportTest [watchdog|large|incomplete]   (default: all)

#include "ExportManager.h"
#include "PdfRenderWatchdog.h"

#include <QCoreApplication>
#include <QDebug>
#include <QElapsedTimer>
#include <QFile>
#include <QProcess>
#include <QRegularExpression>
#include <QTemporaryDir>
#include <QThread>

#include <atomic>

namespace {

std::atomic_int g_fallbacks { 0 };

void countFallbacks(QtMsgType, const QMessageLogContext&, const QString& message)
{
    if (message.contains(QStringLiteral("falling back to headless browser")))
        ++g_fallbacks;
    fprintf(stderr, "%s\n", qPrintable(message));
}

bool require(bool condition, const char* message)
{
    qInfo("%s %s", condition ? "PASS" : "FAIL", message);
    return condition;
}

// Milliseconds until the watchdog gives up on a child in `mode`, at most `capMs`.
qint64 timeToExpiry(const QString& mode, int idleMs, qint64 budgetMs, qint64 capMs)
{
    QProcess child;
    child.start(QCoreApplication::applicationFilePath(), { mode });
    if (!child.waitForStarted())
        return -1;
    PdfRenderWatchdog watchdog(quint32(child.processId()), idleMs, budgetMs);
    QElapsedTimer elapsed;
    elapsed.start();
    while (elapsed.elapsed() < capMs && !watchdog.expired())
        QThread::msleep(20);
    const qint64 taken = elapsed.elapsed();
    child.kill();
    child.waitForFinished();
    return taken;
}

bool testWatchdog()
{
    bool ok = require(PdfRenderWatchdog::budgetMs(30000, 1024 * 1024 - 1) == 30000,
                      "documents under 1 MiB keep the plain deadline");
    ok &= require(PdfRenderWatchdog::budgetMs(30000, 16 * 1024 * 1024) > 10 * 30000,
                  "the budget grows with the document");

    const qint64 idle = timeToExpiry(QStringLiteral("--sleep"), 3000, 60000, 15000);
    ok &= require(idle >= 3000 && idle < 8000, "an idle process expires at the idle limit, not the budget");
    const qint64 busy = timeToExpiry(QStringLiteral("--spin"), 3000, 60000, 8000);
    ok &= require(busy >= 8000, "a working process outlives the idle limit");
    const qint64 runaway = timeToExpiry(QStringLiteral("--spin"), 3000, 5000, 15000);
    ok &= require(runaway >= 5000 && runaway < 8000, "a runaway process still ends at the budget");
    return ok;
}

QByteArray readPdf(const QString& path)
{
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

bool testLargeExport()
{
    QTemporaryDir dir;
    constexpr int kSections = 4000;
    QString markdown;
    for (int i = 1; i <= kSections; ++i) {
        markdown += QStringLiteral("## Section %1\n\n").arg(i);
        for (int j = 0; j < 6; ++j) {
            markdown += QStringLiteral("- Lorem [ipsum](https://example.com/%1/%2) dolor sit amet, `consectetur` "
                                       "adipiscing elit, sed do eiusmod tempor incididunt.\n").arg(i).arg(j);
        }
        markdown += QLatin1Char('\n');
    }
    markdown += QStringLiteral("## Final sentinel\n");

    const QString pdfPath = dir.filePath(QStringLiteral("large.pdf"));
    const int fallbacksBefore = g_fallbacks;
    constexpr int kIdleMs = 2500;
    qputenv("FASTMD_PDF_TEST_TIMEOUT_MS", QByteArray::number(kIdleMs));
    QString error;
    QElapsedTimer elapsed;
    elapsed.start();
    const bool exported = ExportManager::exportPdf(markdown, pdfPath, dir.filePath(QStringLiteral("large.md")),
                                                   {}, false, nullptr, &error);
    const qint64 took = elapsed.elapsed();
    qunsetenv("FASTMD_PDF_TEST_TIMEOUT_MS");
    qInfo("large export: %lld ms, %lld bytes", took, QFile(pdfPath).size());

    bool ok = require(exported, qPrintable(QStringLiteral("the large document exports ") + error));
    ok &= require(g_fallbacks == fallbacksBefore, "WebView2 finished it without the browser fallback");
    ok &= require(took > 2 * kIdleMs, "the fixture is slow enough to need more than the idle limit");

    // Bookmarks come from the headings Chromium rendered, one per heading, so
    // they show both that nothing was cut off and that titles are not doubled
    // where a heading starts a page.
    static const QRegularExpression titleRx(QStringLiteral("/Title \\((Section \\d+|Final sentinel)\\)"));
    int titles = 0;
    bool last = false;
    const QString pdf = QString::fromLatin1(readPdf(pdfPath));
    for (auto it = titleRx.globalMatch(pdf); it.hasNext();) {
        ++titles;
        last |= it.next().captured(1) == QStringLiteral("Final sentinel");
    }
    qInfo("bookmarks: %d", titles);
    ok &= require(titles == kSections + 1 && last, "every heading is bookmarked once, with its exact title");
    return ok;
}

bool testIncompletePage()
{
    // The readiness wait ends before the page is parsed. Printing it then would
    // silently truncate the document, so WebView2 must give it up.
    QTemporaryDir dir;
    const QString pdfPath = dir.filePath(QStringLiteral("incomplete.pdf"));
    const int fallbacksBefore = g_fallbacks;
    qputenv("FASTMD_PDF_TEST_READY_TIMEOUT_MS", QByteArrayLiteral("1"));
    const bool exported = ExportManager::exportPdf(QStringLiteral("# Incomplete\n\nBody\n"), pdfPath, {}, {}, false);
    qunsetenv("FASTMD_PDF_TEST_READY_TIMEOUT_MS");
    bool ok = require(g_fallbacks == fallbacksBefore + 1, "a page still loading is not printed");
    ok &= require(exported && readPdf(pdfPath).contains("/Title (Incomplete)"), "the fallback exports it whole");
    ok &= require(ExportManager::exportPdf(QStringLiteral("# After\n"), pdfPath, {}, {}, false)
                      && g_fallbacks == fallbacksBefore + 1,
                  "the next export recreates the WebView2 host");
    return ok;
}

} // namespace

int main(int argc, char** argv)
{
    const QByteArray mode = argc > 1 ? QByteArray(argv[1]) : QByteArray();
    if (mode == "--sleep") {
        Sleep(60000);
        return 0;
    }
    if (mode == "--spin") {
        const ULONGLONG end = GetTickCount64() + 60000;
        while (GetTickCount64() < end) {
        }
        return 0;
    }
    QCoreApplication app(argc, argv);
    qInstallMessageHandler(countFallbacks);
    bool ok = true;
    if (mode.isEmpty() || mode == "watchdog")
        ok &= testWatchdog();
    if (mode.isEmpty() || mode == "large")
        ok &= testLargeExport();
    if (mode.isEmpty() || mode == "incomplete")
        ok &= testIncompletePage();
    return ok ? 0 : 1;
}
