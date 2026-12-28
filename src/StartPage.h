#pragma once

#include "FileDropPlan.h"

#include <QList>
#include <QWidget>

#include <functional>

class QAction;
class QBoxLayout;
class QCheckBox;
class QGridLayout;
class QHBoxLayout;
class QLabel;
class QScrollArea;
class QToolButton;
class QVBoxLayout;
class FileDropOverlay;
class RecentHistory;

namespace StartPageDetail {
class QuickActionButton;
class RecentList;
}

// Existing application actions the page offers as quick-action buttons. The
// page only triggers them; any of them may be null.
struct StartPageActions {
    QAction* newFile = nullptr;
    QAction* openFile = nullptr;
    QAction* openFolder = nullptr;
    QAction* importFile = nullptr;
    QAction* importUrl = nullptr;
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
    // Quick-action columns for a content width: all in one row, else an even
    // split over two rows (3 + 2 for five), else one per row.
    static int actionColumnsFor(int width, int natural, int spacing, int count);

    StartPageWidget(RecentHistory* files, RecentHistory* folders,
                    const StartPageActions& actions = {}, QWidget* parent = nullptr);
    void setShowOnStartup(bool enabled);
    // Turns on file drops. The classifier decides which drop zones a drag gets.
    using DropClassifier = std::function<FileDrop::Plan(const QStringList&)>;
    void setDropClassifier(DropClassifier classifier);
    void setZoomPercent(int percent);
    int zoomPercent() const { return m_zoom; }

signals:
    void fileRequested(const QString& path);
    void folderRequested(const QString& path);
    void showOnStartupChanged(bool enabled);
    // Ctrl+Wheel over the page: +1 zoom in, -1 zoom out. MainWindow routes it
    // through the same Zoom In / Zoom Out commands as the keyboard.
    void zoomRequested(int delta);
    // A drop on a zone; excluded are the dragged items that action leaves alone.
    void dropRequested(FileDrop::Action action, const QStringList& paths, const QStringList& excluded);
    // Files dragged from within FastMD get no overlay and simply open.
    void internalFilesDropped(const QStringList& paths);

protected:
    void paintEvent(QPaintEvent* event) override;
    bool eventFilter(QObject* watched, QEvent* event) override;
    void changeEvent(QEvent* event) override;
    void dragEnterEvent(QDragEnterEvent* event) override;
    void dragMoveEvent(QDragMoveEvent* event) override;
    void dragLeaveEvent(QDragLeaveEvent* event) override;
    void dropEvent(QDropEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;
    void hideEvent(QHideEvent* event) override;

private:
    struct Section {
        QVBoxLayout* column;
        QHBoxLayout* heading;
        QLabel* title;
        QToolButton* clear;
        QLabel* empty;
        StartPageDetail::RecentList* list;
    };

    void trackDrag(QDragMoveEvent* event);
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
    int m_actionGridColumns = 0;
    int m_zoom = DefaultZoom;
    double m_scale = 1.0;
    int m_wheelRemainder = 0;
    DropClassifier m_classifyDrop;
    // Built on the first file drag.
    FileDropOverlay* m_dropOverlay = nullptr;
};
