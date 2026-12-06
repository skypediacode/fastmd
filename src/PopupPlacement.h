#pragma once

#include <QPoint>
#include <QRect>
#include <QSize>
#include <QtGlobal>

namespace PopupPlacement {

// Top-left for a popup of `size` shown under `anchor`, all in Qt's logical
// global coordinates (the same space as QScreen::availableGeometry(), so
// fractional scaling and secondary monitors need no conversion). It opens below
// and left-aligned to the anchor, flips above when the bottom would clip, and
// is finally clamped inside `available`.
inline QPoint below(const QRect& anchor, const QSize& size, const QRect& available)
{
    int x = anchor.left();
    int y = anchor.top() + anchor.height();
    if (y + size.height() > available.top() + available.height()) {
        const int above = anchor.top() - size.height();
        y = above >= available.top() ? above
                                     : available.top() + available.height() - size.height();
    }
    if (x + size.width() > available.left() + available.width())
        x = available.left() + available.width() - size.width();
    return QPoint(qMax(x, available.left()), qMax(y, available.top()));
}

}
