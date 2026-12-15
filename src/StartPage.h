#pragma once

#include <QList>
#include <QWidget>

class QAction;
class QBoxLayout;
class QCheckBox;
class QGridLayout;
class QHBoxLayout;
class QLabel;
class QMenu;
class QScrollArea;
class QToolButton;
class QVBoxLayout;
class RecentHistory;

namespace StartPageDetail {
class QuickActionButton;
class RecentList;
}

// Existing application actions the page offers as quick-action buttons. The
// page only triggers them; any of them may be null. With importMenu set, the
// Import button pops up that menu (File ▸ Import as Markdown) instead of
// triggering importMarkdown.
struct StartPageActions {
    QAction* newFile = nullptr;
    QAction* openFile = nullptr;
    QAction* openFolder = nullptr;
    QAction* importMarkdown = nullptr;
    QMenu* importMenu = nullptr;
};

// The Start Page is a document-area surface: it paints the same bordered
// Editor card as a document tab and lays its content out inside that card.
class StartPageWidget : public QWidget {
    Q_OBJECT
public:
    static constexpr int DefaultZoom = 100;
    static constexpr int MinimumZoom = 50;
    static constexpr int MaximumZoom = 200;
    static constexpr int ZoomStep = 10;
    static int normalizedZoom(int percent);
    static int steppedZoom(int percent, int steps);

    StartPageWidget(RecentHistory* files, RecentHistory* folders,
                    const StartPageActions& actions = {}, QWidget* parent = nullptr);
    void setShowOnStartup(bool enabled);
    void setZoomPercent(int percent);
    int zoomPercent() const { return m_zoom; }

signals:
    void fileRequested(const QString& path);
    void folderRequested(const QString& path);
    void showOnStartupChanged(bool enabled);
    // Ctrl+Wheel over the page: +1 zoom in, -1 zoom out. MainWindow routes it
    // through the same Zoom In / Zoom Out commands as the keyboard.
    void zoomRequested(int delta);

protected:
    void paintEvent(QPaintEvent* event) override;
    bool eventFilter(QObject* watched, QEvent* event) override;
    void changeEvent(QEvent* event) override;

private:
    struct Section {
        QVBoxLayout* column;
        QHBoxLayout* heading;
        QLabel* title;
        QToolButton* clear;
        QLabel* empty;
        StartPageDetail::RecentList* list;
    };

    int px(int value) const;
    void applyZoom();
    void updateLayout();
    void layoutActions(int width);
    void wrapStartupText(int width);
    void wrapHeadings(int width);

    QScrollArea* m_scroll;
    QVBoxLayout* m_outer;
    QWidget* m_content;
    QVBoxLayout* m_contentLayout;
    QWidget* m_actions;
    QGridLayout* m_actionsLayout;
    QBoxLayout* m_sections;
    QHBoxLayout* m_startupRow;
    QCheckBox* m_startup;
    QList<StartPageDetail::QuickActionButton*> m_buttons;
    QList<Section> m_sectionParts;
    int m_actionColumns = 0;
    int m_zoom = DefaultZoom;
    double m_scale = 1.0;
    int m_wheelRemainder = 0;
};
