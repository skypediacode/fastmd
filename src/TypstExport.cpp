#include "TypstExport.h"

#include "AppIdentity.h"
#include "AppShutdown.h"
#include "ConverterProcess.h"
#include "ExportManager.h"
#include "TypstDiagrams.h"

#include <QBuffer>
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDeadlineTimer>
#include <QDir>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QImageReader>
#include <QLoggingCategory>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QObject>
#include <QProcess>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSet>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTimer>
#include <QUrl>
#include <QXmlStreamReader>

#include <memory>

// Stage timings: QT_LOGGING_RULES="fastmd.typst.debug=true".
Q_LOGGING_CATEGORY(lcTypst, "fastmd.typst", QtWarningMsg)

namespace {

constexpr double kPointsPerMm = 72.0 / 25.4;

QString number(double value)
{
    return QString::number(value, 'f', 2);
}

// A Typst array; one element needs a trailing comma, or it is just parentheses.
QString array(const QStringList& elements)
{
    if (elements.size() == 1)
        return QLatin1Char('(') + elements.first() + QStringLiteral(",)");
    return QLatin1Char('(') + elements.join(QStringLiteral(", ")) + QLatin1Char(')');
}

QString stringArray(const QStringList& items)
{
    QStringList literals;
    literals.reserve(items.size());
    for (const QString& item : items)
        literals << TypstExport::stringLiteral(item);
    return array(literals);
}

bool hasText(const QString (&cells)[HeaderFooterOptions::SlotCount])
{
    for (const QString& cell : cells) {
        if (!cell.trimmed().isEmpty())
            return true;
    }
    return false;
}

QString band(bool enabled, const QString (&cells)[HeaderFooterOptions::SlotCount],
             const HeaderFooterContext& context)
{
    if (!enabled || !hasText(cells))
        return QStringLiteral("none");
    return QStringLiteral("(left: %1, center: %2, right: %3)")
        .arg(TypstExport::slotParts(cells[HeaderFooterOptions::Left], context),
             TypstExport::slotParts(cells[HeaderFooterOptions::Center], context),
             TypstExport::slotParts(cells[HeaderFooterOptions::Right], context));
}

// End (one past the closing parenthesis) of the call whose "(" is at `open`.
qsizetype callEnd(const QString& text, qsizetype open)
{
    int depth = 0;
    bool inString = false;
    for (qsizetype i = open; i < text.size(); ++i) {
        const QChar c = text.at(i);
        if (inString) {
            if (c == u'\\')
                ++i;
            else if (c == u'"')
                inString = false;
            continue;
        }
        if (c == u'"') {
            inString = true;
        } else if (c == u'(' || c == u'[' || c == u'{') {
            ++depth;
        } else if (c == u')' || c == u']' || c == u'}') {
            if (--depth == 0)
                return i + 1;
        }
    }
    return -1;
}

bool isRemote(const QString& source)
{
    if (source.startsWith(QStringLiteral("//")))
        return true;
    const QUrl url(source);
    return url.scheme().size() > 1 && url.scheme() != QStringLiteral("file");
}

constexpr qsizetype kImageBytes = 8 * 1024 * 1024;
constexpr qsizetype kAssetBytes = 64 * 1024 * 1024;

bool cancelled(const std::atomic_bool* cancel)
{
    return AppShutdown::started() || (cancel && cancel->load());
}

bool isWebImageUrl(const QUrl& url)
{
    return url.isValid() && !url.host().isEmpty() && url.userInfo().isEmpty()
        && (url.scheme() == QStringLiteral("http") || url.scheme() == QStringLiteral("https"));
}

class RemoteImages
{
public:
    QByteArray fetch(QUrl url, const std::atomic_bool* cancel)
    {
        if (!isWebImageUrl(url) || m_requests >= 64 || m_remaining <= 0 || cancelled(cancel))
            return {};
        if (!m_network) {
            m_network = std::make_unique<QNetworkAccessManager>();
            m_deadline = QDeadlineTimer(30000);
        }
        QDeadlineTimer imageDeadline(10000);
        for (int redirects = 0; redirects <= 5; ++redirects) {
            const qint64 remainingMs = qMin(m_deadline.remainingTime(), imageDeadline.remainingTime());
            if (remainingMs <= 0 || m_requests >= 64 || m_remaining <= 0 || cancelled(cancel))
                break;
            ++m_requests;
            QNetworkRequest request(url);
            request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
            request.setAttribute(QNetworkRequest::CookieLoadControlAttribute, QNetworkRequest::Manual);
            request.setAttribute(QNetworkRequest::CookieSaveControlAttribute, QNetworkRequest::Manual);
            request.setAttribute(QNetworkRequest::AuthenticationReuseAttribute, QNetworkRequest::Manual);
            request.setRawHeader("Accept", "image/*");
            request.setTransferTimeout(int(remainingMs));
            std::unique_ptr<QNetworkReply> reply(m_network->get(request));
            reply->setReadBufferSize(64 * 1024);
            QByteArray bytes;
            const qsizetype limit = qMin(kImageBytes, m_remaining);
            QEventLoop loop;
            QTimer deadline;
            deadline.setSingleShot(true);
            QTimer cancellation;
            const auto drain = [&] {
                if (reply->error() != QNetworkReply::NoError)
                    return;
                bytes += reply->read(limit - bytes.size() + 1);
                if (bytes.size() > limit)
                    reply->abort();
            };
            QObject::connect(reply.get(), &QNetworkReply::readyRead, &loop, drain);
            QObject::connect(reply.get(), &QNetworkReply::metaDataChanged, &loop, [&] {
                if (reply->header(QNetworkRequest::ContentLengthHeader).toLongLong() > limit)
                    reply->abort();
            });
            QObject::connect(reply.get(), &QNetworkReply::finished, &loop, &QEventLoop::quit);
            QObject::connect(&deadline, &QTimer::timeout, reply.get(), &QNetworkReply::abort);
            QObject::connect(&cancellation, &QTimer::timeout, &loop, [&] {
                if (cancelled(cancel))
                    reply->abort();
            });
            if (!reply->isFinished()) {
                deadline.start(int(remainingMs));
                cancellation.start(100);
                loop.exec();
            }
            // Drain any final bytes without aborting an already finished reply.
            if (reply->error() == QNetworkReply::NoError)
                bytes += reply->read(limit - bytes.size() + 1);
            m_remaining -= bytes.size();
            if (reply->error() != QNetworkReply::NoError || bytes.size() > limit || cancelled(cancel))
                break;
            const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
            if (status >= 200 && status < 300)
                return bytes;
            const QUrl target = reply->attribute(QNetworkRequest::RedirectionTargetAttribute).toUrl();
            const QUrl next = url.resolved(target);
            if (target.isEmpty() || !isWebImageUrl(next)
                || (url.scheme() == QStringLiteral("https") && next.scheme() != url.scheme()))
                break;
            url = next;
        }
        return {};
    }

private:
    std::unique_ptr<QNetworkAccessManager> m_network;
    QDeadlineTimer m_deadline;
    qsizetype m_remaining = kAssetBytes;
    int m_requests = 0;
};

QString imageExtension(QByteArray& bytes)
{
    QBuffer buffer(&bytes);
    if (!buffer.open(QIODevice::ReadOnly))
        return {};
    QImageReader reader(&buffer);
    reader.setDecideFormatFromContent(true);
    const QByteArray format = reader.format();
    if (format == "svg" || format.isEmpty()) {
        // Both Qt and Typst can resolve file-backed SVG image references.
        // Validate the XML before handing downloaded or embedded SVG to either.
        QXmlStreamReader xml(bytes);
        bool svg = false;
        while (!xml.atEnd()) {
            xml.readNext();
            if (xml.isDTD())
                return {};
            if (!xml.isStartElement())
                continue;
            if (!svg) {
                if (xml.name() != u"svg" || xml.namespaceUri() != u"http://www.w3.org/2000/svg")
                    return {};
                svg = true;
            }
            for (const QXmlStreamAttribute& attr : xml.attributes()) {
                if (attr.name() != u"href")
                    continue;
                const QStringView href = attr.value().trimmed();
                if (!href.isEmpty() && !href.startsWith(u'#'))
                    return {};
            }
        }
        return svg && !xml.hasError() ? QStringLiteral("svg") : QString();
    }
    if (format == "svgz")
        return {};
    const QSize size = reader.size();
    if (size.isEmpty() || qint64(size.width()) * size.height() > 16 * 1024 * 1024)
        return {};
    // Verify the first frame before handing untrusted bytes to Typst.
    const QImage image = reader.read();
    if (image.isNull())
        return {};
    if (format == "png" || format == "jpeg" || format == "gif" || format == "webp")
        return format == "jpeg" ? QStringLiteral("jpg") : QString::fromLatin1(format);
    QByteArray png;
    QBuffer output(&png);
    if (!output.open(QIODevice::WriteOnly) || !image.save(&output, "PNG") || png.size() > kImageBytes)
        return {};
    bytes = std::move(png);
    return QStringLiteral("png");
}

// The local file an image source names, or empty.
QString resolveLocal(const QString& source, const QString& documentDir)
{
    const auto existing = [&documentDir](const QString& path) -> QString {
        if (path.isEmpty())
            return {};
        const QFileInfo info(QDir::isAbsolutePath(path) || documentDir.isEmpty()
                                 ? path : QDir(documentDir).filePath(path));
        if (!info.isAbsolute() || !info.isFile())
            return {};
        return QDir::cleanPath(info.absoluteFilePath());
    };
    if (source.startsWith(QStringLiteral("file:"), Qt::CaseInsensitive))
        return existing(QUrl(source).toLocalFile());
    const auto lookup = [&existing](const QString& path) {
        QString found = existing(path);
        if (found.isEmpty() && path.contains(u'%'))
            found = existing(QUrl::fromPercentEncoding(path.toUtf8()));
        return found;
    };
    QString found = lookup(source);
    if (found.isEmpty()) {
        static const QRegularExpression suffixRe(QStringLiteral("[?#]"));
        const qsizetype suffix = source.indexOf(suffixRe);
        if (suffix > 0)
            found = lookup(source.left(suffix));
    }
    return found;
}

QString placeholder(const QString& label)
{
    return QStringLiteral("text(fill: luma(40%), %1)").arg(TypstExport::stringLiteral(label));
}

QString uniqueAssetName(const QString& source, QSet<QString>& taken)
{
    const QFileInfo info(source);
    QString name = info.fileName();
    for (int n = 2; taken.contains(name.toCaseFolded()); ++n) {
        name = info.completeBaseName() + QLatin1Char('-') + QString::number(n)
             + (info.suffix().isEmpty() ? QString() : QLatin1Char('.') + info.suffix());
    }
    taken.insert(name.toCaseFolded());
    return name;
}

// The converter reports on several lines, formula by formula; a long document
// would fill the message with them. One line per kind of problem instead.
QStringList converterProblems(const QString& log)
{
    static const QString formula = QStringLiteral("fastmd: formula shown as source: ");
    static const QString link = QStringLiteral("fastmd: kept the text of an internal link with no matching heading: ");
    static const QRegularExpression position(QStringLiteral(R"( at \S.*document\.md line \d+ column \d+$)"));
    QStringList formulas, links, others;
    bool skipping = false;
    for (const QString& raw : log.split(QLatin1Char('\n'), Qt::SkipEmptyParts)) {
        const QString line = raw.trimmed();
        if (line.startsWith(formula)) {
            formulas << line.mid(formula.size());
            skipping = false;
        } else if (line.startsWith(link)) {
            links << line.mid(link.size());
            skipping = false;
        } else if (line.startsWith(QStringLiteral("[WARNING] Could not convert TeX math"))
                   || line.startsWith(QStringLiteral("[WARNING] Duplicate link reference"))) {
            skipping = true; // and the indented details below it
        } else if (!skipping || !raw.at(0).isSpace()) {
            skipping = false;
            others << QString(line).remove(position); // a line of the temporary copy
        }
    }
    constexpr int shown = 5;
    const auto listed = [](QStringList items) {
        items.removeDuplicates();
        const qsizetype more = items.size() - shown;
        QString text = items.mid(0, shown).join(QStringLiteral(", "));
        if (more > 0)
            text += QObject::tr(" and %1 more").arg(more);
        return text;
    };
    QStringList out;
    if (!formulas.isEmpty())
        out << QObject::tr("Formulas shown as their source: %1").arg(listed(formulas));
    if (!links.isEmpty())
        out << QObject::tr("Internal links with no matching heading: %1").arg(listed(links));
    others.removeDuplicates();
    out += others.mid(0, shown);
    if (others.size() > shown)
        out << QObject::tr("%1 more converter messages").arg(others.size() - shown);
    return out;
}

bool movePath(const QString& from, const QString& to)
{
    return QFileInfo(from).isDir() ? QDir().rename(from, to) : QFile::rename(from, to);
}

} // namespace

namespace TypstExport {

QString stringLiteral(const QString& text)
{
    QString out;
    out.reserve(text.size() + 2);
    out += u'"';
    for (const QChar ch : text) {
        const char16_t c = ch.unicode();
        if (c == u'\\')
            out += QStringLiteral("\\\\");
        else if (c == u'"')
            out += QStringLiteral("\\\"");
        else if (c == u'\n')
            out += QStringLiteral("\\n");
        else if (c == u'\r')
            out += QStringLiteral("\\r");
        else if (c == u'\t')
            out += QStringLiteral("\\t");
        else if (c < 0x20 || c == 0x7F)
            out += QStringLiteral("\\u{%1}").arg(int(c), 0, 16);
        else
            out += ch;
    }
    out += u'"';
    return out;
}

QString unescapeString(QStringView literal)
{
    QString out;
    out.reserve(literal.size());
    for (qsizetype i = 0; i < literal.size(); ++i) {
        const QChar ch = literal.at(i);
        if (ch != u'\\' || i + 1 >= literal.size()) {
            out += ch;
            continue;
        }
        const QChar next = literal.at(++i);
        if (next == u'n') {
            out += u'\n';
        } else if (next == u't') {
            out += u'\t';
        } else if (next == u'r') {
            out += u'\r';
        } else if (next == u'u' && i + 1 < literal.size() && literal.at(i + 1) == u'{') {
            const qsizetype close = literal.indexOf(u'}', i + 2);
            bool ok = false;
            const uint code = close > 0 ? literal.mid(i + 2, close - i - 2).toUInt(&ok, 16) : 0;
            if (ok) {
                const char32_t c = code;
                out += QString::fromUcs4(&c, 1);
                i = close;
            } else {
                out += next;
            }
        } else {
            out += next;
        }
    }
    return out;
}

QString slotParts(const QString& slotTemplate, const HeaderFooterContext& context)
{
    QStringList parts;
    for (const HeaderFooter::Segment& segment : HeaderFooter::segments(slotTemplate, context)) {
        switch (segment.kind) {
        case HeaderFooter::Segment::Text:
            parts << stringLiteral(segment.text);
            break;
        case HeaderFooter::Segment::Page:
            parts << QStringLiteral("(counter: \"page\")");
            break;
        case HeaderFooter::Segment::Pages:
            parts << QStringLiteral("(counter: \"pages\")");
            break;
        }
    }
    return array(parts);
}

QString settingsBlock(const Settings& s)
{
    static const QRegularExpression langRe(QStringLiteral("^[a-z]{2,3}$"));
    const QString lang = langRe.match(s.lang).hasMatch() ? s.lang : QStringLiteral("en");
    const QMarginsF& m = s.marginsMm;
    QString out;
    out += QStringLiteral("// Written by FastMD from Page Setup, Header & Footer and the document.\n");
    out += QStringLiteral("#let fastmd-settings = (\n");
    out += QStringLiteral("  interface: %1,\n").arg(TemplateInterface);
    out += QStringLiteral("  page: (\n");
    out += QStringLiteral("    width: %1mm,\n").arg(number(s.pageSizeMm.width()));
    out += QStringLiteral("    height: %1mm,\n").arg(number(s.pageSizeMm.height()));
    out += QStringLiteral("    landscape: %1,\n").arg(s.landscape ? QStringLiteral("true") : QStringLiteral("false"));
    out += QStringLiteral("    margin: (left: %1mm, top: %2mm, right: %3mm, bottom: %4mm),\n")
               .arg(number(m.left()), number(m.top()), number(m.right()), number(m.bottom()));
    out += QStringLiteral("  ),\n");
    out += QStringLiteral("  header: %1,\n").arg(band(s.headerFooter.headerEnabled, s.headerFooter.header, s.context));
    out += QStringLiteral("  footer: %1,\n").arg(band(s.headerFooter.footerEnabled, s.headerFooter.footer, s.context));
    out += QStringLiteral("  document: (\n");
    out += QStringLiteral("    title: %1,\n").arg(s.title.trimmed().isEmpty() ? QStringLiteral("none")
                                                                              : stringLiteral(s.title.trimmed()));
    out += QStringLiteral("    author: %1,\n").arg(stringArray(s.authors));
    out += QStringLiteral("    keywords: %1,\n").arg(stringArray(s.keywords));
    out += QStringLiteral("    lang: %1,\n").arg(stringLiteral(lang));
    out += QStringLiteral("  ),\n");
    out += QStringLiteral("  fonts: %1,\n").arg(fontsEntry(s.fontProfile, s.fontCompatibility));
    out += QStringLiteral("  missing-fonts: %1,\n").arg(stringArray(s.missingFonts));
    out += QStringLiteral(")\n");
    return out;
}

QString fontsEntry(TypstFonts::Profile profile, bool compatibility)
{
    const TypstFonts::Families f = TypstFonts::families(profile, compatibility);
    if (f.serif.isEmpty())
        return QStringLiteral("none");
    const TypstFonts::Families fallback = TypstFonts::embeddedFallback();
    const auto role = [](const QStringList& candidates) {
        QStringList unique;
        for (const QString& family : candidates) {
            if (!unique.contains(family))
                unique << family;
        }
        return stringArray(unique);
    };
    // Text faces lack many symbols (arrows, relations, ∀ ∈ √ ∞): the profile's
    // math font, drawn by the same designers, supplies them before Typst's.
    const QString style = f.sansBody ? QStringLiteral("\"sans\"") : QStringLiteral("\"serif\"");
    QString out;
    out += QStringLiteral("(\n");
    out += QStringLiteral("    profile: %1,\n").arg(stringLiteral(TypstFonts::key(profile)));
    out += QStringLiteral("    serif: %1,\n").arg(role({ f.serif, f.math, fallback.serif }));
    out += QStringLiteral("    sans: %1,\n").arg(role({ f.sans, f.math, fallback.sans }));
    out += QStringLiteral("    mono: %1,\n").arg(role({ f.mono, fallback.mono }));
    out += QStringLiteral("    math: %1,\n").arg(role({ f.math, fallback.math }));
    out += QStringLiteral("    body: %1,\n").arg(style);
    out += QStringLiteral("    heading: %1,\n").arg(style);
    out += QStringLiteral("  )");
    return out;
}

QString documentLanguage(const QString& markdown)
{
    const ExportManager::FrontMatter frontMatter = ExportManager::findYamlFrontMatter(markdown);
    if (frontMatter.block.contains(QStringLiteral("lang"))) {
        static const QRegularExpression langRe(
            QStringLiteral(R"(^lang\s*:\s*["']?([A-Za-z]{2,3})\b)"),
            QRegularExpression::MultilineOption);
        const QRegularExpressionMatch match = langRe.match(frontMatter.block);
        if (match.hasMatch())
            return match.captured(1).toLower();
    }
    // Letters only Vietnamese uses: ă đ ơ ư and the stacked-diacritic block.
    int vietnamese = 0;
    const QStringView body = QStringView(markdown).mid(frontMatter.bodyOffset);
    for (const QChar ch : body) {
        const char16_t c = ch.toLower().unicode();
        if ((c >= 0x1EA0 && c <= 0x1EF9) || c == 0x0103 || c == 0x0111 || c == 0x01A1 || c == 0x01B0) {
            if (++vietnamese >= 3)
                return QStringLiteral("vi");
        }
    }
    return QStringLiteral("en");
}

QStringList optionalTemplateFonts()
{
    return { QStringLiteral("STIX Two Text"), QStringLiteral("Times New Roman"),
             QStringLiteral("SourceSans3VF"), QStringLiteral("Segoe UI"), QStringLiteral("Arial"),
             QStringLiteral("Consolas"), QStringLiteral("Courier New"), QStringLiteral("STIX Two Math") };
}

OutputPaths outputPaths(const QString& pdfPath)
{
    const QFileInfo info(pdfPath);
    const QString dir = info.absolutePath();
    const QString base = info.completeBaseName();
    OutputPaths paths;
    paths.pdf = QDir::cleanPath(info.absoluteFilePath());
    paths.typ = dir + QLatin1Char('/') + base + QStringLiteral(".typ");
    paths.assetsName = base + QStringLiteral(".assets");
    paths.assetsDir = dir + QLatin1Char('/') + paths.assetsName;
    return paths;
}

ImageRewrite rewriteImages(const QString& body, const QString& documentDir,
                           const QString& outputDir, const QString& assetsName,
                           const QString& temporaryDir, const std::atomic_bool* cancel)
{
    ImageRewrite result;
    if (!body.contains(QStringLiteral("image("))) {
        result.publishBody = body;
        result.compileBody = body;
        return result;
    }
    static const QRegularExpression imageRe(QStringLiteral(
        R"re((?<![\\`])(?<ticks>`+)(?!`)[\s\S]*?(?<!`)\k<ticks>(?!`)(*SKIP)(*F)|)re"
        R"re((?<=[#(])image\(\s*"(?<path>[^"\\]*+(?:\\.[^"\\]*+)*+)")re"));
    const QString remotePrefix = QStringLiteral("fastmd-remote:");
    const QDir output(outputDir);
    QHash<QString, QString> assetBySource;
    QSet<QString> taken;
    RemoteImages downloads;
    qsizetype generatedBytesLeft = kAssetBytes;
    const auto storeGenerated = [&](const QString& key, const QString& baseName, QByteArray bytes) {
        QString name;
        if (!bytes.isEmpty() && bytes.size() <= kImageBytes) {
            const QString type = imageExtension(bytes);
            if (!type.isEmpty() && bytes.size() <= generatedBytesLeft) {
                name = uniqueAssetName(baseName + u'.' + type, taken);
                generatedBytesLeft -= bytes.size();
                result.generated.append({ name, std::move(bytes) });
            }
        }
        assetBySource.insert(key, name);
        return name;
    };
    qsizetype last = 0;
    QRegularExpressionMatchIterator it = imageRe.globalMatch(body);
    while (it.hasNext()) {
        if (cancelled(cancel))
            return {};
        const QRegularExpressionMatch match = it.next();
        const qsizetype callStart = match.capturedStart();      // "image("
        const qsizetype quoteStart = match.capturedStart(u"path") - 1; // the path's opening quote
        const qsizetype quoteEnd = match.capturedEnd();          // past its closing quote
        if (callStart < last)
            continue;
        QString source = unescapeString(match.capturedView(u"path"));
        const bool download = source.startsWith(remotePrefix);
        if (download)
            source.remove(0, remotePrefix.size());
        const auto append = [&result](const QString& text) {
            result.publishBody += text;
            result.compileBody += text;
        };

        const bool embedded = source.startsWith(QStringLiteral("data:"), Qt::CaseInsensitive);
        if (embedded || download) {
            QUrl url;
            QByteArray bytes;
            QString key;
            if (download) {
                url = QUrl(source.startsWith(QStringLiteral("//")) ? QStringLiteral("https:") + source : source);
                url.setFragment(QString());
                key = url.toString(QUrl::FullyEncoded);
            } else if (source.size() <= kImageBytes * 3 + 128) {
                static const QRegularExpression dataRe(
                    QStringLiteral(R"(^data:image/[A-Za-z0-9.+-]+(?:;charset=[A-Za-z0-9_-]+)?(;base64)?,)"),
                    QRegularExpression::CaseInsensitiveOption);
                const QRegularExpressionMatch data = dataRe.match(source);
                if (data.hasMatch()) {
                    const auto payload = QStringView(source).mid(data.capturedEnd());
                    if (data.hasCaptured(1)) {
                        if (payload.size() <= (kImageBytes + 2) / 3 * 4)
                            bytes = QByteArray::fromBase64(payload.toLatin1(), QByteArray::AbortOnBase64DecodingErrors);
                    } else {
                        bytes = QByteArray::fromPercentEncoding(payload.toUtf8());
                    }
                    if (!bytes.isEmpty() && bytes.size() <= kImageBytes)
                        key = QStringLiteral("data:") + QString::fromLatin1(
                            QCryptographicHash::hash(bytes, QCryptographicHash::Sha256).toHex());
                }
            }
            QString name = assetBySource.value(key);
            if (!key.isEmpty() && !assetBySource.contains(key)) {
                if (download)
                    bytes = downloads.fetch(url, cancel);
                if (cancelled(cancel))
                    return {};
                name = storeGenerated(key, QStringLiteral("image"), std::move(bytes));
            }
            if (!name.isEmpty()) {
                const QString path = assetsName + QLatin1Char('/') + name;
                append(body.mid(last, quoteStart - last) + stringLiteral(path));
                last = quoteEnd;
                continue;
            }
        }

        const bool remote = !embedded && (download || isRemote(source));
        QString local = remote || embedded
            ? QString() : resolveLocal(source, documentDir);
        bool conversionFailed = false;
        if (!local.isEmpty()) {
            static const QSet<QString> transcode { QStringLiteral("bmp"), QStringLiteral("dib"),
                QStringLiteral("ico"), QStringLiteral("tif"), QStringLiteral("tiff"), QStringLiteral("avif") };
            if (transcode.contains(QFileInfo(local).suffix().toLower())) {
                const QString key = local.toCaseFolded();
                QString name = assetBySource.value(key);
                if (!assetBySource.contains(key)) {
                    QFile file(local);
                    QByteArray bytes;
                    if (file.size() <= kImageBytes && file.open(QIODevice::ReadOnly))
                        bytes = file.read(kImageBytes + 1);
                    name = storeGenerated(key, QFileInfo(local).completeBaseName(), std::move(bytes));
                }
                if (!name.isEmpty()) {
                    append(body.mid(last, quoteStart - last) + stringLiteral(assetsName + u'/' + name));
                    last = quoteEnd;
                    continue;
                }
                local.clear();
                conversionFailed = true;
            }
        }
        if (local.isEmpty()) {
            const qsizetype end = callEnd(body, callStart + 5);
            if (end < 0) {
                append(body.mid(last, quoteEnd - last));
                last = quoteEnd;
                continue;
            }
            QString replacement;
            if (remote) {
                const QUrl address(source.startsWith(QStringLiteral("//"))
                                       ? QStringLiteral("https:") + source : source);
                const QString label = address.isValid() ? address.toString(QUrl::RemoveUserInfo)
                                                         : QObject::tr("invalid address");
                result.warnings << QObject::tr("Remote image could not be loaded: %1").arg(label);
                replacement = placeholder(QObject::tr("[Image: %1]").arg(label));
                if (isWebImageUrl(address))
                    replacement = QStringLiteral("link(%1, %2)").arg(stringLiteral(address.toString()), replacement);
            } else if (embedded) {
                result.warnings << QObject::tr("An embedded image could not be decoded and was left out.");
                replacement = placeholder(QObject::tr("[Embedded image]"));
            } else if (conversionFailed) {
                result.warnings << QObject::tr("Image could not be converted: %1").arg(source);
                replacement = placeholder(QObject::tr("[Image: %1]").arg(source));
            } else {
                result.warnings << QObject::tr("Image not found: %1").arg(source);
                replacement = placeholder(QObject::tr("[Image not found: %1]").arg(source));
            }
            append(body.mid(last, callStart - last) + replacement);
            last = end;
            continue;
        }

        QString publishPath;
        QString compilePath;
        const QString relative = output.relativeFilePath(local);
        const bool temporary = !temporaryDir.isEmpty()
            && local.startsWith(QDir::cleanPath(temporaryDir) + QLatin1Char('/'), Qt::CaseInsensitive);
        if (!temporary && !relative.startsWith(assetsName + QLatin1Char('/'), Qt::CaseInsensitive)
            && !QDir::isAbsolutePath(relative) && !relative.startsWith(QStringLiteral("../"))
            && relative != QStringLiteral("..")) {
            publishPath = relative;
            compilePath = QStringLiteral("../") + relative;
        } else {
            const QString key = local.toCaseFolded();
            QString name = assetBySource.value(key);
            if (name.isEmpty()) {
                name = uniqueAssetName(local, taken);
                assetBySource.insert(key, name);
                result.copies.append({ local, name });
            }
            publishPath = assetsName + QLatin1Char('/') + name;
            compilePath = publishPath;
        }
        append(body.mid(last, quoteStart - last));
        result.publishBody += stringLiteral(publishPath);
        result.compileBody += stringLiteral(compilePath);
        last = quoteEnd;
    }
    result.publishBody += body.mid(last);
    result.compileBody += body.mid(last);
    return result;
}

QString assemble(const QString& settings, const QString& templateText, const QString& body)
{
    QString out;
    out.reserve(settings.size() + templateText.size() + body.size() + 128);
    out += settings;
    out += QLatin1Char('\n');
    out += templateText;
    if (!templateText.endsWith(QLatin1Char('\n')))
        out += QLatin1Char('\n');
    out += QStringLiteral("\n#show: fastmd-template.with(fastmd-settings)\n\n");
    out += body;
    if (!body.endsWith(QLatin1Char('\n')))
        out += QLatin1Char('\n');
    return out;
}

bool importsPackages(const QString& text)
{
    if (!text.contains(QLatin1Char('@')))
        return false;
    static const QRegularExpression packageRe(QStringLiteral(R"(#import\s+"@(?!local/))"));
    return packageRe.match(text).hasMatch();
}

QString builtInTemplatePath()
{
    return QCoreApplication::applicationDirPath() + QStringLiteral("/typst/fastmd-template.typ");
}

QString userTemplatePath()
{
    return AppIdentity::writableLocation(QStandardPaths::AppDataLocation)
        + QStringLiteral("/typst/template.typ");
}

bool isBuiltInTemplateText(const QByteArray& text, const QByteArray& currentBuiltIn)
{
    // SHA-256 of earlier built-in templates (CR removed), newest first. Add
    // the outgoing version here whenever fastmd-template.typ changes, so an
    // unedited copy of it is not mistaken for a custom template.
    static const char* const earlier[] = {
        "f5630583928bf95d49f4bc207428ec07b3024becd5e64eda02f38b283f7d7081",
        "b6c04fce10c0914b564b696d578df2e33ab2b778050208b32378922323b1cf12",
        "4c53074306ba56e5d2f29e829da236baba0718dadc89f8b865e7110f7c360767",
        "dcf043f55fd0f44be5976b0ec383794ffba392ef4778608bbdb2f8ceecc8a786",
        "0cafe76963b6836082c7c8719e1c0214ccdd0cc7f3fac24fbc5868faeca1a439",
        "3d0b308a90a8945d88fd697df1f39913da786a81e41cfc2cb3c846a88a3ec52c",
        "0bee8886247fbe67888cb576df31544d9d7decac801a5c9fa0cb467a26b9c3b5",
        "0a2ec61d1f972b33d1e0a5ccec745ad374321a98d50a1d129b25a2b72afc8298",
        "1d2a1bb362df809d893a5258acc36353dddcdc533d923f50148384e6bb323111",
        "b76d0c9995181b8acf1c2cf9f80afc291173c290cd0577112783c12e2b840920",
    };
    QByteArray normalized = text;
    normalized.replace('\r', QByteArray());
    QByteArray current = currentBuiltIn;
    current.replace('\r', QByteArray());
    if (!current.isEmpty() && normalized == current)
        return true;
    const QByteArray hash = QCryptographicHash::hash(normalized, QCryptographicHash::Sha256).toHex();
    for (const char* known : earlier) {
        if (hash == known)
            return true;
    }
    return false;
}

bool isCustomTemplate(const QString& userPath, const QString& builtInPath)
{
    QFile user(userPath);
    if (!user.open(QIODevice::ReadOnly))
        return false;
    QFile builtIn(builtInPath);
    const QByteArray builtInText = builtIn.open(QIODevice::ReadOnly) ? builtIn.readAll() : QByteArray();
    return !isBuiltInTemplateText(user.readAll(), builtInText);
}

QString templatePath()
{
    const QString user = userTemplatePath();
    const QString builtIn = builtInTemplatePath();
    return isCustomTemplate(user, builtIn) ? user : builtIn;
}

QString luaFilterPath()
{
    const QString path = QCoreApplication::applicationDirPath() + QStringLiteral("/typst/fastmd-typst.lua");
    return QFileInfo::exists(path) ? path : QString();
}

bool ensureUserTemplate(const QString& userPath, const QString& builtInPath, QString* error)
{
    if (QFileInfo::exists(userPath)) {
        QFile user(userPath);
        QFile builtIn(builtInPath);
        if (!user.open(QIODevice::ReadOnly) || !builtIn.open(QIODevice::ReadOnly))
            return true;
        const QByteArray userText = user.readAll();
        const QByteArray builtInText = builtIn.readAll();
        user.close();
        QByteArray normalizedUser = userText;
        normalizedUser.replace('\r', QByteArray());
        QByteArray normalizedBuiltIn = builtInText;
        normalizedBuiltIn.replace('\r', QByteArray());
        if (normalizedUser == normalizedBuiltIn || !isBuiltInTemplateText(userText, builtInText))
            return true;
        // An unedited copy of an earlier built-in template: nothing of the
        // user's is lost by bringing it up to date before it is edited.
        QSaveFile file(userPath);
        if (!file.open(QIODevice::WriteOnly) || file.write(builtInText) != builtInText.size() || !file.commit()) {
            if (error)
                *error = QObject::tr("Could not write %1.").arg(QDir::toNativeSeparators(userPath));
            return false;
        }
        return true;
    }
    if (!QFileInfo::exists(builtInPath)) {
        if (error)
            *error = QObject::tr("FastMD's built-in Typst template is missing. Repair or reinstall FastMD.");
        return false;
    }
    if (!QDir().mkpath(QFileInfo(userPath).absolutePath()) || !QFile::copy(builtInPath, userPath)) {
        if (error)
            *error = QObject::tr("Could not create %1.").arg(QDir::toNativeSeparators(userPath));
        return false;
    }
    // Installed files are read-only in an MSIX package; the copy must not be.
    QFile::setPermissions(userPath, QFile::permissions(userPath) | QFileDevice::WriteOwner | QFileDevice::WriteUser);
    return true;
}

bool restoreUserTemplate(const QString& userPath, const QString& builtInPath, QString* error)
{
    QFile builtIn(builtInPath);
    if (!builtIn.open(QIODevice::ReadOnly)) {
        if (error)
            *error = QObject::tr("FastMD's built-in Typst template is missing. Repair or reinstall FastMD.");
        return false;
    }
    const QByteArray bytes = builtIn.readAll();
    if (QFileInfo::exists(userPath)) {
        const QString backup = userPath + QStringLiteral(".bak");
        QFile::remove(backup);
        if (!QFile::copy(userPath, backup)) {
            if (error)
                *error = QObject::tr("Could not keep a copy of the current template as %1.")
                             .arg(QDir::toNativeSeparators(backup));
            return false;
        }
    }
    QSaveFile file(userPath);
    if (!QDir().mkpath(QFileInfo(userPath).absolutePath()) || !file.open(QIODevice::WriteOnly)
        || file.write(bytes) != bytes.size() || !file.commit()) {
        if (error)
            *error = QObject::tr("Could not write %1.").arg(QDir::toNativeSeparators(userPath));
        return false;
    }
    return true;
}

bool publish(const QList<QPair<QString, QString>>& moves, const QString& backupDir, QString* error)
{
    QList<QPair<QString, QString>> backedUp; // destination -> backup
    QList<QPair<QString, QString>> placed;   // source -> destination
    const auto rollback = [&] {
        for (auto it = placed.crbegin(); it != placed.crend(); ++it)
            movePath(it->second, it->first);
        for (auto it = backedUp.crbegin(); it != backedUp.crend(); ++it)
            movePath(it->second, it->first);
    };
    if (!QDir().mkpath(backupDir)) {
        if (error)
            *error = QObject::tr("Could not write to the destination folder.");
        return false;
    }
    for (const auto& [source, destination] : moves) {
        if (QFileInfo::exists(destination)) {
            const QString backup = QDir(backupDir).filePath(QFileInfo(destination).fileName());
            if (!movePath(destination, backup)) {
                rollback();
                if (error)
                    *error = QObject::tr("Could not replace %1. Close it in other programs and try again.")
                                 .arg(QDir::toNativeSeparators(destination));
                return false;
            }
            backedUp.append({ destination, backup });
        }
        if (!movePath(source, destination)) {
            rollback();
            if (error)
                *error = QObject::tr("Could not write %1.").arg(QDir::toNativeSeparators(destination));
            return false;
        }
        placed.append({ source, destination });
    }
    return true;
}

bool resolveFonts(Job& job, QString* error, QString* note, bool* compilerMissing,
                  const std::atomic_bool* cancel)
{
    job.settings.missingFonts.clear();
    if (job.fontProfile == TypstFonts::Profile::TemplateDefined) {
        job.settings.fontProfile = TypstFonts::Profile::TemplateDefined;
        job.settings.fontCompatibility = false;
        return true;
    }
    TypstFonts::Listing listing = TypstFonts::availableFamilies(job.compilerPath, job.fontDir, false, cancel);
    TypstFonts::Resolution resolution;
    if (listing.ok) {
        resolution = TypstFonts::resolve(job.fontProfile, listing.families);
        // Fonts installed since the list was cached could complete the first choice.
        if (listing.cached && TypstFonts::fellBack(job.fontProfile, resolution)) {
            listing = TypstFonts::availableFamilies(job.compilerPath, job.fontDir, true, cancel);
            if (listing.ok)
                resolution = TypstFonts::resolve(job.fontProfile, listing.families);
        }
    }
    if (!listing.ok) {
        if (compilerMissing)
            *compilerMissing = listing.failedToStart;
        if (error)
            *error = listing.error;
        return false;
    }
    if (!resolution.ok) {
        if (error)
            *error = resolution.error;
        return false;
    }
    job.settings.fontProfile = resolution.used;
    job.settings.fontCompatibility = resolution.compatibility;
    for (const QString& family : optionalTemplateFonts()) {
        if (!listing.families.contains(family.toCaseFolded()))
            job.settings.missingFonts << family;
    }
    if (note)
        *note = resolution.note;
    if (!resolution.note.isEmpty())
        qWarning("Professional PDF: %s", qPrintable(resolution.note));
    return true;
}

bool run(const Job& sourceJob, QString* error, QStringList* warnings, bool* compilerMissing,
         const std::atomic_bool* cancel)
{
    if (compilerMissing)
        *compilerMissing = false;
    const auto fail = [error](const QString& message) {
        if (error && !message.isEmpty())
            *error = message;
        return false;
    };
    if (AppShutdown::started() || (cancel && cancel->load()))
        return false;
    Job job = sourceJob;
    QString fontNote;
    if (!resolveFonts(job, error, &fontNote, compilerMissing, cancel))
        return false;
    if (warnings && !fontNote.isEmpty())
        *warnings << fontNote;
    const QString luaFilter = luaFilterPath();
    if (luaFilter.isEmpty())
        return fail(QObject::tr("FastMD's Typst files are missing (typst\\fastmd-typst.lua). "
                                "Repair or reinstall FastMD."));

    QElapsedTimer stage;
    stage.start();
    QString body;
    QString converterError;
    QString converterWarnings;
    if (!ExportManager::markdownToTypstBody(job.markdown, luaFilter, &body, &converterError,
                                            &converterWarnings, cancel))
        return fail(converterError);
    if (warnings)
        *warnings += converterProblems(converterWarnings);
    qCDebug(lcTypst, "markdown to typst: %lld ms", stage.restart());

    // The browser runtime starts only for a document that has a diagram.
    QTemporaryDir diagramDir;
    if (TypstDiagrams::isPresent(body)) {
        if (!diagramDir.isValid())
            return fail(QObject::tr("Could not create a temporary folder."));
        QSizeF area = job.settings.pageSizeMm;
        if (job.settings.landscape)
            area.transpose();
        const QMarginsF& margins = job.settings.marginsMm;
        area -= QSizeF(margins.left() + margins.right(), margins.top() + margins.bottom());
        // Leave room for a heading above a diagram as tall as the page.
        area = QSizeF(area.width(), area.height() * 0.88) * kPointsPerMm;
        body = TypstDiagrams::render(body, diagramDir.path(), area, warnings, cancel);
        if (cancel && cancel->load())
            return false;
        qCDebug(lcTypst, "diagrams: %lld ms", stage.restart());
    }

    const OutputPaths paths = outputPaths(job.pdfPath);
    const QString outputDir = QFileInfo(paths.pdf).absolutePath();
    const QString documentDir = job.documentPath.isEmpty() ? QString()
                                                           : QFileInfo(job.documentPath).absolutePath();
    const ImageRewrite images = rewriteImages(body, documentDir, outputDir, paths.assetsName,
                                              diagramDir.path(), cancel);
    if (cancelled(cancel))
        return false;
    if (warnings)
        for (const QString& warning : images.warnings) {
            if (!warnings->contains(warning))
                *warnings << warning;
        }

    // Staged in the destination folder so publishing is a rename on one volume.
    // The compile copy sits one level down, hence the "../" image paths.
    QTemporaryDir staging(outputDir + QStringLiteral("/.fastmd-export-XXXXXX"));
    if (!staging.isValid())
        return fail(QObject::tr("Could not write to %1.").arg(QDir::toNativeSeparators(outputDir)));
    const QString typName = QFileInfo(paths.typ).fileName();
    const QString pdfName = QFileInfo(paths.pdf).fileName();
    const QString settings = settingsBlock(job.settings);
    const auto writeText = [](const QString& path, const QString& text) {
        QFile file(path);
        const QByteArray bytes = text.toUtf8();
        return file.open(QIODevice::WriteOnly) && file.write(bytes) == bytes.size();
    };
    const QString publishDir = staging.filePath(QStringLiteral("publish"));
    if (!QDir().mkpath(publishDir)
        || !writeText(staging.filePath(typName), assemble(settings, job.templateText, images.compileBody))
        || !writeText(QDir(publishDir).filePath(typName), assemble(settings, job.templateText, images.publishBody)))
        return fail(QObject::tr("Could not write to %1.").arg(QDir::toNativeSeparators(outputDir)));
    if (images.needsAssets()) {
        const QDir assets(staging.filePath(paths.assetsName));
        if (!QDir().mkpath(assets.path()))
            return fail(QObject::tr("Could not write to %1.").arg(QDir::toNativeSeparators(outputDir)));
        for (const auto& [source, name] : images.copies) {
            if (!QFile::copy(source, assets.filePath(name)))
                return fail(QObject::tr("Could not copy the image %1.").arg(QDir::toNativeSeparators(source)));
        }
        for (const auto& [name, bytes] : images.generated) {
            QFile file(assets.filePath(name));
            if (!file.open(QIODevice::WriteOnly) || file.write(bytes) != bytes.size())
                return fail(QObject::tr("Could not write to %1.").arg(QDir::toNativeSeparators(outputDir)));
        }
    }

#ifdef Q_OS_WIN
    ConverterProcess::Job processJob;
#endif
    QProcess typst;
#ifdef Q_OS_WIN
    if (!processJob.configure(typst))
        return fail(QObject::tr("Could not start Typst."));
#endif
    typst.setWorkingDirectory(staging.path());
    QStringList args { QStringLiteral("compile"),
                       QStringLiteral("--root"), QDir::toNativeSeparators(outputDir),
                       QStringLiteral("--diagnostic-format"), QStringLiteral("short") };
    // Bundled fonts are offered with every template, Template-defined included.
    if (!job.fontDir.isEmpty())
        args << QStringLiteral("--font-path") << QDir::toNativeSeparators(job.fontDir);
    args << typName << pdfName;
    if (AppShutdown::started() || (cancel && cancel->load()))
        return false;
    qCDebug(lcTypst, "files: %lld ms", stage.restart());
    typst.start(job.compilerPath, args);
    // 14 MB of Markdown compiles in about 25 s; allow slow machines ten times that.
    const int timeoutMs = 180000 + int(qMin<qsizetype>(images.compileBody.size() / 1000 * 20, 900000));
    bool timedOut = false;
    bool ok = ConverterProcess::waitForProcessBounded(typst, 10000, timeoutMs, cancel, &timedOut);
    qCDebug(lcTypst, "typst: %lld ms", stage.restart());
#ifdef Q_OS_WIN
    if (!ok)
        processJob.stop();
#endif
    if (typst.error() == QProcess::FailedToStart) {
        if (compilerMissing)
            *compilerMissing = true;
        return fail(QObject::tr("Typst could not be started:\n%1").arg(QDir::toNativeSeparators(job.compilerPath)));
    }
    if (ok)
        ok = typst.exitStatus() == QProcess::NormalExit && typst.exitCode() == 0;
    QString diagnostics = QString::fromUtf8(typst.readAllStandardError()).trimmed();
    // Diagnostics name the staged copy; show the name the user will see.
    const QString stagingName = QFileInfo(staging.path()).fileName();
    diagnostics.replace(stagingName + QLatin1Char('/'), QString());
    diagnostics.replace(stagingName + QLatin1Char('\\'), QString());
    const QString stagedPdf = staging.filePath(pdfName);
    if (!ok || QFileInfo(stagedPdf).size() <= 0) {
        qWarning("Professional PDF: Typst failed (exit %d): %s", typst.exitCode(), qPrintable(diagnostics));
        if (cancel && cancel->load())
            return false;
        if (timedOut)
            return fail(QObject::tr("Typst took too long and was stopped. The document may be too large: "
                                    "export it in parts, or use the standard PDF export."));
        if (diagnostics.contains(QStringLiteral("memory allocation of")))
            return fail(QObject::tr("Typst ran out of memory. The document is too large for this computer: "
                                    "export it in parts, or use the standard PDF export."));
        if (diagnostics.size() > 2000)
            diagnostics = diagnostics.left(2000) + QStringLiteral("\n…");
        return fail(diagnostics.isEmpty() ? QObject::tr("Typst could not create the PDF.")
                                          : QObject::tr("Typst could not create the PDF.\n\n%1").arg(diagnostics));
    }
    if (!diagnostics.isEmpty())
        qWarning("Professional PDF: %s", qPrintable(diagnostics));

    QList<QPair<QString, QString>> moves {
        { stagedPdf, paths.pdf },
        { QDir(publishDir).filePath(typName), paths.typ },
    };
    if (images.needsAssets())
        moves.append({ staging.filePath(paths.assetsName), paths.assetsDir });
    if (AppShutdown::started() || (cancel && cancel->load()))
        return false;
    QString publishError;
    if (!publish(moves, staging.filePath(QStringLiteral("backup")), &publishError))
        return fail(publishError);
    return true;
}

}
