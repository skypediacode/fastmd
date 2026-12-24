#pragma once

// The Terminal's vertical session list: drag reordering and the per-session
// context menu. It only reports intent -- TerminalController owns the order.

#include <QKeySequence>
#include <QIcon>
#include <QListWidget>
#include <QPointer>

#include <functional>

class QMenu;
class QTimer;

class TerminalSessionList : public QListWidget {
    Q_OBJECT

public:
    // Each item carries its session id under this role.
    static constexpr int SessionIdRole = Qt::UserRole;

    explicit TerminalSessionList(QWidget* parent = nullptr);

    // setItemWidget() plus the mouse handling reordering needs. The row must
    // accept its own presses.
    void setSessionRow(QListWidgetItem* item, QWidget* row);
    void setDarkTheme(bool dark);
    bool isDragging() const { return m_dragging; }
    // Call before rebuilding the rows.
    void cancelDrag();

signals:
    void reorderRequested(int sessionId, int newIndex);
    void sessionMenuRequested(int sessionId, const QPoint& globalPos);

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;
    bool event(QEvent* event) override;
    void keyPressEvent(QKeyEvent* event) override;
    void contextMenuEvent(QContextMenuEvent* event) override;

private:
    void updateDrop(const QPoint& globalPos);
    void finishDrag();
    void autoScroll();

    QPointer<QWidget> m_dragRow;
    QWidget* m_indicator = nullptr;
    QTimer* m_scrollTimer = nullptr;
    QPoint m_pressPos;
    QPoint m_lastPos;
    int m_pressId = -1;
    // Insertion gap, 0..count(); -1 while there is nowhere to drop.
    int m_gap = -1;
    bool m_dragging = false;
};

namespace TerminalSessionMenu {

struct Actions {
    std::function<void(int)> copy;
    std::function<void(int)> paste;
    std::function<void(int)> selectAll;
    std::function<void(int)> clear;
    std::function<void(int)> rename;
    std::function<void(int)> close;
};

// Every action is bound to `sessionId`, whichever session is active.
void populate(QMenu& menu, int sessionId, const Actions& actions,
              const QKeySequence& renameShortcut, const QIcon& closeIcon);

} // namespace TerminalSessionMenu
