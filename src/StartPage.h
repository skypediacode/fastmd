#pragma once

#include <QScrollArea>

class QCheckBox;
class QBoxLayout;
class RecentHistory;

class StartPageWidget : public QScrollArea {
    Q_OBJECT
public:
    StartPageWidget(RecentHistory* files, RecentHistory* folders, QWidget* parent = nullptr);
    void setShowOnStartup(bool enabled);

signals:
    void fileRequested(const QString& path);
    void folderRequested(const QString& path);
    void showOnStartupChanged(bool enabled);

protected:
    void resizeEvent(QResizeEvent* event) override;

private:
    QBoxLayout* m_sections;
    QCheckBox* m_startup;
};
