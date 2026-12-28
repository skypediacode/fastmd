#pragma once

#include <QJsonObject>
#include <QObject>
#include <QString>
#include <QStringList>

#include <memory>

class QProcess;
class QTemporaryDir;
class QTimer;

// Owns one document conversion by a bundled external converter: AnyDoc, or
// Weavon for the formats AnyDoc cannot read. External processes keep Rust and
// document parsers out of the Qt startup path and preserve the no-Node policy.
class ImportManager final : public QObject {
    Q_OBJECT
public:
    // What the converted Markdown is for. The conversion itself is identical;
    // only the destination and the wording of a failure differ, so both
    // workflows share one process, one timeout and one result parser.
    enum class Purpose {
        ImportDocument, // File > Import as Markdown: becomes a new document.
        InsertContent,  // Insert > Content from File: goes into the caret.
    };
    Q_ENUM(Purpose)

    struct Outcome {
        // Embedded images AnyDoc could only render as alt text; see the
        // wrapper's embedded_asset_count().
        int droppedImages = 0;
        // Scanned PDF pages read with Windows OCR, and the language it used.
        int ocrPages = 0;
        QString ocrLanguage;
        // Scanned PDF pages that are only marked in the text, and the OCR
        // language that was missing if that is why.
        int skippedPages = 0;
        QString missingOcrLanguage;
        // ocrLanguage is the user's own; the document did not show its own.
        bool ocrLanguageGuessed = false;
        // A PDF whose pages all had a text layer, converted by Weavon.
        bool textLayer = false;
        // Weavon only: the document pointed at files that were not read.
        bool skippedReferences = false;
    };

    explicit ImportManager(QObject* parent = nullptr);
    ~ImportManager() override;

    static QString converterPath();
    // The one list of formats AnyDoc handles (lowercase, no leading dot). The
    // Insert routing decision and both file filters are derived from it -- see
    // dev-docs/BUNDLED_TOOLS.md before changing it.
    static const QStringList& supportedExtensions();
    static bool handlesExtension(const QString& suffix);
    // Weavon reader for a suffix AnyDoc cannot read; empty for everything else.
    // Import only: Insert keeps pasting these text formats verbatim.
    static QString weavonReader(const QString& suffix);
    static QStringList weavonExtensions();
    // "Documents supported by AnyDoc (*.doc *.docx ...)" -- one filter entry,
    // for dialogs that offer other entries alongside it.
    static QString documentFilterEntry();
    static QString importFileFilter();
    // Markdown destination beside the source document, never overwriting an
    // existing file: Report.docx -> Report.md, or Report (2).md if taken.
    static QString destinationFor(const QString& inputPath);
    // What the user has to be told about an OCR result; empty when nothing.
    static QString ocrNotice(const Outcome& outcome);
    // Private, unique scratch destination for a conversion whose Markdown is
    // only read back and discarded. Pair with removeTemporary().
    static QString temporaryDestinationFor(const QString& inputPath);
    // Deletes a temporaryDestinationFor() result and the folder made for it.
    static void removeTemporary(const QString& markdownPath);

    bool isRunning() const;
    bool start(Purpose purpose, const QString& inputPath, const QString& markdownPath);

signals:
    void converted(ImportManager::Purpose purpose, const QString& markdownPath,
                   const ImportManager::Outcome& outcome);
    // A scanned page is about to be recognized.
    void ocrProgress(int page, int total);
    void conversionFailed(ImportManager::Purpose purpose, const QString& title, const QString& message);

private:
    void launch(const QString& program, const QStringList& arguments);
    // routeTextPdf lets the wrapper hand a fully text-based PDF to Weavon.
    void startAnyDoc(bool routeTextPdf);
    void startTextPdf();
    // One line of converter output: progress, or the final result object.
    void handleOutputLine(const QByteArray& line);
    void readOutput();
    void finishProcess();
    // Terminates the converter and reaps it without blocking indefinitely.
    void killProcess();
    // Prepares the private working folder and returns Weavon's arguments, or
    // an empty list when the folder could not be written.
    QStringList weavonArguments(const QString& inputPath);
    void finishWeavon(bool succeeded, int exitCode, const QString& stderrText);
    static QString errorMessage(const QString& code, const QString& detail);
    static QString failureTitle(Purpose purpose);

    QProcess* m_process = nullptr;
    QTimer* m_timeout = nullptr;
    bool m_timedOut = false;
    Purpose m_purpose = Purpose::ImportDocument;
    QString m_inputPath;
    QString m_markdownPath;
    QByteArray m_output;
    QJsonObject m_result;
    // Set while Weavon runs: its reader, and the folder it runs in.
    QString m_reader;
    std::unique_ptr<QTemporaryDir> m_workDir;
};
