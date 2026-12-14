#pragma once

#include <QElapsedTimer>
#include <QList>
#include <QObject>
#include <QPersistentModelIndex>
#include <QPoint>
#include <QTimer>

class QAbstractItemView;

// Fades the row hover fill of an item view. The view's painting asks level() and
// draws the fill at that opacity. Only the hovered row and rows still fading out
// are tracked, and the single timer stops once they have settled.
//
// Create it after any custom scroll bars are installed.
class RowHoverFade final : public QObject {
public:
    explicit RowHoverFade(QAbstractItemView* view);

    // 0 (not hovered) to 1 (fully hovered), for the row that contains index.
    qreal level(const QModelIndex& index) const;

    // Call after an ancestor scrolls the view under a resting cursor; the view
    // gets no event of its own for that.
    void resync();

    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    struct Row {
        QPersistentModelIndex index;
        qreal from = 0.0;
        qreal to = 0.0;
        qreal level = 0.0;
        QElapsedTimer clock;
    };

    void setPosition(const QPointF& position);
    void retarget();
    void tick();
    void updateRow(const QModelIndex& index);
    void clear();

    QAbstractItemView* m_view;
    QList<Row> m_rows;
    QTimer m_timer;
    QPoint m_position;
    bool m_hasPosition = false;
    bool m_dragging = false;
    bool m_snap = false;    // the next hover change applies without a fade
    bool m_repaint = false; // levels jumped; repaint on the next tick
};
