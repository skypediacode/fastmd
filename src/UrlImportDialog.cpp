#include "UrlImportDialog.h"
#include "ApplicationTheme.h"
#include "ImportManager.h"

#include <QApplication>
#include <QCheckBox>
#include <QClipboard>
#include <QLabel>
#include <QLineEdit>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QProcess>
#include <QPushButton>
#include <QRegularExpression>
#include <QTimer>
#include <QVBoxLayout>
#include <qt_windows.h>
#include <dwmapi.h>

namespace {
constexpr int kLimit = 8 * 1024 * 1024;
constexpr int kDeadlineMs = 30000;

bool webUrl(const QUrl& url)
{
    return url.isValid() && !url.host().isEmpty() && url.userInfo().isEmpty()
        && (url.scheme() == "https" || url.scheme() == "http");
}

QUrl parseUrl(const QString& text)
{
    return QUrl(text.trimmed(), QUrl::StrictMode);
}
}

UrlImportDialog::UrlImportDialog(QWidget* parent)
    : QDialog(parent)
{
    setWindowTitle(tr("Import from URL"));
    setWindowFlag(Qt::WindowContextHelpButtonHint, false);
    const BOOL dark = ApplicationTheme::isDark();
    DwmSetWindowAttribute(reinterpret_cast<HWND>(winId()), 20, &dark, sizeof(dark));

    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(16, 16, 16, 16);
    layout->setSpacing(12);
    auto* label = new QLabel(tr("&Web page URL"), this);
    layout->addWidget(label);
    auto* row = new QHBoxLayout;
    m_url = new QLineEdit(this);
    m_url->setPlaceholderText(QStringLiteral("https://example.com"));
    m_url->setMinimumWidth(340);
    label->setBuddy(m_url);
    m_paste = new QPushButton(tr("&Paste"), this);
    m_paste->setAutoDefault(false);
    row->addWidget(m_url);
    row->addWidget(m_paste);
    layout->addLayout(row);
    m_main = new QCheckBox(tr("&Extract main content"), this);
    m_main->setChecked(true);
    layout->addWidget(m_main);
    m_status = new QLabel(this);
    m_status->setTextFormat(Qt::PlainText);
    m_status->setWordWrap(true);
    m_status->hide();
    layout->addWidget(m_status);

    auto* buttons = new QHBoxLayout;
    buttons->addStretch();
    m_import = new QPushButton(tr("&Import"), this);
    m_import->setObjectName(QStringLiteral("urlImportSubmit"));
    m_import->setDefault(true);
    m_import->setEnabled(false);
    auto* cancel = new QPushButton(tr("Cancel"), this);
    cancel->setAutoDefault(false);
    buttons->addWidget(m_import);
    buttons->addWidget(cancel);
    layout->addLayout(buttons);
    layout->setSizeConstraint(QLayout::SetFixedSize);

    connect(cancel, &QPushButton::clicked, this, &QDialog::reject);
    connect(m_url, &QLineEdit::textChanged, this, [this](const QString& text) {
        m_import->setEnabled(webUrl(parseUrl(text)));
        m_status->hide();
    });
    connect(m_paste, &QPushButton::clicked, this, [this] {
        m_url->setText(QApplication::clipboard()->text().trimmed());
        m_url->setFocus();
        m_url->selectAll();
    });
    const QString clip = QApplication::clipboard()->text().trimmed();
    if (webUrl(parseUrl(clip)))
        m_url->setText(clip);
    m_url->setFocus();
    m_url->selectAll();

    m_network = new QNetworkAccessManager(this);
    m_deadline = new QTimer(this);
    m_deadline->setSingleShot(true);
    connect(m_deadline, &QTimer::timeout, this, [this] {
        resetJob(m_reply ? tr("Download timed out.") : tr("Conversion timed out."));
    });
    connect(m_import, &QPushButton::clicked, this, [this] {
        m_import->setEnabled(false);
        m_url->setEnabled(false);
        m_paste->setEnabled(false);
        m_main->setEnabled(false);
        m_status->setText(tr("Downloading page..."));
        m_status->show();
        m_deadline->start(kDeadlineMs);
        download(parseUrl(m_url->text()), 5);
    });
}

void UrlImportDialog::download(const QUrl& url, int redirects)
{
    QNetworkRequest request(url);
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
    request.setTransferTimeout(kDeadlineMs);
    request.setRawHeader("Accept", "text/html, application/xhtml+xml");
    m_reply = m_network->get(request);
    m_reply->setReadBufferSize(128 * 1024);
    connect(m_reply, &QNetworkReply::metaDataChanged, this, [this] {
        const int status = m_reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        if (status < 200 || status >= 300)
            return;
        const auto mime = m_reply->rawHeader("Content-Type").split(';').first().trimmed().toLower();
        if (mime != "text/html" && mime != "application/xhtml+xml")
            resetJob(tr("This address did not return an HTML page."));
    });
    connect(m_reply, &QIODevice::readyRead, this, [this] {
        if (m_reply->error() != QNetworkReply::NoError)
            return;
        m_html += m_reply->readAll();
        if (m_html.size() > kLimit)
            resetJob(tr("The page exceeds the 8 MiB download limit."));
    });
    connect(m_reply, &QNetworkReply::finished, this, [this, redirects] {
        auto* reply = m_reply;
        m_reply = nullptr;
        reply->deleteLater();
        const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        if (reply->error() != QNetworkReply::NoError || status >= 400) {
            resetJob(tr("Download failed. %1").arg(reply->errorString()));
            return;
        }
        const QUrl page = reply->url();
        if (status >= 300) {
            const auto target = reply->attribute(QNetworkRequest::RedirectionTargetAttribute).toUrl();
            const auto next = page.resolved(target);
            if (!redirects || target.isEmpty() || !webUrl(next)
                || (page.scheme() == "https" && next.scheme() != "https")) {
                resetJob(tr("Unsafe, missing or too many redirects."));
                return;
            }
            m_html.clear();
            download(next, redirects - 1);
            return;
        }
        convert(page, reply->rawHeader("Content-Type").toLower());
    });
}

void UrlImportDialog::convert(const QUrl& url, const QByteArray& contentType)
{
    m_status->setText(tr("Converting to Markdown..."));
    m_deadline->start(kDeadlineMs);
    m_converter = new QProcess(this);
    connect(m_converter, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
        resetJob(error == QProcess::FailedToStart
            ? tr("The bundled importer could not start. Check your FastMD installation.")
            : tr("The importer stopped unexpectedly."));
    });
    connect(m_converter, &QProcess::finished, this, [this](int code, QProcess::ExitStatus status) {
        if (code != 0 || status != QProcess::NormalExit) {
            resetJob(code == 2 ? tr("Converted content exceeds 8 MiB.")
                               : tr("Conversion failed. Check that the bundled importer is up to date."));
            return;
        }
        m_markdown = QString::fromUtf8(m_converter->readAllStandardOutput()).trimmed();
        if (m_markdown.isEmpty()) {
            resetJob(tr("No readable content found. The page may require JavaScript or sign-in."));
            return;
        }
        m_markdown += QStringLiteral("\n\n") + tr("Source") + QStringLiteral(" - <")
            + parseUrl(m_url->text()).toString(QUrl::FullyEncoded) + QStringLiteral(">\n");
        accept();
    });
    m_converter->start(ImportManager::converterPath(),
        {m_main->isChecked() ? QStringLiteral("--web-main") : QStringLiteral("--web-full")});
    // Windows can report FailedToStart synchronously from start().
    if (!m_converter)
        return;
    static const QRegularExpression charset(QStringLiteral(R"(charset\s*=\s*["']?([\w.-]+))"),
                                             QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression meta(QStringLiteral(R"(<meta\s+[^>]*\bcharset\s*=[^>]*>)"),
                                          QRegularExpression::CaseInsensitiveOption);
    const auto hint = contentType.contains("charset") ? QString::fromLatin1(contentType)
        : meta.match(QString::fromLatin1(m_html.left(1024))).captured();
    m_converter->write(url.toEncoded() + '\n' + charset.match(hint).captured(1).toLatin1() + '\n');
    m_converter->write(m_html);
    m_converter->closeWriteChannel();
    m_html.clear();
}

void UrlImportDialog::resetJob(const QString& message)
{
    m_deadline->stop();
    m_html.clear();
    if (m_reply) {
        m_reply->disconnect(this);
        m_reply->abort();
        m_reply->deleteLater();
        m_reply = nullptr;
    }
    if (m_converter) {
        m_converter->disconnect(this);
        m_converter->kill();
        m_converter->deleteLater();
        m_converter = nullptr;
    }
    if (!message.isEmpty()) {
        m_status->setText(message);
        m_url->setEnabled(true);
        m_paste->setEnabled(true);
        m_main->setEnabled(true);
        m_import->setEnabled(true);
        m_url->setFocus();
        m_url->selectAll();
    }
}

void UrlImportDialog::done(int result)
{
    resetJob({});
    QDialog::done(result);
}
