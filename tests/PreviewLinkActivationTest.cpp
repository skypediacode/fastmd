// Which links a document can open, against a real WebView2: a genuine click or
// key press follows a link, the document's own script never does. Input goes in
// through the DevTools protocol, which the browser treats as the user's; the
// mouse and other windows are not involved, and nothing is launched. Also covers
// PDF pages, which once made the viewer reopen the file forever.

#include "PreviewWidget.h"
#include "TerminalView.h"

#include <QApplication>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QScreen>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QImage>
#include <QTemporaryDir>
#include <QTest>
#include <QUrl>

#include <memory>
#include <optional>
#include <utility>

#include <windows.h>
#include <wrl.h>
#include "WebView2.h"

using Microsoft::WRL::Callback;

namespace {
constexpr int kLoadMs = 20000;
// Long enough for a navigation that is going to happen to have been reported.
constexpr int kSettleMs = 700;

// Everything a script can try, in a page that is never touched.
const char kAttack[] = R"JS(
  var link = document.getElementById('link');
  var bridge = window.chrome && window.chrome.webview;
  var steps = [
    function () { link.click(); },
    function () { link.dispatchEvent(new MouseEvent('click', { bubbles: true, cancelable: true, view: window })); },
    function () { link.dispatchEvent(new MouseEvent('auxclick', { bubbles: true, cancelable: true, button: 1 })); },
    function () { link.focus(); link.dispatchEvent(new KeyboardEvent('keydown', { key: 'Enter', bubbles: true })); },
    function () { window.open('https://example.com/open'); },
    function () { window.open('https://fastmd.assets/open-link?notes.md'); },
    function () { location.href = 'https://example.com/location'; },
    function () { location.href = 'ms-settings:display'; },
    function () { location.href = 'https://example.com/again'; },
    function () { location.href = 'https://fastmd.assets/open-link?notes.md'; },
    function () { bridge.postMessage({ type: 'openLink', href: 'notes.md', isTrusted: true }); },
    function () { var f = document.createElement('iframe'); f.src = 'mailto:a@example.com'; document.body.appendChild(f); }
  ];
  steps.forEach(function (step, i) {
    setTimeout(function () { try { step(); } catch (e) {} }, 60 * i);
  });
  setTimeout(function () { window.attacked = true; }, 60 * steps.length + 200);
)JS";

// Two pages covered by one web link. `action` runs when the document opens.
QByteArray pdfWithLink(const QByteArray& action = {})
{
    const QByteArrayList objects{
        QByteArray("<</Type/Catalog/Pages 2 0 R")
            + (action.isEmpty() ? QByteArray() : "/OpenAction<<" + action + ">>") + ">>",
        "<</Type/Pages/Kids[3 0 R 4 0 R]/Count 2>>",
        "<</Type/Page/Parent 2 0 R/MediaBox[0 0 600 800]/Annots[5 0 R]>>",
        "<</Type/Page/Parent 2 0 R/MediaBox[0 0 600 800]/Annots[5 0 R]>>",
        "<</Type/Annot/Subtype/Link/Rect[0 0 600 800]/Border[0 0 0]"
        "/A<</S/URI/URI(https://example.com/pdf)>>>>",
    };
    QByteArray pdf = "%PDF-1.7\n";
    QByteArray xref = "xref\n0 6\n0000000000 65535 f \n";
    for (int i = 0; i < objects.size(); ++i) {
        xref += QByteArray::number(pdf.size()).rightJustified(10, '0') + " 00000 n \n";
        pdf += QByteArray::number(i + 1) + " 0 obj\n" + objects.at(i) + "\nendobj\n";
    }
    const qsizetype start = pdf.size();
    return pdf + xref + "trailer<</Size 6/Root 1 0 R>>\nstartxref\n" + QByteArray::number(start)
        + "\n%%EOF\n";
}
} // namespace

class PreviewLinkActivationTest : public QObject {
    Q_OBJECT

private slots:
    void initTestCase();
    void cleanupTestCase();
    void init();
    void cleanup();

    void htmlScriptsOpenNothing();
    void htmlLinksFollowTheUser();
    void previewRawHtmlRunsNoScript();
    void previewLinksFollowTheUser();
    void viewersStillZoomByWheel();
    void htmlScriptsReadNoLocalFiles();
    void previewShowsImagesAfterViewer();
    void pdfPagesLoadOnce();
    void pdfLinksFollowTheUser();
    void previewReturnsAfterCrash();

private:
    QString write(const QString& name, const QByteArray& data) const;
    ICoreWebView2* webView() const { return static_cast<ICoreWebView2*>(m_preview->webViewForTest()); }
    // Shows a file and waits until it has loaded.
    void open(const QString& path, int pdfPage = 0);
    void openMarkdown(const QString& body);
    void countNavigations();
    QJsonValue eval(const QString& script) const;
    QJsonObject devTools(const char* method, const QJsonObject& params) const;
    void clickAt(QPoint point, const char* button = "left") const;
    void click(const QString& id, const char* button = "left") const;
    void pressEnterOn(const QString& id) const;
    // The one link requested since the last call; a description otherwise.
    QString followed(bool expectLink = true);

    QTemporaryDir m_dir;
    PreviewWidget* m_preview = nullptr;
    std::unique_ptr<QSignalSpy> m_links;
    std::unique_ptr<QSignalSpy> m_menus;
    int m_starts = 0;
    int m_completions = 0;
    bool m_counting = false;
};

void PreviewLinkActivationTest::initTestCase()
{
    QVERIFY(m_dir.isValid());
}

void PreviewLinkActivationTest::cleanupTestCase()
{
    PreviewWidget::shutdownSharedEnvironment();
}

void PreviewLinkActivationTest::init()
{
    m_preview = new PreviewWidget;
    m_preview->setAttribute(Qt::WA_ShowWithoutActivating);
    m_preview->resize(900, 700);
    if (const QList<QScreen*> screens = QGuiApplication::screens(); screens.size() > 1) {
        for (QScreen* screen : screens) {
            if (screen != QGuiApplication::primaryScreen())
                m_preview->move(screen->availableGeometry().topLeft() + QPoint(40, 40));
        }
    }
    m_links = std::make_unique<QSignalSpy>(m_preview, &PreviewWidget::linkRequested);
    m_menus = std::make_unique<QSignalSpy>(m_preview, &PreviewWidget::contextMenuRequested);
    m_starts = m_completions = 0;
    m_counting = false;
}

void PreviewLinkActivationTest::cleanup()
{
    m_links.reset();
    m_menus.reset();
    delete m_preview;
    m_preview = nullptr;
}

QString PreviewLinkActivationTest::write(const QString& name, const QByteArray& data) const
{
    const QString path = m_dir.filePath(name);
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly) || file.write(data) != data.size())
        return {};
    return path;
}

void PreviewLinkActivationTest::countNavigations()
{
    if (std::exchange(m_counting, true))
        return;
    EventRegistrationToken token{};
    webView()->add_NavigationStarting(Callback<ICoreWebView2NavigationStartingEventHandler>(
        [this](ICoreWebView2*, ICoreWebView2NavigationStartingEventArgs*) -> HRESULT {
            ++m_starts;
            return S_OK;
        }).Get(), &token);
    webView()->add_NavigationCompleted(Callback<ICoreWebView2NavigationCompletedEventHandler>(
        [this](ICoreWebView2*, ICoreWebView2NavigationCompletedEventArgs* args) -> HRESULT {
            BOOL ok = FALSE;
            args->get_IsSuccess(&ok);
            m_completions += ok ? 1 : 0;
            return S_OK;
        }).Get(), &token);
}

void PreviewLinkActivationTest::open(const QString& path, int pdfPage)
{
    QVERIFY(!path.isEmpty());
    // Subscribe before navigating. A cached local file can finish within
    // the first polling interval while the controller is being created.
    if (!webView()) {
        openMarkdown(QStringLiteral("<p>ready</p>"));
        QVERIFY(webView());
    }
    countNavigations();
    const int before = m_completions;
    m_preview->showReadOnlyFile(path, pdfPage);
    QTRY_VERIFY_WITH_TIMEOUT(m_completions > before, kLoadMs);
}

void PreviewLinkActivationTest::openMarkdown(const QString& body)
{
    QSignalSpy rendered(m_preview, &PreviewWidget::previewRendered);
    m_preview->setBodyHtml(body);
    m_preview->show();
    m_preview->ensureInitialized();
    QTRY_VERIFY_WITH_TIMEOUT(webView() && !rendered.isEmpty(), kLoadMs);
}

// Not ExecuteScript(): that counts as a user gesture and would hide a failure.
QJsonValue PreviewLinkActivationTest::eval(const QString& script) const
{
    return devTools("Runtime.evaluate", { { "expression", script }, { "returnByValue", true } })
        .value("result").toObject().value("value");
}

QJsonObject PreviewLinkActivationTest::devTools(const char* method, const QJsonObject& params) const
{
    auto answer = std::make_shared<std::optional<QString>>();
    const QString json = QString::fromUtf8(QJsonDocument(params).toJson(QJsonDocument::Compact));
    webView()->CallDevToolsProtocolMethod(
        reinterpret_cast<LPCWSTR>(QString::fromLatin1(method).utf16()),
        reinterpret_cast<LPCWSTR>(json.utf16()),
        Callback<ICoreWebView2CallDevToolsProtocolMethodCompletedHandler>(
            [answer](HRESULT hr, LPCWSTR result) -> HRESULT {
                *answer = SUCCEEDED(hr) && result ? QString::fromWCharArray(result) : QString();
                return S_OK;
            }).Get());
    if (!QTest::qWaitFor([&] { return answer->has_value(); }, kLoadMs) || answer->value().isEmpty())
        qWarning("%s failed", method);
    return QJsonDocument::fromJson(answer->value_or(QString()).toUtf8()).object();
}

void PreviewLinkActivationTest::clickAt(QPoint point, const char* button) const
{
    for (const char* type : { "mousePressed", "mouseReleased" }) {
        devTools("Input.dispatchMouseEvent", { { "type", type }, { "x", point.x() }, { "y", point.y() },
                                               { "button", button }, { "clickCount", 1 } });
    }
}

void PreviewLinkActivationTest::click(const QString& id, const char* button) const
{
    const QJsonArray at = eval(QStringLiteral(
        "(function(){var e=document.getElementById('%1');e.scrollIntoView({behavior:'instant',block:'center'});"
        "var r=e.getBoundingClientRect();return [r.left+r.width/2,r.top+r.height/2];})()").arg(id)).toArray();
    QCOMPARE(at.size(), 2);
    clickAt(QPoint(int(at.at(0).toDouble()), int(at.at(1).toDouble())), button);
}

void PreviewLinkActivationTest::pressEnterOn(const QString& id) const
{
    eval(QStringLiteral("document.getElementById('%1').focus()").arg(id));
    devTools("Input.dispatchKeyEvent", { { "type", "keyDown" }, { "key", "Enter" }, { "code", "Enter" },
                                         { "windowsVirtualKeyCode", 13 }, { "text", "\r" } });
    devTools("Input.dispatchKeyEvent", { { "type", "keyUp" }, { "key", "Enter" }, { "code", "Enter" },
                                         { "windowsVirtualKeyCode", 13 } });
}

QString PreviewLinkActivationTest::followed(bool expectLink)
{
    if (expectLink && m_links->isEmpty())
        m_links->wait(3000);
    QTest::qWait(expectLink ? 50 : kSettleMs);
    QStringList hrefs;
    for (const QList<QVariant>& arguments : std::as_const(*m_links))
        hrefs << arguments.at(0).toString();
    m_links->clear();
    return hrefs.isEmpty() ? QStringLiteral("(none)") : hrefs.join(QStringLiteral(" | "));
}

void PreviewLinkActivationTest::htmlScriptsOpenNothing()
{
    // The bridge can also ask for a menu or edit a task list: not from here.
    open(write(QStringLiteral("attack.html"), QByteArray(
        "<!doctype html><p><a id=link href='notes.md'>x</a></p><script>") + kAttack
        + "bridge.postMessage({ type: 'contextMenu', x: 1, y: 1, linkHref: 'notes.md' });</script>"));
    QTRY_VERIFY_WITH_TIMEOUT(eval(QStringLiteral("window.attacked === true")).toBool(), kLoadMs);
    QCOMPARE(followed(false), QStringLiteral("(none)"));
    QCOMPARE(m_menus->size(), 0);
}

void PreviewLinkActivationTest::htmlLinksFollowTheUser()
{
    const QString page = write(QStringLiteral("page.html"),
        "<!doctype html><p><a id=rel href='notes.md#x'>relative</a></p>"
        "<p><a id=web href='https://example.com/'>web</a></p>"
        "<p><a id=blank target=_blank href='https://example.com/blank'>blank</a></p>"
        "<p><a id=mail href='mailto:a@example.com'>mail</a></p>"
        "<p><button id=button onclick=\"location.href='https://example.com/button'\">button</button></p>"
        "<p><a id=anchor href='#far'>anchor</a></p><div style='height:3000px'></div><p id=far>far</p>");
    open(page);
    const QString folder = QUrl::fromLocalFile(m_dir.path()).toString() + QLatin1Char('/');
    click(QStringLiteral("rel"));
    QCOMPARE(followed(), folder + QStringLiteral("notes.md#x"));
    click(QStringLiteral("web"));
    QCOMPARE(followed(), QStringLiteral("https://example.com/"));
    click(QStringLiteral("web"), "middle");
    QCOMPARE(followed(), QStringLiteral("https://example.com/"));
    pressEnterOn(QStringLiteral("web"));
    QCOMPARE(followed(), QStringLiteral("https://example.com/"));
    click(QStringLiteral("blank"));
    QCOMPARE(followed(), QStringLiteral("https://example.com/blank"));
    click(QStringLiteral("mail"));
    QCOMPARE(followed(), QStringLiteral("mailto:a@example.com"));
    click(QStringLiteral("button"));
    QCOMPARE(followed(), QStringLiteral("https://example.com/button"));
    click(QStringLiteral("anchor"));
    QCOMPARE(followed(false), QStringLiteral("(none)"));
    QCOMPARE(eval(QStringLiteral("location.hash")).toString(), QStringLiteral("#far"));
    QVERIFY(eval(QStringLiteral("window.scrollY")).toDouble() > 1000);
}

// Raw HTML in Markdown reaches the preview's own page, which FastMD trusts.
void PreviewLinkActivationTest::previewRawHtmlRunsNoScript()
{
    const QString attack = QString::fromLatin1(kAttack).toHtmlEscaped();
    openMarkdown(QStringLiteral(
        "<p><a id=\"link\" href=\"notes.md\">x</a></p>"
        "<p><img src=\"https://fastmd.doc/none.png\" onerror=\"window.ran = 'onerror'; %1\"></p>"
        "<svg onload=\"window.ran = 'onload'\"></svg>"
        "<p><a id=\"js\" href=\"javascript:window.ran='href'\">x</a></p>").arg(attack));
    click(QStringLiteral("js"));
    QTest::qWait(kSettleMs);
    m_links->clear();
    QTest::qWait(kSettleMs);
    QCOMPARE(followed(false), QStringLiteral("(none)"));
    QCOMPARE(eval(QStringLiteral("String(window.ran) + String(window.attacked)")).toString(),
             QStringLiteral("undefinedundefined"));
    QVERIFY(eval(QStringLiteral("!!document.getElementById('link')")).toBool());
}

void PreviewLinkActivationTest::previewLinksFollowTheUser()
{
    const QString authored = QStringLiteral("../a%20b's.md?x=1&y=2#li%C3%AAn");
    openMarkdown(QStringLiteral(
        "<p><a id=\"rel\" href=\"%1\">relative</a></p>"
        "<p><a id=\"raw\" href=\"ghi chú+.md\">unicode</a></p>"
        "<p><a id=\"web\" href=\"https://example.com/\">web</a></p>"
        "<p><a id=\"lost\" href=\"#missing\">missing</a></p>"
        "<p><a id=\"anchor\" href=\"#far\">anchor</a></p>"
        "<div style=\"height:3000px\"></div><h2 id=\"far\">far</h2>").arg(authored.toHtmlEscaped()));
    click(QStringLiteral("rel"));
    QCOMPARE(followed(), authored);
    click(QStringLiteral("rel"), "middle");
    QCOMPARE(followed(), authored);
    pressEnterOn(QStringLiteral("rel"));
    QCOMPARE(followed(), authored);
    click(QStringLiteral("raw"));
    QCOMPARE(followed(), QStringLiteral("ghi chú+.md"));
    click(QStringLiteral("web"));
    QCOMPARE(followed(), QStringLiteral("https://example.com/"));
    click(QStringLiteral("lost"));
    QCOMPARE(followed(), QStringLiteral("#missing"));
    click(QStringLiteral("anchor"));
    QCOMPARE(followed(false), QStringLiteral("(none)"));
    QVERIFY(eval(QStringLiteral("window.scrollY")).toDouble() > 1000);
}

void PreviewLinkActivationTest::viewersStillZoomByWheel()
{
    const QString html = write(QStringLiteral("zoom.html"), "<!doctype html><p>zoom</p>");
    const QString svg = write(QStringLiteral("zoom.svg"),
        "<svg xmlns='http://www.w3.org/2000/svg' width='400' height='300'><rect width='400' height='300'/></svg>");
    for (const QString& path : { html, svg }) {
        open(path);
        const double before = eval(QStringLiteral("window.devicePixelRatio")).toDouble();
        QVERIFY(before > 0);
        devTools("Input.dispatchMouseEvent", { { "type", "mouseWheel" }, { "x", 100 }, { "y", 100 },
                                               { "deltaX", 0 }, { "deltaY", -120 }, { "modifiers", 2 } });
        QTRY_VERIFY(eval(QStringLiteral("window.devicePixelRatio")).toDouble() > before);
        m_preview->resetHtmlZoom();
    }
}

// The preview reaches local images through virtual hosts. A page opened as a
// document must not be able to read files through them.
void PreviewLinkActivationTest::htmlScriptsReadNoLocalFiles()
{
    const QString secret = write(QStringLiteral("secret.txt"), "local-secret");
    const QString drive = QStringLiteral("https://fastmd.drive-%1/").arg(secret.at(0).toLower())
        + QString::fromLatin1(QUrl::toPercentEncoding(secret.mid(3), "/"));
    const QString page = write(QStringLiteral("reader.html"), QStringLiteral(
        "<!doctype html><p>reader</p><script>window.read = [];"
        "Promise.all(['%1', 'https://fastmd.doc/secret.txt', 'https://fastmd.assets/preview/preview.css',"
        " 'secret.txt'].map(function (u) {"
        "return fetch(u).then(function (r) { return r.text(); })"
        ".then(function (t) { window.read.push(u); }, function () {}); }))"
        ".then(function () { window.finished = true; });</script>").arg(drive).toUtf8());
    open(page);
    QTRY_VERIFY_WITH_TIMEOUT(eval(QStringLiteral("window.finished === true")).toBool(), kLoadMs);
    QCOMPARE(eval(QStringLiteral("window.read.join(' ')")).toString(), QString());
}

void PreviewLinkActivationTest::previewShowsImagesAfterViewer()
{
    QImage image(6, 4, QImage::Format_RGB32);
    image.fill(Qt::red);
    const QString path = m_dir.filePath(QStringLiteral("picture.png"));
    QVERIFY(image.save(path));
    m_preview->setBasePath(m_dir.filePath(QStringLiteral("doc.md")));
    open(write(QStringLiteral("plain.html"), "<!doctype html><p>page</p>"));
    m_preview->showReadOnlyFile(QString());
    openMarkdown(QStringLiteral("<p><img id=\"rel\" src=\"picture.png\"><img id=\"abs\" src=\"%1\"></p>").arg(path));
    for (const char* id : { "rel", "abs" }) {
        QTRY_COMPARE_WITH_TIMEOUT(
            eval(QStringLiteral("(document.getElementById('%1') || {}).naturalWidth").arg(QLatin1String(id))).toInt(),
            6, kLoadMs);
    }
}

void PreviewLinkActivationTest::pdfPagesLoadOnce()
{
    const QString path = write(QStringLiteral("two pages.pdf"), pdfWithLink());
    const auto source = [this] {
        LPWSTR raw = nullptr;
        webView()->get_Source(&raw);
        const QUrl url(QString::fromWCharArray(raw));
        CoTaskMemFree(raw);
        return url;
    };
    open(path);
    QCOMPARE(followed(false), QStringLiteral("(none)"));
    QCOMPARE(source(), QUrl::fromLocalFile(path));
    // Each page is one load of the same file, never a link back to it.
    for (const int page : { 2, 1, 99 }) {
        const int starts = m_starts;
        const int completions = m_completions;
        open(path, page);
        QCOMPARE(followed(false), QStringLiteral("(none)"));
        QCOMPARE(m_starts, starts + 1);
        QCOMPARE(m_completions, completions + 1);
        QCOMPARE(source().fragment(), QStringLiteral("page=%1").arg(page));
        QCOMPARE(source().toLocalFile(), path);
    }
    // A later reload is the user's own and does not return to that page.
    m_preview->refreshPreview();
    QTRY_VERIFY_WITH_TIMEOUT(!source().hasFragment(), kLoadMs);
    QCOMPARE(followed(false), QStringLiteral("(none)"));
}

void PreviewLinkActivationTest::pdfLinksFollowTheUser()
{
    for (const char* action : { "/S/URI/URI(https://example.com/auto)",
                                "/S/JavaScript/JS(app.launchURL\\('https://example.com/auto', true\\);)",
                                "/S/JavaScript/JS(this.getURL\\('https://example.com/auto'\\);)",
                                "/S/Launch/F(C:/Windows/notepad.exe)" }) {
        open(write(QStringLiteral("auto.pdf"), pdfWithLink(action)));
        QCOMPARE(followed(false), QStringLiteral("(none)"));
    }
    clickAt(QPoint(450, 400));
    QCOMPARE(followed(), QStringLiteral("https://example.com/pdf"));
}

// Ends the page's process, then the browser's, which the terminal shares.
void PreviewLinkActivationTest::previewReturnsAfterCrash()
{
    const auto shown = [this] {
        return webView() && eval(QStringLiteral("!!document.getElementById('mark')")).toBool();
    };
    const auto crashPage = [this] {
        QSignalSpy rendered(m_preview, &PreviewWidget::previewRendered);
        webView()->CallDevToolsProtocolMethod(L"Page.crash", L"{}", nullptr);
        QTRY_VERIFY_WITH_TIMEOUT(!rendered.isEmpty(), kLoadMs);
    };
    openMarkdown(QStringLiteral("<p id=\"mark\">text</p>"));
    QVERIFY(shown());
    crashPage();
    QVERIFY(shown());

    TerminalView terminal;
    terminal.setAttribute(Qt::WA_ShowWithoutActivating);
    terminal.move(m_preview->pos());
    terminal.show();
    QTRY_VERIFY_WITH_TIMEOUT(terminal.isReady(), kLoadMs);
    UINT32 pid = 0;
    QVERIFY(SUCCEEDED(webView()->get_BrowserProcessId(&pid)) && pid != 0);
    {
        QSignalSpy rendered(m_preview, &PreviewWidget::previewRendered);
        const HANDLE process = OpenProcess(PROCESS_TERMINATE, FALSE, pid);
        QVERIFY(process && TerminateProcess(process, 1));
        CloseHandle(process);
        QTRY_VERIFY_WITH_TIMEOUT(!rendered.isEmpty(), kLoadMs);
    }
    QVERIFY(shown());
    QTRY_VERIFY(terminal.findChild<QLabel*>(QStringLiteral("terminalFallbackLabel")));
    QVERIFY(!terminal.isReady());

    // The third failure in a row stops, until the user asks again.
    crashPage();
    QVERIFY(!webView());
    auto* message = m_preview->findChild<QLabel*>();
    QVERIFY(message);
    QSignalSpy rendered(m_preview, &PreviewWidget::previewRendered);
    emit message->linkActivated(QStringLiteral("retry"));
    QTRY_VERIFY_WITH_TIMEOUT(!rendered.isEmpty(), kLoadMs);
    QVERIFY(!m_preview->findChild<QLabel*>());
    QVERIFY(shown());
}

int main(int argc, char** argv)
{
    QStandardPaths::setTestModeEnabled(true);
    QApplication app(argc, argv);
    PreviewLinkActivationTest test;
    return QTest::qExec(&test, argc, argv);
}

#include "PreviewLinkActivationTest.moc"
