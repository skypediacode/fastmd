#pragma once

#include <QDialog>
#include <QUrl>

class QCheckBox;
class QLabel;
class QLineEdit;
class QNetworkAccessManager;
class QNetworkReply;
class QProcess;
class QPushButton;
class QTimer;

class UrlImportDialog final : public QDialog {
    Q_OBJECT
public:
    explicit UrlImportDialog(QWidget* parent);
    QString markdown() const { return m_markdown; }

private:
    void download(const QUrl& url, int redirects);
    void convert(const QUrl& url, const QByteArray& contentType);
    void resetJob(const QString& message);
    void done(int result) override;

    QLineEdit* m_url;
    QCheckBox* m_main;
    QPushButton* m_paste;
    QPushButton* m_import;
    QLabel* m_status;
    QTimer* m_deadline;
    QNetworkAccessManager* m_network;
    QNetworkReply* m_reply = nullptr;
    QProcess* m_converter = nullptr;
    QByteArray m_html;
    QString m_markdown;
};
