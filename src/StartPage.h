#pragma once

#include <QWidget>

class QCheckBox;
class QBoxLayout;
class QScrollArea;
class QVBoxLayout;
class RecentHistory;

// The Start Page is a document-area surface: it paints the same bordered
// Editor card as a document tab and lays its content out inside that card.
class StartPageWidget : public QWidget {
    Q_OBJECT
public:
    StartPageWidget(RecentHistory* files, RecentHistory* folders, QWidget* parent = nullptr);
    void setShowOnStartup(bool enabled);

signals:
    void fileRequested(const QString& path);
    void folderRequested(const QString& path);
    void showOnStartupChanged(bool enabled);

protected:
    void paintEvent(QPaintEvent* event) override;
    bool eventFilter(QObject* watched, QEvent* event) override;
    void changeEvent(QEvent* event) override;

private:
    void updateLayout();

    QScrollArea* m_scroll;
    QVBoxLayout* m_outer;
    QWidget* m_content;
    QBoxLayout* m_sections;
    QCheckBox* m_startup;
};
