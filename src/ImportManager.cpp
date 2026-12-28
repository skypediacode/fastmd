#include "ImportManager.h"

#include "ConverterProcess.h"
#include "WorkspaceFileOps.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMap>
#include <QProcess>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QStringDecoder>
#include <QTemporaryDir>
#include <QTimer>
#include <QUuid>

namespace {
// AnyDoc applies its own resource limits, but a converter that wedges (a
// pathological PDF, a stalled read off a disconnected share) would otherwise
// never report back: nothing else ever ends this QProcess. Generous enough that
// a legitimately slow conversion is never cut short; each scanned page the
// converter reports starts it over, so long scans are not cut off either.
constexpr int kConversionTimeoutMs = 5 * 60 * 1000;

// Extensions only Weavon reads, each with the reader passed as -f (its own
// guessing is never relied on). Absent on purpose: Markdown dialects, ambiguous
// suffixes (.xml, .json, .asc, man section numbers) and bibliography formats,
// which have no body text.
const QMap<QString, QString>& weavonReaders()
{
    static const QMap<QString, QString> readers = [] {
        QMap<QString, QString> map;
        const auto add = [&map](const char* reader, const char* extensions) {
            for (const QString& extension : QString::fromLatin1(extensions).split(u' '))
                map.insert(extension, QString::fromLatin1(reader));
        };
        add("html+tex_math_dollars+tex_math_single_backslash", "html htm xhtml xht");
        add("latex", "tex latex ltx");
        add("rst", "rst");
        add("org", "org");
        add("asciidoc", "adoc asciidoc");
        add("typst", "typ typst");
        add("mediawiki", "wiki mediawiki");
        add("textile", "textile");
        add("dokuwiki", "dokuwiki");
        add("twiki", "twiki");
        add("tikiwiki", "tikiwiki");
        add("jira", "jira");
        add("creole", "creole");
        add("vimwiki", "vimwiki");
        add("muse", "muse");
        add("t2t", "t2t");
        add("pod", "pod");
        add("man", "man");
        add("mdoc", "mdoc");
        add("djot", "dj djot");
        add("docbook", "dbk docbook");
        add("jats", "jats nxml");
        add("opml", "opml");
        add("fb2", "fb2");
        add("fodt", "fodt");
        add("ipynb", "ipynb");
        add("tsv", "tsv");
        return map;
    }();
    return readers;
}

QString filterPatterns(const QStringList& extensions)
{
    return QStringLiteral("*.") + extensions.join(QStringLiteral(" *."));
}
}

ImportManager::ImportManager(QObject* parent)
    : QObject(parent)
{
}

ImportManager::~ImportManager()
{
    // m_process is a child QObject, so without this ~QProcess would run with the
    // converter still alive -- and that destructor kills it and then calls
    // waitForFinished() with no timeout. On the application's teardown path that
    // is an unbounded block with no window left to explain it.
    killProcess();
}

void ImportManager::killProcess()
{
    if (!m_process)
        return;
    QProcess* process = m_process;
    m_process = nullptr;
    process->disconnect(this);
    if (process->state() != QProcess::NotRunning) {
        process->kill();
        process->waitForFinished(2000);
    }
    delete process;
    m_workDir.reset();
}

QString ImportManager::converterPath()
{
    return QCoreApplication::applicationDirPath()
        + QStringLiteral("/tools/anydoc/fastmd-anydoc.exe");
}

const QStringList& ImportManager::supportedExtensions()
{
    static const QStringList extensions = {
        QStringLiteral("doc"),  QStringLiteral("docx"), QStringLiteral("docm"),
        QStringLiteral("ppt"),  QStringLiteral("pps"),  QStringLiteral("pot"),
        QStringLiteral("pptx"), QStringLiteral("pptm"), QStringLiteral("ppsx"),
        QStringLiteral("ppsm"), QStringLiteral("xls"),  QStringLiteral("xlsx"),
        QStringLiteral("xlsm"), QStringLiteral("xlsb"), QStringLiteral("odt"),
        QStringLiteral("ods"),  QStringLiteral("odp"),  QStringLiteral("rtf"),
        QStringLiteral("epub"), QStringLiteral("csv"),  QStringLiteral("pdf"),
    };
    return extensions;
}

// Extension, not content: .rtf and .csv are plain text but are deliberately
// converted rather than pasted verbatim, so sniffing would misroute them.
bool ImportManager::handlesExtension(const QString& suffix)
{
    if (suffix.isEmpty())
        return false;
    const QString lowered = suffix.toLower();
    return supportedExtensions().contains(lowered);
}

QString ImportManager::weavonReader(const QString& suffix)
{
    return weavonReaders().value(suffix.toLower());
}

QStringList ImportManager::weavonExtensions()
{
    return weavonReaders().keys();
}

QString ImportManager::documentFilterEntry()
{
    return QObject::tr("Documents supported by AnyDoc (%1)").arg(filterPatterns(supportedExtensions()));
}

QString ImportManager::importFileFilter()
{
    return QObject::tr("Supported Documents (%1)")
               .arg(filterPatterns(supportedExtensions() + weavonExtensions()))
        + QStringLiteral(";;") + QObject::tr("All Files (*)");
}

QString ImportManager::destinationFor(const QString& inputPath)
{
    const QFileInfo input(inputPath);
    QString folder = input.absolutePath();
    // A document opened from a read-only location (an archive mount, Program
    // Files, a locked share) would otherwise dead-end on an io error.
    if (!QFileInfo(folder).isWritable()) {
        folder = QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation);
        if (folder.isEmpty())
            return QString();
    }
    const QString desired = QDir(folder).filePath(input.completeBaseName() + QStringLiteral(".md"));
    return WorkspaceFileOps::uniqueDestinationPath(desired);
}

// The converter refuses a destination that already exists, so the scratch name
// only has to be unique -- its own folder makes that true without a probe loop.
QString ImportManager::temporaryDestinationFor(const QString& inputPath)
{
    const QString folder = QDir(QDir::tempPath())
        .filePath(QStringLiteral("fastmd-insert-")
                  + QUuid::createUuid().toString(QUuid::WithoutBraces));
    if (!QDir().mkpath(folder))
        return QString();
    QString base = QFileInfo(inputPath).completeBaseName();
    if (base.isEmpty())
        base = QStringLiteral("content");
    return QDir(folder).filePath(base + QStringLiteral(".md"));
}

void ImportManager::removeTemporary(const QString& markdownPath)
{
    if (markdownPath.isEmpty())
        return;
    QFile::remove(markdownPath);
    QDir folder = QFileInfo(markdownPath).absoluteDir();
    if (folder.dirName().startsWith(QStringLiteral("fastmd-insert-")))
        folder.removeRecursively();
}

bool ImportManager::isRunning() const
{
    return m_process != nullptr;
}

QString ImportManager::failureTitle(Purpose purpose)
{
    return purpose == Purpose::InsertContent ? tr("Insert failed") : tr("Import failed");
}

bool ImportManager::start(Purpose purpose, const QString& inputPath, const QString& markdownPath)
{
    if (m_process)
        return false;
    const QString reader = weavonReader(QFileInfo(inputPath).suffix());
    const QString converter = reader.isEmpty() ? converterPath() : ConverterProcess::bundledWeavonPath();
    if (!QFileInfo::exists(converter)) {
        emit conversionFailed(purpose, tr("Converter unavailable"),
            tr("The FastMD document converter is missing. Reinstall FastMD or use a complete release package."));
        return false;
    }
    if (!QFileInfo(inputPath).isFile() || markdownPath.isEmpty()) {
        emit conversionFailed(purpose, failureTitle(purpose),
                              tr("The selected import paths are not valid."));
        return false;
    }

    m_purpose = purpose;
    m_markdownPath = markdownPath;
    m_output.clear();
    m_result = QJsonObject();
    m_reader = reader;
    QStringList arguments { QStringLiteral("--input"), inputPath, QStringLiteral("--output"), markdownPath };
    if (!reader.isEmpty()) {
        arguments = weavonArguments(inputPath);
        if (arguments.isEmpty()) {
            m_workDir.reset();
            emit conversionFailed(purpose, failureTitle(purpose),
                                  tr("FastMD could not create a temporary folder for the conversion."));
            return false;
        }
    }
    m_process = new QProcess(this);
    if (m_workDir)
        m_process->setWorkingDirectory(m_workDir->path());
    m_process->setProcessChannelMode(QProcess::SeparateChannels);
    connect(m_process, qOverload<int, QProcess::ExitStatus>(&QProcess::finished),
            this, [this](int, QProcess::ExitStatus) { finishProcess(); });
    connect(m_process, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart)
            finishProcess();
    });
    connect(m_process, &QProcess::readyReadStandardOutput, this, &ImportManager::readOutput);
    m_process->start(converter, arguments);

    m_timedOut = false;
    if (!m_timeout) {
        m_timeout = new QTimer(this);
        m_timeout->setSingleShot(true);
        connect(m_timeout, &QTimer::timeout, this, [this]() {
            if (!m_process)
                return;
            m_timedOut = true;
            // Kills the converter, which makes finished() fire and the normal
            // failure path report it -- rather than leaving the caller waiting
            // on a signal that is never coming.
            m_process->kill();
        });
    }
    m_timeout->start(kConversionTimeoutMs);
    return true;
}

// The imported file is untrusted. --sandbox stops the readers from copying
// local files into the result (LaTeX \input, reST/Org includes, man .so) and
// from fetching HTML iframes; the empty working folder gives relative
// references nothing to resolve against.
QStringList ImportManager::weavonArguments(const QString& inputPath)
{
    m_workDir = std::make_unique<QTemporaryDir>();
    const auto write = [this](const QString& name, const QByteArray& bytes) {
        QFile file(m_workDir->filePath(name));
        return file.open(QIODevice::WriteOnly) && file.write(bytes) == bytes.size() && file.flush();
    };
    QFile filter(QStringLiteral(":/import/fastmd-import.lua"));
    if (!m_workDir->isValid() || !filter.open(QIODevice::ReadOnly)
        || !write(QStringLiteral("filter.lua"), filter.readAll()))
        return {};

    // Weavon reads anything that is not UTF-8 as Latin-1, which turns a UTF-16
    // file (Notepad's "Unicode") into garbage while still reporting success.
    QString source = QFileInfo(inputPath).absoluteFilePath();
    QFile input(source);
    if (input.open(QIODevice::ReadOnly)) {
        const QByteArray mark = input.peek(2);
        if (mark == "\xff\xfe" || mark == "\xfe\xff") {
            QStringDecoder decoder(QStringDecoder::Utf16);
            const QString text = decoder.decode(input.readAll());
            if (!write(QStringLiteral("input"), text.toUtf8()))
                return {};
            source = m_workDir->filePath(QStringLiteral("input"));
        }
    }

    return {
        QStringLiteral("--compat=pandoc"), QStringLiteral("--sandbox"),
        QDir::toNativeSeparators(source),
        QStringLiteral("-f"), m_reader,
        QStringLiteral("-t"), QStringLiteral("gfm+tex_math_dollars-tex_math_gfm-raw_html"),
        QStringLiteral("--wrap=none"), QStringLiteral("--eol=lf"),
        QStringLiteral("--lua-filter=filter.lua"),
    };
}

void ImportManager::readOutput()
{
    if (!m_process)
        return;
    m_output += m_process->readAllStandardOutput();
    if (!m_reader.isEmpty())
        return; // Weavon's output is the Markdown itself.
    qsizetype end = -1;
    while ((end = m_output.indexOf('\n')) >= 0) {
        const QByteArray line = m_output.left(end);
        m_output.remove(0, end + 1);
        handleOutputLine(line);
    }
}

void ImportManager::handleOutputLine(const QByteArray& line)
{
    const QJsonObject object = QJsonDocument::fromJson(line).object();
    if (object.contains(QStringLiteral("ok"))) {
        m_result = object;
    } else if (object.contains(QStringLiteral("ocrPage"))) {
        if (m_timeout && m_timeout->isActive())
            m_timeout->start();
        emit ocrProgress(object.value(QStringLiteral("ocrPage")).toInt(),
                         object.value(QStringLiteral("ocrTotal")).toInt());
    }
}

void ImportManager::finishProcess()
{
    if (!m_process)
        return;
    if (m_timeout)
        m_timeout->stop();
    readOutput();
    if (m_reader.isEmpty())
        handleOutputLine(m_output); // Anything left without a final newline.
    QProcess* process = m_process;
    m_process = nullptr;
    const QString stderrText = QString::fromUtf8(process->readAllStandardError()).trimmed();
    const QJsonObject result = m_result;
    const bool exited = process->exitStatus() == QProcess::NormalExit;
    const int exitCode = process->exitCode();
    const bool succeeded = exited && exitCode == 0
        && (!m_reader.isEmpty() || result.value(QStringLiteral("ok")).toBool());
    process->deleteLater();
    m_workDir.reset();

    if (succeeded && m_reader.isEmpty()) {
        Outcome outcome;
        outcome.droppedImages = result.value(QStringLiteral("droppedImages")).toInt();
        outcome.ocrPages = result.value(QStringLiteral("ocrPages")).toInt();
        outcome.ocrLanguage = result.value(QStringLiteral("ocrLanguage")).toString();
        emit converted(m_purpose, m_markdownPath, outcome);
        return;
    }

    if (m_timedOut) {
        m_timedOut = false;
        emit conversionFailed(m_purpose, failureTitle(m_purpose),
            tr("The document converter did not finish in time and was stopped."));
        return;
    }

    if (!m_reader.isEmpty()) {
        finishWeavon(succeeded, exited ? exitCode : -1, stderrText);
        return;
    }

    const QString code = result.value(QStringLiteral("code")).toString();
    const QString detail = result.value(QStringLiteral("message")).toString();
    emit conversionFailed(m_purpose, failureTitle(m_purpose),
                          errorMessage(code, detail.isEmpty() ? stderrText : detail));
}

void ImportManager::finishWeavon(bool succeeded, int exitCode, const QString& stderrText)
{
    const auto fail = [this](const QString& message) {
        emit conversionFailed(m_purpose, failureTitle(m_purpose), message);
    };
    if (!succeeded) {
        // 99 is a sandboxed read; the Typst reader has its own wording.
        if (exitCode == 99 || stderrText.contains(QStringLiteral("outside the permitted scope"))) {
            fail(tr("This document needs another file (an include or import). For safety, "
                    "FastMD does not read other files while importing."));
            return;
        }
        QString message = tr("The document could not be converted. It may be damaged, "
                             "or its content may not match its file extension.");
        if (!stderrText.isEmpty())
            message += QStringLiteral("\n\n") + stderrText.right(600);
        fail(message);
        return;
    }
    if (m_output.trimmed().isEmpty()) {
        fail(tr("No readable content was found in this document."));
        return;
    }

    // NewOnly keeps the promise the AnyDoc wrapper makes: never overwrite.
    QFile file(m_markdownPath);
    if (!file.open(QIODevice::WriteOnly | QIODevice::NewOnly)) {
        fail(file.exists() ? errorMessage(QStringLiteral("outputConflict"), QString())
                           : file.errorString());
        return;
    }
    if (file.write(m_output) != m_output.size() || !file.flush()) {
        const QString error = file.errorString();
        file.remove();
        fail(error);
        return;
    }
    file.close();

    static const QRegularExpression imagesRe(QStringLiteral("fastmd-images:(\\d+)"));
    Outcome outcome;
    outcome.droppedImages = imagesRe.match(stderrText).captured(1).toInt();
    outcome.skippedReferences = stderrText.contains(QStringLiteral("Could not load include file"))
        || stderrText.contains(QStringLiteral("Could not fetch resource"));
    emit converted(m_purpose, m_markdownPath, outcome);
}

// Codes come from AnyDoc's ConvertError::code() plus the wrapper's own. They
// are matched as strings, so a renamed code degrades to the raw English
// detail rather than failing to build - see dev-docs/BUNDLED_TOOLS.md.
QString ImportManager::errorMessage(const QString& code, const QString& detail)
{
    if (code == QStringLiteral("unsupported"))
        return QObject::tr("This file format is not supported, or the PDF contains no readable text.");
    if (code == QStringLiteral("ocrUnavailable"))
        return QObject::tr("This PDF contains scanned pages, and Windows has no text recognition (OCR) "
                           "language installed to read them.\n\nIn Windows Settings, open Time & language > "
                           "Language & region, add a language that offers Optical character recognition, "
                           "then try again.");
    if (code == QStringLiteral("ocrNoText"))
        return QObject::tr("No readable text was found in this scanned PDF.");
    if (code == QStringLiteral("encrypted"))
        return QObject::tr("This document is password-protected and cannot be imported.");
    if (code == QStringLiteral("resourceLimit"))
        return QObject::tr("This document exceeds the converter's safety limits.");
    if (code == QStringLiteral("malformed") || code == QStringLiteral("missingPart"))
        return QObject::tr("This document is damaged or incomplete, and could not be read.");
    if (code == QStringLiteral("outputConflict"))
        return QObject::tr("A file appeared at the import destination while converting. Try again.");
    return detail.isEmpty() ? QObject::tr("The document could not be converted.") : detail;
}
