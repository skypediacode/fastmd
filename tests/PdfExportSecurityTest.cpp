// A document someone else wrote is exported to PDF: its own scripts must not
// run, it must not replace the page being printed, and its images must still
// load. A loopback server records every request the render page makes.

#include "ExportManager.h"

#include <QCoreApplication>
#include <QDebug>
#include <QFile>
#include <QSet>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTemporaryDir>
#include <QThread>

namespace {

int failures = 0;

void check(bool condition, const QString& message)
{
    if (condition)
        return;
    ++failures;
    qCritical().noquote() << "FAIL" << message;
}

class RequestLog : public QTcpServer {
public:
    QSet<QString> paths;

    bool start()
    {
        connect(this, &QTcpServer::newConnection, this, [this] {
            while (QTcpSocket* socket = nextPendingConnection()) {
                connect(socket, &QTcpSocket::readyRead, socket, [this, socket] {
                    const QList<QByteArray> request = socket->readAll().split(' ');
                    if (request.size() > 1)
                        paths.insert(QString::fromLatin1(request.at(1)));
                    static const QByteArray svg(
                        "<svg xmlns='http://www.w3.org/2000/svg' width='8' height='8'/>");
                    socket->write("HTTP/1.1 200 OK\r\nContent-Type: image/svg+xml\r\nContent-Length: "
                                  + QByteArray::number(svg.size()) + "\r\nConnection: close\r\n\r\n" + svg);
                    socket->disconnectFromHost();
                });
                connect(socket, &QTcpSocket::disconnected, socket, &QObject::deleteLater);
            }
        });
        return listen(QHostAddress::LocalHost);
    }

    QString url(const QString& path) const
    {
        return QStringLiteral("http://127.0.0.1:%1/%2").arg(serverPort()).arg(path);
    }
};

// exportPdf() blocks, and the server needs this thread's event loop.
template <typename Work>
bool runWithEvents(Work work)
{
    bool ok = false;
    QThread* thread = QThread::create([&] { ok = work(); });
    thread->start();
    while (!thread->isFinished())
        QCoreApplication::processEvents(QEventLoop::WaitForMoreEvents, 50);
    delete thread;
    QCoreApplication::processEvents(QEventLoop::AllEvents, 100);
    return ok;
}

QString beacon(const RequestLog& log, const QString& name)
{
    return QStringLiteral("new Image().src='%1'").arg(log.url(name));
}

void hostileMarkdown(const QString& variant)
{
    QTemporaryDir dir;
    RequestLog log;
    check(dir.isValid() && log.start(), QStringLiteral("fixture"));

    const QString markdown = QStringLiteral(
        "# Report\n\n![web](%1)\n\n"
        "<img src=\"missing.png\" onerror=\"%2\">\n\n"
        "<svg onload=\"%3\"></svg>\n\n"
        "<script>%4</script>\n\n"
        "<iframe srcdoc=\"&lt;script&gt;%5&lt;/script&gt;\"></iframe>\n\n"
        "<meta http-equiv=\"refresh\" content=\"0;url=%6\">\n\n"
        "```mermaid\nflowchart LR\n  A[\"<img src=x onerror=%7>\"] --> B\n```\n\n"
        "```cpp\nint main() {}\n```\n\n$$x^2$$\n")
        .arg(log.url(QStringLiteral("allowed.svg")), beacon(log, QStringLiteral("onerror")),
             beacon(log, QStringLiteral("onload")), beacon(log, QStringLiteral("script")),
             beacon(log, QStringLiteral("srcdoc")), log.url(QStringLiteral("refresh")),
             beacon(log, QStringLiteral("mermaid")));
    const QString pdf = dir.filePath(QStringLiteral("out.pdf"));
    const QString source = dir.filePath(QStringLiteral("report.md"));
    QString error;
    const bool ok = runWithEvents([&] {
        return ExportManager::exportPdf(markdown, pdf, source, {}, false, nullptr, &error);
    });
    check(ok, variant + QStringLiteral(": export succeeds: ") + error);
    check(log.paths.contains(QStringLiteral("/allowed.svg")), variant + QStringLiteral(": web image loads"));
    for (const char* path : { "/onerror", "/onload", "/script", "/srcdoc", "/mermaid" })
        check(!log.paths.contains(QLatin1String(path)), variant + QStringLiteral(": ran ") + QLatin1String(path));
    check(!log.paths.contains(QStringLiteral("/refresh")), variant + QStringLiteral(": followed a refresh"));
}

void hostileMindMap()
{
    QTemporaryDir dir;
    RequestLog log;
    check(dir.isValid() && log.start(), QStringLiteral("fixture"));
    const QString markdown = QStringLiteral("# Map $x^2$\n\n## <img src=\"missing.png\" onerror=\"%1\"> node\n\n"
                                            "## ![web](%2)\n")
        .arg(beacon(log, QStringLiteral("onerror")), log.url(QStringLiteral("allowed.svg")));
    const QString pdf = dir.filePath(QStringLiteral("map.pdf"));
    const bool ok = runWithEvents([&] {
        return ExportManager::exportPdfHtml(ExportManager::buildMindMapRenderHtml(markdown, false, dir.path()), pdf);
    });
    check(ok && QFile::exists(pdf), QStringLiteral("mind map export succeeds"));
    check(log.paths.contains(QStringLiteral("/allowed.svg")), QStringLiteral("mind map web image loads"));
    check(!log.paths.contains(QStringLiteral("/onerror")), QStringLiteral("mind map ran /onerror"));
}

void pagePolicy()
{
    const QString body = QStringLiteral("<pre><code class=\"language-mermaid\">x</code></pre>\\(x\\)"
                                        "<pre><code class=\"language-cpp\">x</code></pre>");
    const QString nonce = ExportManager::createScriptNonce();
    check(nonce.size() == 32 && nonce != ExportManager::createScriptNonce(), QStringLiteral("nonces are unique"));
    const QString page = ExportManager::buildPreviewHtml(body, false, 16, true, {}, {}, {}, {}, nonce);
    check(page.indexOf(QStringLiteral("Content-Security-Policy")) < page.indexOf(QStringLiteral("<style")),
          QStringLiteral("the policy precedes other content"));
    check(!page.contains(QStringLiteral("<script data-fastmd-asset")), QStringLiteral("every asset has a nonce"));
    check(!ExportManager::buildPreviewHtml(body, false).contains(QStringLiteral("http-equiv='Content-Security-Policy'")),
          QStringLiteral("exported HTML carries no policy"));
}

// Through the check for documents that need no closer look, too.
void networkServers()
{
    const auto servers = [](const char* markdown) {
        return ExportManager::resourceServers(QString::fromUtf8(markdown), QStringLiteral("C:/docs/a.md"));
    };
    for (const char* markdown : {
             "![x](//evil/s/a.png)", "<img src=\"/\t/evil/s/a.png\">", "<img src=\"/\n/evil/s/a.png\">",
             "<img src=\"/&Tab;/evil/s/a.png\">", "<img src=\"/&NewLine;/evil/s/a.png\">",
             "<img src=\"fi\tle://evil/s/a.png\">", "<img src=\"file&colon;//evil/s/a.png\">",
             "<img src=\"&#1;//evil/s/a.png\">",
             "<iframe srcdoc=\"&lt;img src=&amp;#47;&amp;#47;evil/s/a.png&gt;\"></iframe>" }) {
        check(servers(markdown) == QStringList { QStringLiteral("evil") },
              QStringLiteral("finds the server in ") + QString::fromUtf8(markdown));
    }
    for (const char* markdown : { "[a](https://example.com/b) and ![x](a/b.png)", "`//evil/s/a.png`",
                                  "```\n<img src=\"//evil/s/a.png\">\n```\n", "$$a \\\\ b$$" }) {
        check(servers(markdown).isEmpty(), QStringLiteral("no server in ") + QString::fromUtf8(markdown));
    }
}

} // namespace

int main(int argc, char** argv)
{
    QCoreApplication app(argc, argv);
    pagePolicy();
    networkServers();
    hostileMarkdown(QStringLiteral("webview"));
    qputenv("FASTMD_PDF_TEST_FORCE_BROWSER", "1");
    hostileMarkdown(QStringLiteral("browser"));
    hostileMindMap();
    if (failures == 0)
        qInfo("PASS");
    return failures ? 1 : 0;
}
