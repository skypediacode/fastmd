// The shared link authority: what a destination means, where it points on disk,
// and what may be done with the file. Links only Qt6::Core and the two pure
// modules, so nothing here can open an application.
#include "LinkNavigation.h"
#include "MarkdownToc.h"

#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QTemporaryDir>

#include <cstdio>

#include <windows.h>

using namespace LinkNavigation;
using Kind = Target::Kind;

namespace {
int failures = 0;
int checks = 0;
void check(bool ok, const char* expression, int line)
{
    ++checks;
    if (!ok) {
        ++failures;
        std::printf("FAIL line %d: %s\n", line, expression);
    }
}
#define CHECK(...) check((__VA_ARGS__), #__VA_ARGS__, __LINE__)

const QString kSource = QStringLiteral("D:\\notes\\sub\\source.md");

Target at(const char* href, const QString& source = kSource)
{
    return classify(QString::fromUtf8(href), source);
}
bool isPath(const char* href, const char* path, const char* fragment = "",
            const QString& source = kSource)
{
    const Target target = at(href, source);
    const bool ok = target.kind == Kind::Local && target.path == QString::fromUtf8(path)
        && target.fragment == QString::fromUtf8(fragment);
    if (!ok)
        std::printf("  %s -> kind %d path \"%s\" fragment \"%s\"\n", href, int(target.kind),
                    qPrintable(target.path), qPrintable(target.fragment));
    return ok;
}
bool isKind(const char* href, Kind kind, const QString& source = kSource)
{
    return at(href, source).kind == kind;
}

void testLocalPaths()
{
    CHECK(isPath("other.md", "D:/notes/sub/other.md"));
    CHECK(isPath("./other.md", "D:/notes/sub/other.md"));
    CHECK(isPath("../README.md", "D:/notes/README.md"));
    CHECK(isPath("..\\README.md", "D:/notes/README.md"));
    CHECK(isPath("a%5Cb.md", "D:/notes/sub/a/b.md"));
    CHECK(isPath("/root.md", "D:/root.md"));
    CHECK(isPath("C:\\docs\\a.md", "C:/docs/a.md"));
    CHECK(isPath("C:/docs/a.md", "C:/docs/a.md"));
    CHECK(isPath("/C:/docs/a.md", "C:/docs/a.md"));
    CHECK(isPath("C:%5Cdocs%5Ca.md", "C:/docs/a.md"));
    CHECK(isPath("folder/", "D:/notes/sub/folder"));
    CHECK(isPath("notes.md?raw=1#top", "D:/notes/sub/notes.md", "top"));
}

void testDecoding()
{
    CHECK(isPath("my%20file.md", "D:/notes/sub/my file.md"));
    CHECK(isPath("my file.md", "D:/notes/sub/my file.md"));
    CHECK(isPath("ghi chú.md", "D:/notes/sub/ghi chú.md"));
    CHECK(isPath("ghi%20ch%C3%BA.md", "D:/notes/sub/ghi chú.md"));
    CHECK(isPath("C%23.md", "D:/notes/sub/C#.md"));
    CHECK(isPath("C%23.md#a%23b", "D:/notes/sub/C#.md", "a#b"));
    CHECK(isPath("50%2525.md", "D:/notes/sub/50%25.md"));
    CHECK(isPath("100%.md", "D:/notes/sub/100%.md"));
    CHECK(isPath("a%zz%41.md", "D:/notes/sub/a%zzA.md"));
    CHECK(isPath("a.md#li%C3%AAn-k%E1%BA%BFt", "D:/notes/sub/a.md", "liên-kết"));
    CHECK(at("C#notes.md").literalPath == QStringLiteral("D:/notes/sub/C#notes.md"));
    CHECK(at("plain.md").literalPath.isEmpty());
}

void testFileUrlsAndNetwork()
{
    CHECK(isPath("file:///C:/docs/my%20file.md#x", "C:/docs/my file.md", "x"));
    CHECK(isPath("file:/C:/docs/a.md", "C:/docs/a.md"));
    CHECK(isPath("file://localhost/C:/docs/a.md", "C:/docs/a.md"));
    CHECK(isPath("file://C:/docs/a.md", "C:/docs/a.md"));
    CHECK(isPath("FILE:///C:/docs/a.md", "C:/docs/a.md"));
    CHECK(isPath("file://server/share/a.md", "//server/share/a.md"));
    CHECK(isPath("\\\\server\\share\\a.md", "//server/share/a.md"));
    // What CommonMark leaves of \\server\share, in the Editor and the Preview.
    CHECK(isPath("\\server\\share\\a.md", "//server/share/a.md"));
    CHECK(isPath("%5Cserver%5Cshare%5Ca.md", "//server/share/a.md"));
    CHECK(isPath("\\root.md", "D:/root.md"));

    CHECK(at("\\\\server\\share\\a.md").foreignServer == QStringLiteral("server"));
    const QString shared = QStringLiteral("//Server/share/dir/source.md");
    CHECK(isPath("a.md", "//Server/share/dir/a.md", "", shared));
    CHECK(isPath("/a.md", "//Server/share/a.md", "", shared));
    CHECK(at("a.md", shared).foreignServer.isEmpty());
    CHECK(at("\\\\server\\other\\a.md", shared).foreignServer.isEmpty());
    CHECK(at("\\\\evil\\share\\a.md", shared).foreignServer == QStringLiteral("evil"));
    CHECK(at("C:/a.md", shared).foreignServer.isEmpty());
    CHECK(isKind("//example.com/page", Kind::Web));
    CHECK(at("//example.com/page").url == QUrl(QStringLiteral("https://example.com/page")));
    CHECK(isRemote(QStringLiteral("//server/share/a.md")));
    CHECK(!isRemote(QDir::tempPath()));
}

void testUnsafePaths()
{
    CHECK(isKind("\\\\?\\C:\\a.md", Kind::Invalid));
    CHECK(isKind("\\\\.\\pipe\\x", Kind::Invalid));
    CHECK(isKind("\\\\server", Kind::Invalid));
    CHECK(isKind("nul.txt", Kind::Invalid));
    CHECK(isKind("sub/CON", Kind::Invalid));
    CHECK(isKind("a.md%3Astream", Kind::Invalid));
    CHECK(isKind("C:/a.md%3Astream", Kind::Invalid));
    CHECK(isKind("C:relative.md", Kind::Invalid));
    CHECK(isKind("a%00b.md", Kind::Invalid));
    CHECK(isKind("java\nscript:alert(1)", Kind::Invalid));
    CHECK(isKind("", Kind::Invalid));
    CHECK(isKind("#", Kind::Invalid));
}

void testSchemes()
{
    CHECK(isKind("https://example.com/a%20b?q=1#f", Kind::Web));
    CHECK(isKind("HTTP://example.com", Kind::Web));
    CHECK(isKind("mailto:someone@example.com", Kind::Web));
    CHECK(isKind("https:", Kind::Invalid));
    for (const char* href : { "javascript:alert(1)", "JavaScript:alert(1)", " javascript:x",
                              "data:text/html,x", "vbscript:x", "ms-settings:display", "shell:startup",
                              "search-ms:query=x", "ftp://example.com/x", "about:blank" })
        CHECK(isKind(href, Kind::Blocked));
}

void testAnchorsAndUnsaved()
{
    CHECK(isKind("#heading", Kind::Anchor));
    CHECK(at("#li%C3%AAn-k%E1%BA%BFt").fragment == QStringLiteral("liên-kết"));
    CHECK(isKind("notes.md", Kind::NeedsSource, QString()));
    CHECK(isKind("../notes.md#x", Kind::NeedsSource, QString()));
    CHECK(isKind("/notes.md", Kind::NeedsSource, QString()));
    CHECK(isKind("C:/notes.md", Kind::Local, QString()));
    CHECK(isKind("#x", Kind::Anchor, QString()));
    CHECK(isKind("https://example.com", Kind::Web, QString()));
}

void testDescribe()
{
    CHECK(describe(at("../a%20b.md#x")) == QStringLiteral("D:\\notes\\a b.md#x"));
    CHECK(describe(at("#x")) == QStringLiteral("#x"));
    CHECK(describe(at("https://example.com/a")) == QStringLiteral("https://example.com/a"));
    CHECK(describe(at("javascript:x")).isEmpty());
}

void testProbe()
{
    QTemporaryDir dir;
    const QString source = dir.filePath(QStringLiteral("source.md"));
    const auto touch = [&](const QString& name) {
        QFile file(dir.filePath(name));
        if (!file.open(QIODevice::WriteOnly))
            std::printf("cannot create %s\n", qPrintable(name));
    };
    touch(QStringLiteral("ghi chú 1.md"));
    touch(QStringLiteral("C#notes.md"));
    touch(QStringLiteral("a.md"));
    touch(QStringLiteral("a.md#b"));
    QDir(dir.path()).mkdir(QStringLiteral("folder"));

    Target target = at("ghi%20ch%C3%BA%201.md", source);
    CHECK(probe(target, source) == Found::File);
    target = at("folder", source);
    CHECK(probe(target, source) == Found::Directory);
    target = at("missing.md", source);
    CHECK(probe(target, source) == Found::Missing);
    CHECK(target.path.endsWith(QStringLiteral("/missing.md")));
    target = at("C#notes.md", source);
    CHECK(probe(target, source) == Found::File);
    CHECK(target.path.endsWith(QStringLiteral("/C#notes.md")) && target.fragment.isEmpty());
    target = at("a.md#b", source);
    CHECK(probe(target, source) == Found::File);
    CHECK(target.path.endsWith(QStringLiteral("/a.md")) && target.fragment == QStringLiteral("b"));
}

bool symlink(const QString& link, const QString& target, DWORD flags = 0)
{
    return CreateSymbolicLinkW(reinterpret_cast<LPCWSTR>(QDir::toNativeSeparators(link).utf16()),
                               reinterpret_cast<LPCWSTR>(QDir::toNativeSeparators(target).utf16()),
                               flags | SYMBOLIC_LINK_FLAG_ALLOW_UNPRIVILEGED_CREATE);
}

// Every way to a foreign server stops before the server is contacted. The host
// cannot resolve, so a probe that did reach out would say Missing instead.
void testNetworkConfirmation()
{
    const auto asks = [](Target target, const QString& source) {
        return target.kind == Kind::Local && probe(target, source) == Found::NeedsConfirmation
            && target.foreignServer == QStringLiteral("fastmd-test.invalid");
    };
    CHECK(asks(at("\\\\fastmd-test.invalid\\share\\a.md"), kSource));
    CHECK(asks(at("file://fastmd-test.invalid/share/a.md"), kSource));
    CHECK(asks(at("%2F%2Ffastmd-test.invalid/share/a.md"), kSource));
    CHECK(asks(at("\\\\fastmd-test.invalid\\share\\a.md", QString()), QString()));

    // The raw-'#' reading must stay on the server the user is asked about.
    const QString shared = QStringLiteral("//server/share/dir/source.md");
    for (const char* href : { "a#/../../../../evil/share/x.md", "a#/../../../../../evil/share/x.md",
                              "\\\\server\\share\\a#\\..\\..\\..\\evil\\share\\x.md" }) {
        const Target target = at(href, shared);
        CHECK(target.foreignServer.isEmpty());
        CHECK(target.literalPath.isEmpty()
              || target.literalPath.startsWith(QLatin1String("//server/"), Qt::CaseInsensitive));
    }

    QTemporaryDir dir;
    const QString source = dir.filePath(QStringLiteral("source.md"));
    const QString remote = QStringLiteral("//fastmd-test.invalid/share");
    QDir(dir.path()).mkdir(QStringLiteral("real"));
    QFile file(dir.filePath(QStringLiteral("real/a.md")));
    CHECK(file.open(QIODevice::WriteOnly));
    file.close();
    if (!symlink(dir.filePath(QStringLiteral("remote.md")), remote + QStringLiteral("/a.md"))) {
        std::printf("SKIP symbolic links: creating them needs Developer Mode or elevation\n");
        return;
    }
    CHECK(symlink(dir.filePath(QStringLiteral("remotedir")), remote, SYMBOLIC_LINK_FLAG_DIRECTORY));
    CHECK(symlink(dir.filePath(QStringLiteral("chain.md")), QStringLiteral("remote.md")));
    CHECK(symlink(dir.filePath(QStringLiteral("c#d.md")), remote + QStringLiteral("/a.md")));
    CHECK(symlink(dir.filePath(QStringLiteral("local")), QStringLiteral("real"), SYMBOLIC_LINK_FLAG_DIRECTORY));
    CHECK(symlink(dir.filePath(QStringLiteral("real/up.md")), QStringLiteral("../remotedir/a.md")));
    CHECK(symlink(dir.filePath(QStringLiteral("loop")), QStringLiteral("loop"), SYMBOLIC_LINK_FLAG_DIRECTORY));
    for (const char* href : { "remote.md", "remotedir/sub/a.md", "chain.md", "c#d.md", "local/up.md" })
        CHECK(asks(at(href, source), source));
    Target target = at("local/a.md", source);
    CHECK(probe(target, source) == Found::File && target.foreignServer.isEmpty());
    target = at("loop/a.md", source);
    CHECK(probe(target, source) == Found::Missing);
    // Agreeing to one server is not agreeing to another.
    const QString other = QStringLiteral("other-test.invalid");
    target = at("remote.md", source);
    CHECK(probe(target, source, other) == Found::NeedsConfirmation);
    CHECK(symlink(dir.filePath(QStringLiteral("a#b.md")), QStringLiteral("//other-test.invalid/share/a.md")));
    target = at("a#b.md", source);
    CHECK(probe(target, source) == Found::NeedsConfirmation && target.foreignServer == other);
    target = at("a#b.md", source);
    CHECK(probe(target, source, QStringLiteral("fastmd-test.invalid")) == Found::Missing);
    // The network by its device name.
    if (symlink(dir.filePath(QStringLiteral("device.md")),
                QStringLiteral("//?/GLOBALROOT/Device/Mup/fastmd-test.invalid/share/a.md"))) {
        target = at("device.md", source);
        CHECK(probe(target, source) == Found::NeedsConfirmation);
    }
    // A document opened through the link is already on that server.
    const QString within = dir.filePath(QStringLiteral("remotedir/source.md"));
    target = at("real/a.md", source);
    CHECK(probe(target, within) == Found::File);
}

void testPdfPages()
{
    CHECK(pdfPage(at("report.pdf#page=3").fragment) == 3);
    CHECK(pdfPage(at("../documents/manual.pdf#page=15").fragment) == 15);
    const Target url = at("file:///C:/Documents/report.pdf#page=5");
    CHECK(url.path == QStringLiteral("C:/Documents/report.pdf") && pdfPage(url.fragment) == 5);
    CHECK(pdfPage(QStringLiteral("zoom=50&Page=2")) == 2);
    CHECK(pdfPage(QString()) == 0);
    CHECK(pdfPage(QStringLiteral("section")) == 0);
    for (const char* bad : { "page=", "page=0", "page=-1", "page=+1", "page=abc", "page=2x", "page=99999999999" })
        CHECK(pdfPage(QString::fromLatin1(bad)) == -1);
}

void testFileActions()
{
    const auto action = [](const char* name, bool native, bool preferDefault = false) {
        return fileAction(QStringLiteral("C:/x/") + QString::fromUtf8(name), native, preferDefault);
    };
    CHECK(action("a.md", true) == FileAction::OpenInFastMD);
    CHECK(action("a.pdf", true) == FileAction::OpenInFastMD);
    CHECK(action("a.md", true, true) == FileAction::OpenWithDefaultApplication);
    for (const char* name : { "a.docx", "a.xlsx", "a.pptx", "a.zip", "noextension" })
        CHECK(action(name, false) == FileAction::OpenWithDefaultApplication);
    for (const char* name : { "a.exe", "A.EXE", "a.msi", "a.scr", "a.com", "a.jar", "a.reg", "a.hta",
                              "a.diagcab", "a.rdp", "a.search-ms", "a.ahk", "a.xbap", "a.iso", "a.settingcontent-ms" })
        CHECK(action(name, false) == FileAction::RevealInExplorer);
    // Scripts are text: shown as source, but never handed to an interpreter.
    for (const char* name : { "a.bat", "a.cmd", "a.ps1", "a.vbs", "a.js", "a.py" }) {
        CHECK(action(name, true) == FileAction::OpenInFastMD);
        CHECK(action(name, true, true) == FileAction::RevealInExplorer);
    }
    for (const char* name : { "a.lnk", "a.url" }) {
        CHECK(action(name, true) == FileAction::RevealInExplorer);
        CHECK(action(name, true, true) == FileAction::RevealInExplorer);
    }
    for (const char* href : { "setup.exe.", "setup.exe%20", "setup.exe%2E%20" }) {
        const Target target = at(href);
        CHECK(target.path == QStringLiteral("D:/notes/sub/setup.exe") && isProgram(target.path));
    }
}

void testResourceServers()
{
    const QString own = QStringLiteral("D:/notes/a.md");
    const auto servers = [&own](const char* html, const QString& source = QString()) {
        return LinkNavigation::resourceServers(QString::fromUtf8(html), source.isEmpty() ? own : source)
            .join(QLatin1Char('|'));
    };
    const QString evil = QStringLiteral("evil");
    for (const char* html : {
             "<img src=\"//evil/s/a.png\">", "<IMG SRC='\\\\evil\\s\\a.png'>", "<img src=//evil/s/a.png>",
             "<img alt=\"a > b\" src=\"file://evil/s/a.png\">", "<img src=\"file:////evil/s/a.png\">",
             "<img src=\" &#47;&#x2f;evil/s/a.png\">", "<img src=\"&sol;&sol;evil&sol;a.png\">",
             "<img src=\"/\t/evil/a.png\">", "<img src=\"//?/UNC/evil/s/a.png\">",
             "<img srcset=\"a.png 1x, //evil/s/b.png 2x\">",
             "<img srcset=\"a.png 1x,//evil/s/b.png 2x\">", "<p style=\"background:url(//evil/s/a.png)\">",
             "<p style=\"background:url(\\2f\\2f evil/s/a.png)\">", "<p style=\"background:url(&quot;//evil/a&quot;)\">",
             "<style>@import '//evil/s/a.css';</style>", "<svg><image xlink:href=\"//evil/s/a.png\"/></svg>",
             "<link rel=stylesheet href=//evil/s/a.css>", "<video poster=\"//evil/s/a.png\"></video>",
             "<img alt=\"x src=//evil/s/a.png>\" src=\"//evil/s/b.png\">", "<x/src=y><img/src=\"//evil/a.png\">",
             "<img src=\"&#1;//evil/s/a.png\">",
             "<svg><image><set attributeName=\"href\" to=\"//evil/s/a.png\"/></image></svg>",
             "<svg><image><animate attributeName=\"href\" values=\"a.png;//evil/s/a.png\"/></image></svg>",
             "<svg><rect filter=\"url(//evil/s/a.svg#f)\"/></svg>",
             "<link rel=preload as=image imagesrcset=\"//evil/s/a.png 1x\">",
             "<iframe srcdoc=\"&lt;img src=//evil/s/a.png&gt;\"></iframe>",
             "<iframe srcdoc='<img\nsrc=\"//evil/s/a.png\">'></iframe>",
             "<iframe srcdoc=\"&lt;iframe srcdoc=&quot;&amp;lt;img src=//evil/s/a.png&amp;gt;&quot;&gt;\"></iframe>",
             "<a/srcdoc=<a/srcdoc=<a/srcdoc=<a/srcdoc=<a/srcdoc=<a/srcdoc=<a/src=//evil/s/a.png>" }) {
        if (servers(html) != evil)
            std::printf("  for %s\n", html);
        CHECK(servers(html) == evil);
    }
    for (const char* html : {
             "<img src=\"https://example.com//a/b.png\">", "<img src=\"a//b/c.png\">", "<img src=\"file:///C:/a/b.png\">",
             "<img src=\"C:\\a\\b.png\">", "<img src=\"file://localhost/C:/a.png\">", "<a href=\"//evil/s/a.md\">x</a>",
             "<img alt=\"//evil/s/a\" src=\"a.png\">", "<p>//evil/s/a.png \"//evil/s\"</p>",
             "<img src=\"data:image/png;base64,//evil/AAA\">", "<img src=\"/a/b.png\">", "a < b //evil/s/",
             "<iframe srcdoc=\"&lt;p&gt;//evil/s/a.png&lt;/p&gt;\"></iframe>",
             "<svg><animate values=\"0;1\" from=\"0\" to=\"1\"/></svg>" }) {
        if (!servers(html).isEmpty())
            std::printf("  for %s\n", html);
        CHECK(servers(html).isEmpty());
    }
    // A document on a share may use that share.
    CHECK(servers("<img src=\"//NAS/s/a.png\"><img src=\"//evil/a.png\">", QStringLiteral("//nas/docs/a.md")) == evil);
}

// Runs before every export, on text that may come from anyone.
void testManyEscapes()
{
    const QString own = QStringLiteral("C:/docs/a.md");
    const QString many = QStringLiteral("\\61 ").repeated(200000);
    QElapsedTimer timer;
    timer.start();
    CHECK(LinkNavigation::resourceServers(QStringLiteral("<p style=\"") + many + QStringLiteral("\">"), own).isEmpty());
    CHECK(LinkNavigation::resourceServers(QStringLiteral("<style>") + many
              + QStringLiteral(" x{background:url(\\2f\\2fhost/a.png)}</style>"), own) == QStringList { QStringLiteral("host") });
    CHECK(LinkNavigation::resourceServers(QStringLiteral("<style>x{background:url(\\5c\\5chost/a.png)}</style>"), own)
          == QStringList { QStringLiteral("host") });
    CHECK(LinkNavigation::resourceServers(QStringLiteral("<a/srcdoc=").repeated(100000), own).isEmpty());
    CHECK(timer.elapsed() < 2000);
}

void testFragments()
{
    const QString text = QStringLiteral(
        "# Intro\n\n## What's new?\n\n```\n# not a heading\n```\n\n## Intro\n\n"
        "## 1. Liên kết & tới\n\n<a id=\"spot\"></a>\n\n> ## Quoted\n");
    CHECK(MarkdownToc::lineForFragment(text, QStringLiteral("intro")) == 1);
    CHECK(MarkdownToc::lineForFragment(text, QStringLiteral("Intro")) == 1);
    CHECK(MarkdownToc::lineForFragment(text, QStringLiteral("intro-1")) == 9);
    CHECK(MarkdownToc::lineForFragment(text, QStringLiteral("what-s-new")) == 3);
    CHECK(MarkdownToc::lineForFragment(text, QStringLiteral("whats-new")) == 3);
    CHECK(MarkdownToc::lineForFragment(text, QStringLiteral("1-liên-kết-tới")) == 11);
    CHECK(MarkdownToc::lineForFragment(text, QStringLiteral("1-liên-kết--tới")) == 11);
    CHECK(MarkdownToc::lineForFragment(text, QStringLiteral("spot")) == 13);
    CHECK(MarkdownToc::lineForFragment(text, QStringLiteral("quoted")) == 15);
    CHECK(MarkdownToc::lineForFragment(text, QStringLiteral("not-a-heading")) == 0);
    CHECK(MarkdownToc::lineForFragment(text, QString()) == 0);
}
} // namespace

int main()
{
    testLocalPaths();
    testDecoding();
    testFileUrlsAndNetwork();
    testUnsafePaths();
    testSchemes();
    testAnchorsAndUnsaved();
    testDescribe();
    testProbe();
    testNetworkConfirmation();
    testPdfPages();
    testFileActions();
    testResourceServers();
    testManyEscapes();
    testFragments();
    std::printf("LinkNavigationTest: %d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
