#include "RowHoverFade.h"
#include "Motion.h"

#include <QAbstractItemView>
#include <QCursor>
#include <QDragMoveEvent>
#include <QEasingCurve>
#include <QEnterEvent>
#include <QHoverEvent>
#include <QMouseEvent>
#include <QScrollBar>

#include <utility>

namespace {
constexpr int kFrameMs = 16;
}

RowHoverFade::RowHoverFade(QAbstractItemView* view)
    : QObject(view)
    , m_view(view)
{
    m_timer.setInterval(kFrameMs);
    m_timer.setTimerType(Qt::PreciseTimer);
    connect(&m_timer, &QTimer::timeout, this, [this] { tick(); });
    // Rows passing under a resting cursor would otherwise leave a fading trail.
    for (QScrollBar* bar : { view->verticalScrollBar(), view->horizontalScrollBar() })
        connect(bar, &QScrollBar::valueChanged, this, [this] { m_snap = true; });
    view->viewport()->setAttribute(Qt::WA_Hover);
    view->viewport()->installEventFilter(this);
}

qreal RowHoverFade::level(const QModelIndex& index) const
{
    const QModelIndex row = index.siblingAtColumn(0);
    for (const Row& entry : m_rows) {
        if (entry.index == row)
            return entry.level;
    }
    return 0.0;
}

void RowHoverFade::resync()
{
    if (!m_hasPosition)
        return;
    m_snap = true;
    setPosition(m_view->viewport()->mapFromGlobal(QCursor::pos()));
}

bool RowHoverFade::eventFilter(QObject*, QEvent* event)
{
    switch (event->type()) {
    case QEvent::Enter:
        setPosition(static_cast<QEnterEvent*>(event)->position());
        break;
    case QEvent::MouseMove:
        setPosition(static_cast<QMouseEvent*>(event)->position());
        break;
    case QEvent::HoverEnter:
    case QEvent::HoverMove:
        setPosition(static_cast<QHoverEvent*>(event)->position());
        break;
    case QEvent::DragEnter:
    case QEvent::DragMove:
        m_dragging = true;
        setPosition(static_cast<QDragMoveEvent*>(event)->position());
        break;
    case QEvent::Leave:
    case QEvent::HoverLeave:
    case QEvent::DragLeave:
    case QEvent::Drop: {
        QWidget* viewport = m_view->viewport();
        // A row's own action button lies inside the viewport; moving onto it
        // does not leave the row.
        if (event->type() == QEvent::Leave
            && viewport->childAt(viewport->mapFromGlobal(QCursor::pos())))
            break;
        m_dragging = false;
        m_hasPosition = false;
        retarget();
        break;
    }
    case QEvent::Paint:
        // Scrolling, expanding and model changes move rows under a resting
        // cursor without any mouse event.
        retarget();
        break;
    case QEvent::Hide:
        clear();
        break;
    default:
        break;
    }
    return false;
}

void RowHoverFade::setPosition(const QPointF& position)
{
    m_position = position.toPoint();
    m_hasPosition = true;
    retarget();
}

// Never repaints synchronously: it also runs from inside the viewport's paint.
void RowHoverFade::retarget()
{
    QModelIndex hovered;
    if (m_hasPosition && (m_dragging || m_view->viewport()->underMouse()))
        hovered = m_view->indexAt(m_position).siblingAtColumn(0);

    bool snap = std::exchange(m_snap, false);
    // A rebuilt list (pin, clear, refresh) must not fade its hover in again.
    snap |= m_rows.removeIf([](const Row& row) { return !row.index.isValid(); }) > 0;

    const bool animate = Motion::enabled();
    bool found = false;
    bool pending = false;
    for (Row& row : m_rows) {
        const qreal target = row.index == hovered ? 1.0 : 0.0;
        found |= target > 0.0;
        if (target != row.to) {
            row.from = row.level;
            row.to = target;
            row.clock.restart();
        }
        if ((snap || !animate) && row.level != row.to) {
            row.level = row.to;
            m_repaint = true;
        }
        pending |= row.level != row.to;
    }
    if (!found && hovered.isValid()) {
        Row row;
        row.index = hovered;
        row.to = 1.0;
        row.level = snap || !animate ? 1.0 : 0.0;
        row.clock.start();
        m_repaint |= row.level == row.to;
        pending |= row.level != row.to;
        m_rows.append(row);
    }
    if ((pending || m_repaint) && !m_timer.isActive())
        m_timer.start();
}

void RowHoverFade::tick()
{
    if (m_rows.removeIf([](const Row& row) { return !row.index.isValid(); }) > 0)
        m_snap = true;

    const QEasingCurve curve(QEasingCurve::OutCubic);
    const bool animate = Motion::enabled();
    const bool repaint = std::exchange(m_repaint, false);
    bool pending = false;
    for (Row& row : m_rows) {
        if (row.level != row.to) {
            const int length = row.to > row.from ? Motion::HoverInMs : Motion::HoverOutMs;
            const qreal t = animate ? qMin(1.0, qreal(row.clock.elapsed()) / length) : 1.0;
            row.level = t >= 1.0 ? row.to : row.from + (row.to - row.from) * curve.valueForProgress(t);
            updateRow(row.index);
        } else if (repaint) {
            updateRow(row.index);
        }
        pending |= row.level != row.to;
    }
    m_rows.removeIf([](const Row& row) { return row.to == 0.0 && row.level == 0.0; });
    if (!pending)
        m_timer.stop();
}

void RowHoverFade::updateRow(const QModelIndex& index)
{
    const QRect rect = m_view->visualRect(index);
    if (rect.isValid())
        m_view->viewport()->update(0, rect.y(), m_view->viewport()->width(), rect.height());
}

void RowHoverFade::clear()
{
    m_timer.stop();
    m_rows.clear();
    m_hasPosition = false;
    m_dragging = false;
    m_snap = false;
    m_repaint = false;
}
