#include "TerminalSessionList.h"

#include "ThemePalette.h"

#include <QApplication>
#include <QContextMenuEvent>
#include <QKeyEvent>
#include <QMenu>
#include <QMouseEvent>
#include <QPainter>
#include <QScrollBar>
#include <QTimer>
#include <QWindow>

namespace {

constexpr int kIndicatorHeight = 2;
constexpr int kScrollMargin = 16;
constexpr int kScrollStep = 8;
constexpr int kScrollIntervalMs = 30;

class InsertionLine : public QWidget {
public:
    explicit InsertionLine(QWidget* parent) : QWidget(parent)
    {
        setAttribute(Qt::WA_TransparentForMouseEvents);
        hide();
    }

    void setColor(const QColor& color)
    {
        m_color = color;
        update();
    }

protected:
    void paintEvent(QPaintEvent*) override { QPainter(this).fillRect(rect(), m_color); }

private:
    QColor m_color;
};

} // namespace

TerminalSessionList::TerminalSessionList(QWidget* parent) : QListWidget(parent)
{
    m_indicator = new InsertionLine(viewport());
    m_indicator->setObjectName(QStringLiteral("terminalSessionDropLine"));
    setDarkTheme(false);

    m_scrollTimer = new QTimer(this);
    m_scrollTimer->setInterval(kScrollIntervalMs);
    connect(m_scrollTimer, &QTimer::timeout, this, &TerminalSessionList::autoScroll);
}

void TerminalSessionList::setSessionRow(QListWidgetItem* item, QWidget* row)
{
    setItemWidget(item, row);
    row->installEventFilter(this);
}

void TerminalSessionList::setDarkTheme(bool dark)
{
    static_cast<InsertionLine*>(m_indicator)
        ->setColor(ThemePalette::color(ThemePalette::Accent, dark));
}

void TerminalSessionList::cancelDrag()
{
    m_pressId = -1;
    m_gap = -1;
    if (!m_dragging)
        return;
    m_dragging = false;
    m_scrollTimer->stop();
    m_indicator->hide();
    releaseKeyboard();
    if (m_dragRow)
        m_dragRow->unsetCursor();
}

bool TerminalSessionList::eventFilter(QObject* watched, QEvent* event)
{
    auto* row = qobject_cast<QWidget*>(watched);
    if (!row || row->parentWidget() != viewport())
        return QListWidget::eventFilter(watched, event);

    switch (event->type()) {
    case QEvent::MouseButtonPress: {
        auto* mouse = static_cast<QMouseEvent*>(event);
        if (mouse->button() != Qt::LeftButton) {
            cancelDrag();
            break;
        }
        QListWidgetItem* item = itemAt(row->geometry().center());
        m_pressId = item ? item->data(SessionIdRole).toInt() : -1;
        m_pressPos = mouse->globalPosition().toPoint();
        m_dragRow = row;
        break;
    }
    case QEvent::MouseMove: {
        auto* mouse = static_cast<QMouseEvent*>(event);
        // Unconsumed, a held button would reach the view and drag the
        // selection -- and with it the active terminal -- across the rows.
        if (mouse->buttons() == Qt::NoButton) {
            cancelDrag();
            break;
        }
        const QPoint pos = mouse->globalPosition().toPoint();
        if (!m_dragging && m_pressId >= 0 && (mouse->buttons() & Qt::LeftButton) && count() > 1
            && (pos - m_pressPos).manhattanLength() >= QApplication::startDragDistance()) {
            m_dragging = true;
            // Esc has to arrive here, not in the shell the WebView2 child feeds.
            if (QWindow* handle = window()->windowHandle())
                handle->requestActivate();
            grabKeyboard();
            m_scrollTimer->start();
        }
        if (m_dragging)
            updateDrop(pos);
        return true;
    }
    case QEvent::MouseButtonRelease:
        if (static_cast<QMouseEvent*>(event)->button() == Qt::LeftButton) {
            if (m_dragging)
                updateDrop(static_cast<QMouseEvent*>(event)->globalPosition().toPoint());
            finishDrag();
        }
        return true;
    default:
        break;
    }
    return QListWidget::eventFilter(watched, event);
}

bool TerminalSessionList::event(QEvent* event)
{
    if (event->type() == QEvent::WindowDeactivate || event->type() == QEvent::Hide)
        cancelDrag();
    return QListWidget::event(event);
}

void TerminalSessionList::keyPressEvent(QKeyEvent* event)
{
    if (m_dragging) {
        if (event->key() == Qt::Key_Escape)
            cancelDrag();
        event->accept();
        return;
    }
    QListWidget::keyPressEvent(event);
}

void TerminalSessionList::contextMenuEvent(QContextMenuEvent* event)
{
    event->accept();
    if (m_dragging)
        return;
    const bool keyboard = event->reason() == QContextMenuEvent::Keyboard;
    QListWidgetItem* item = keyboard ? currentItem()
                                     : itemAt(viewport()->mapFromGlobal(event->globalPos()));
    if (!item)
        return;
    const QPoint origin = keyboard ? viewport()->mapToGlobal(visualItemRect(item).center())
                                   : event->globalPos();
    emit sessionMenuRequested(item->data(SessionIdRole).toInt(), origin);
}

void TerminalSessionList::updateDrop(const QPoint& globalPos)
{
    m_lastPos = globalPos;
    const QPoint pos = viewport()->mapFromGlobal(globalPos);
    m_gap = -1;
    if (count() > 0 && viewport()->rect().contains(pos)) {
        m_gap = 0;
        while (m_gap < count() && visualItemRect(item(m_gap)).center().y() < pos.y())
            ++m_gap;
    }
    if (m_dragRow)
        m_dragRow->setCursor(m_gap < 0 ? Qt::ForbiddenCursor : Qt::ClosedHandCursor);
    if (m_gap < 0) {
        m_indicator->hide();
        return;
    }
    const int y = m_gap < count() ? visualItemRect(item(m_gap)).top()
                                  : visualItemRect(item(count() - 1)).bottom() + 1;
    m_indicator->setGeometry(0, qBound(0, y - kIndicatorHeight / 2,
                                       viewport()->height() - kIndicatorHeight),
                             viewport()->width(), kIndicatorHeight);
    m_indicator->show();
    m_indicator->raise();
}

void TerminalSessionList::finishDrag()
{
    const int id = m_pressId;
    const int gap = m_dragging ? m_gap : -1;
    cancelDrag();
    if (gap < 0)
        return;
    for (int from = 0; from < count(); ++from) {
        if (item(from)->data(SessionIdRole).toInt() != id)
            continue;
        // The gap counts the dragged row itself.
        const int to = gap > from ? gap - 1 : gap;
        if (to != from)
            emit reorderRequested(id, to);
        return;
    }
}

void TerminalSessionList::autoScroll()
{
    const int y = viewport()->mapFromGlobal(m_lastPos).y();
    const int step = y >= 0 && y < kScrollMargin ? -kScrollStep
        : y < viewport()->height() && y >= viewport()->height() - kScrollMargin ? kScrollStep
        : 0;
    if (!step)
        return;
    verticalScrollBar()->setValue(verticalScrollBar()->value() + step);
    updateDrop(m_lastPos);
}

namespace TerminalSessionMenu {

void populate(QMenu& menu, int sessionId, const Actions& actions,
              const QKeySequence& renameShortcut, const QIcon& closeIcon)
{
    const auto add = [&](const char* text, const std::function<void(int)>& run,
                         const QKeySequence& shortcut = {}) {
        QAction* action = menu.addAction(QCoreApplication::translate("TerminalPanel", text));
        // Display only: the menu is transient, so this binds nothing.
        action->setShortcut(shortcut);
        QObject::connect(action, &QAction::triggered, &menu, [run, sessionId] {
            if (run)
                run(sessionId);
        });
        return action;
    };
    add(QT_TRANSLATE_NOOP("TerminalPanel", "Copy"), actions.copy,
        QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_C));
    add(QT_TRANSLATE_NOOP("TerminalPanel", "Paste"), actions.paste,
        QKeySequence(Qt::CTRL | Qt::Key_V));
    add(QT_TRANSLATE_NOOP("TerminalPanel", "Select All"), actions.selectAll);
    menu.addSeparator();
    add(QT_TRANSLATE_NOOP("TerminalPanel", "Clear"), actions.clear);
    menu.addSeparator();
    add(QT_TRANSLATE_NOOP("TerminalPanel", "Rename Terminal"), actions.rename, renameShortcut);
    menu.addSeparator();
    add(QT_TRANSLATE_NOOP("TerminalPanel", "Close Terminal"), actions.close)->setIcon(closeIcon);
}

} // namespace TerminalSessionMenu
