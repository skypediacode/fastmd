#pragma once

// The "borderless native window" primitives shared by every FastMD top-level
// that suppresses the OS caption and paints its own instead: MainWindow's
// custom title bar and DetachedTerminalWindow's terminal header.
//
// The technique is deliberately *not* Qt::FramelessWindowHint. WS_CAPTION and
// WS_THICKFRAME stay set -- so DWM keeps the drop shadow, the Win11 rounded
// corners, Aero Snap, Win+Arrow, the system menu, and taskbar/Alt+Tab
// behavior -- and only the reserved non-client *rectangle* is shrunk via
// WM_NCCALCSIZE so no space is left for a caption. Everything the caption used
// to provide (drag, double-click, resize cursors) comes back through
// WM_NCHITTEST, which is what the pure helpers below classify.
//
// The classification is pure and lives here rather than in either window so a
// single authority can be regression-tested without a GUI (see
// tests/NativeWindowFrameTest.cpp).

#include <QPoint>
#include <QRect>
#include <QtGlobal>

namespace NativeWindowFrame {

enum class ResizeEdge {
    None,
    Left, Right, Top, Bottom,
    TopLeft, TopRight, BottomLeft, BottomRight
};

// `windowRect` is the window rect in physical screen pixels, with width/height
// exclusive of the far edge exactly as GetWindowRect reports it (x = left,
// x + width = right). `frameX`/`frameY` are the resize-border thicknesses.
// Returns None for any point that is not inside a border band.
ResizeEdge hitTestResizeBorder(const QRect& windowRect, int frameX, int frameY,
                               const QPoint& screenPos);

// Drops the vertical component of a top edge, leaving the horizontal one
// intact. Used where the top resize band overlaps an interactive title-bar
// control: Windows itself gives the caption buttons priority over HTTOP, so a
// custom caption has to do the same or its buttons lose their top rows.
ResizeEdge withoutTopEdge(ResizeEdge edge);

// Where a maximized window's top resize border goes. Windows places a
// maximized window `frameY` beyond the work area on every side, and the
// removed caption is no longer there to absorb the top one.
//   NonClient: inset the client area by it, so the client starts on the
//              monitor edge.
//   Client:    keep it in the client area, off-screen; the window pads its own
//              content down by maximizedTopPadding() instead. Windows clips a
//              maximized window to its monitor, so the strip never shows.
// MainWindow uses Client: DWM's open animation for a window shown maximized
// (SW_SHOWMAXIMIZED from hidden, i.e. every maximized launch) lands its last
// frame roughly (caption height - top inset) px too high when the client top
// is inset by anything but zero or a full standard caption, and the window
// then visibly snaps down into place. A zero inset animates to the real
// position.
enum class MaximizedTopBorder { NonClient, Client };

struct Insets {
    int left = 0;
    int top = 0;
    int right = 0;
    int bottom = 0;
};

// The amounts WM_NCCALCSIZE shrinks the proposed window rect by. The top edge
// is left alone for a restored window so the custom title bar can paint all
// the way up.
Insets borderlessClientInsets(int frameX, int frameY, bool maximized,
                              MaximizedTopBorder topBorder);

// Logical top padding standing in for a `frameY`-physical-pixel top border
// kept in the client area. Rounded down, so the monitor's top physical row
// always falls inside the content (the title bar keeps Fitts' law); the
// content sits less than one logical pixel high, inside the off-screen strip.
int maximizedTopPadding(int frameY, qreal devicePixelRatio);

#ifdef Q_OS_WIN
// HWND/NCCALCSIZE_PARAMS are passed as void* so <windows.h> stays out of this
// header (it is included by widgets that must not pull it in transitively).

// SM_CXFRAME/SM_CYFRAME + SM_CXPADDEDBORDER at the window's current DPI. These
// are the *invisible* resize borders Windows 10/11 place outside the visible
// window edge, which is why shrinking the non-client rect by exactly this much
// lands the client area on the visible edges.
int frameThicknessX(void* hwnd);
int frameThicknessY(void* hwnd);

// Whether the window's placement is maximized. Already true inside the
// WM_NCCALCSIZE of a maximize, and false again inside that of a restore.
bool isMaximized(void* hwnd);

// Shrinks an in-flight WM_NCCALCSIZE (wParam == TRUE) rect by
// borderlessClientInsets(), leaving no room for a caption.
void applyBorderlessNcCalcSize(void* hwnd, void* ncCalcSizeParams,
                               MaximizedTopBorder topBorder = MaximizedTopBorder::NonClient);

// HTLEFT/HTTOPRIGHT/... for an edge, or HTNOWHERE for None.
int hitTestCodeForEdge(ResizeEdge edge);

// IDC_SIZENS/IDC_SIZENWSE/... for an edge, or nullptr for None.
const wchar_t* cursorForEdge(ResizeEdge edge);
#endif

} // namespace NativeWindowFrame
