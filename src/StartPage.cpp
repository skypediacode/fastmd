#include "StartPage.h"

#include "ApplicationTheme.h"
#include "FileDropOverlay.h"
#include "IconHelper.h"
#include "Motion.h"
#include "RecentHistory.h"
#include "RowHoverFade.h"
#include "ThemePalette.h"

#include <QAbstractButton>
#include <QAction>
#include <QCheckBox>
#include <QCursor>
#include <QDesktopServices>
#include <QDir>
#include <QDragEnterEvent>
#include <QFileInfo>
#include <QGridLayout>
#include <QHelpEvent>
#include <QKeyEvent>
#include <QLabel>
#include <QListWidget>
#include <QLocale>
#include <QMenu>
#include <QMimeData>
#include <QMouseEvent>
#include <QPainter>
#include <QScrollArea>
#include <QScrollBar>
#include <QSignalBlocker>
#include <QStyledItemDelegate>
#include <QToolButton>
#include <QToolTip>
#include <QUrl>
#include <QVariantAnimation>
#include <QVBoxLayout>
#include <QWheelEvent>
#include <QtMath>
#include <functional>

namespace {
enum Role { Path = Qt::UserRole, Kind, Accessed, Pinned };
enum class ItemKind { Folder, Document, Pdf, Image, Web };

// Row geometry, in logical px. The icon column starts IconLeft px into the row
// (inside the RowInset rounded fill); headings, empty messages and the startup
// checkbox share that edge so the page reads as one column of text.
constexpr int kIconLeft = ThemeCard::RowInset + 10;
constexpr int kIconSize = 20;
constexpr int kTextLeft = kIconLeft + kIconSize + 12;
constexpr int kPinBox = 28;
constexpr int kPinRight = ThemeCard::RowInset + 6;
constexpr int kTimeMinRowWidth = 380;
constexpr int kTwoColumnWidth = 760;
constexpr int kMaxContentWidth = 1050;
constexpr int kRowHeight = 48;
constexpr int kActionHeight = 64;
constexpr int kActionPadX = 16;
constexpr int kActionPadY = 11;
constexpr int kActionIconSize = 22;
constexpr int kActionIconGap = 8;
constexpr int kActionLabelSize = 14;

// Every Start Page dimension above is a 100% value; zoom multiplies them all,
// so text, icons, rows and spacing keep their proportions at any level.
int scaled(int value, double scale)
{
    return qRound(value * scale);
}

ItemKind fileKind(const QString& suffix)
{
    const QString ext = suffix.toLower();
    if (ext == QStringLiteral("pdf"))
        return ItemKind::Pdf;
    if (ext == QStringLiteral("svg") || ext == QStringLiteral("png") || ext == QStringLiteral("jpg")
        || ext == QStringLiteral("jpeg") || ext == QStringLiteral("webp") || ext == QStringLiteral("gif")
        || ext == QStringLiteral("bmp") || ext == QStringLiteral("ico") || ext == QStringLiteral("tiff"))
        return ItemKind::Image;
    if (ext == QStringLiteral("html") || ext == QStringLiteral("htm"))
        return ItemKind::Web;
    return ItemKind::Document;
}

// History is never probed and shell icons are never loaded for it, so the
// icons are Material glyphs tinted the way the Workspace's native icons read:
// amber folders, accent-blue documents, a red PDF.
void paintKindIcon(QPainter* painter, const QRect& box, ItemKind kind, bool dark)
{
    QChar glyph(0xe873);
    QColor color = ThemePalette::color(ThemePalette::Accent, dark);
    switch (kind) {
    case ItemKind::Folder:
        glyph = QChar(0xe2c7);
        color = dark ? QColor(0xE8, 0xB4, 0x4C) : QColor(0xDC, 0xA0, 0x2A);
        break;
    case ItemKind::Pdf:
        glyph = QChar(0xe415);
        color = dark ? QColor(0xF1, 0x70, 0x7A) : QColor(0xD1, 0x34, 0x38);
        break;
    case ItemKind::Image:
        glyph = QChar(0xe3f4);
        break;
    case ItemKind::Web:
        glyph = QChar(0xe86f);
        break;
    case ItemKind::Document:
        break;
    }
    IconHelper::materialIcon(glyph, color).paint(painter, box);
}

// 12px metadata under 13px names, in proportion at any zoom level.
QFont secondaryFont(const QFont& base)
{
    QFont font = base;
    if (base.pixelSize() > 0)
        font.setPixelSize(qMax(6, qRound(base.pixelSize() * 12.0 / 13.0)));
    else
        font.setPointSizeF(qMax(5.0, base.pointSizeF() * 12.0 / 13.0));
    return font;
}

// Greedy word wrap; a single word wider than the line is left whole.
QString wrapWords(const QString& text, const QFontMetrics& metrics, int width)
{
    QString result;
    QString line;
    for (const QString& word : text.split(QLatin1Char(' '))) {
        const QString longer = line.isEmpty() ? word : line + QLatin1Char(' ') + word;
        if (!line.isEmpty() && metrics.horizontalAdvance(longer) > width) {
            result += line + QLatin1Char('\n');
            line = word;
        } else {
            line = longer;
        }
    }
    return result + line;
}

QRect pinRect(const QRect& row, double scale)
{
    const int box = scaled(kPinBox, scale);
    return QRect(row.right() - scaled(kPinRight, scale) - box + 1, row.center().y() - box / 2 + 1,
                 box, box);
}
}

namespace StartPageDetail {

class RecentRow final : public QStyledItemDelegate {
public:
    using QStyledItemDelegate::QStyledItemDelegate;

    int hoveredPinRow = -1;
    double scale = 1.0;
    const RowHoverFade* hoverFade = nullptr;

    int px(int value) const { return scaled(value, scale); }

    QSize sizeHint(const QStyleOptionViewItem& option, const QModelIndex&) const override
    {
        const QFontMetrics detail(secondaryFont(option.font));
        return {0, qMax(px(kRowHeight), option.fontMetrics.height() + detail.height() + px(16))};
    }

    void paint(QPainter* painter, const QStyleOptionViewItem& option,
               const QModelIndex& index) const override
    {
        const bool dark = ApplicationTheme::isDark();
        const QRect row = option.rect;
        const auto* view = qobject_cast<const QAbstractItemView*>(option.widget);
        const bool focusedView = view && view->hasFocus();
        const bool current = focusedView && view->currentIndex() == index;
        const qreal hover = hoverFade->level(index);
        const bool hovered = hover > 0.0;
        const bool pinned = index.data(Pinned).toBool();
        const QColor text = ThemePalette::color(ThemePalette::Text, dark);
        const QColor secondary = ThemePalette::color(ThemePalette::TextSecondary, dark);

        painter->save();
        painter->setClipRect(row);
        ThemeCard::paintRow(*painter, row, dark, current, hovered, true, hover);

        const int middle = row.top() + row.height() / 2;
        const int iconSize = px(kIconSize);
        paintKindIcon(painter, QRect(row.x() + px(kIconLeft), middle - iconSize / 2, iconSize, iconSize),
                      ItemKind(index.data(Kind).toInt()), dark);

        const QRect pin = pinRect(row, scale);
        if (pinned || hovered || current) {
            painter->save();
            // The unpinned pin is a hover affordance and fades with the row.
            if (!pinned && !current)
                painter->setOpacity(hover);
            if (index.row() == hoveredPinRow) {
                painter->setRenderHint(QPainter::Antialiasing, true);
                painter->setPen(Qt::NoPen);
                painter->setBrush(ThemePalette::color(ThemePalette::Active, dark));
                const qreal radius = ThemeCard::ControlRadius * scale;
                painter->drawRoundedRect(QRectF(pin), radius, radius);
            }
            const QIcon icon = pinned ? IconHelper::materialIcon(QChar(0xf10d), text)
                                      : IconHelper::materialIconOutlined(QChar(0xf10d), secondary);
            const int inset = px(6);
            icon.paint(painter, pin.adjusted(inset, inset, -inset, -inset));
            painter->restore();
        }

        const QFont nameFont = option.font;
        const QFont detailFont = secondaryFont(nameFont);
        const QFontMetrics nameMetrics(nameFont);
        const QFontMetrics detailMetrics(detailFont);
        const int left = row.x() + px(kTextLeft);
        const int right = pin.left() - px(8);
        const int gap = px(2);
        const int blockHeight = nameMetrics.height() + gap + detailMetrics.height();
        const int top = row.top() + (row.height() - blockHeight + 1) / 2;
        QRect name(left, top, qMax(0, right - left), nameMetrics.height());
        const QRect detail(left, name.bottom() + 1 + gap, name.width(), detailMetrics.height());

        const QDateTime accessed = index.data(Accessed).toDateTime();
        if (accessed.isValid() && row.width() >= px(kTimeMinRowWidth)) {
            const QString time = QLocale().toString(accessed.toLocalTime(), QLocale::ShortFormat);
            const int timeWidth = detailMetrics.horizontalAdvance(time);
            painter->setFont(detailFont);
            painter->setPen(secondary);
            const QRect timeBox(name.right() - timeWidth + 1, name.top(), timeWidth, name.height());
            painter->drawText(timeBox, Qt::AlignRight | Qt::AlignVCenter, time);
            name.setRight(timeBox.left() - px(16));
        }
        painter->setFont(nameFont);
        painter->setPen(text);
        painter->drawText(name, Qt::AlignLeft | Qt::AlignVCenter,
                          nameMetrics.elidedText(index.data().toString(), Qt::ElideRight, name.width()));
        const QString location = index.data(Qt::StatusTipRole).toString();
        if (!location.isEmpty() && detail.width() > 0) {
            painter->setFont(detailFont);
            painter->setPen(secondary);
            painter->drawText(detail, Qt::AlignLeft | Qt::AlignVCenter,
                              detailMetrics.elidedText(location, Qt::ElideMiddle, detail.width()));
        }
        painter->restore();
    }
};

class RecentList final : public QListWidget {
public:
    RecentList(RecentHistory* history, bool folders, QWidget* parent)
        : QListWidget(parent), m_history(history), m_folders(folders), m_row(new RecentRow(this))
    {
        setObjectName(QStringLiteral("startPageList"));
        setItemDelegate(m_row);
        setMouseTracking(true);
        setFrameShape(QFrame::NoFrame);
        setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
        viewport()->setAutoFillBackground(false);
        viewport()->setCursor(Qt::PointingHandCursor);
        m_hover = new RowHoverFade(this);
        m_row->hoverFade = m_hover;
        connect(this, &QListWidget::itemClicked, this, [this](QListWidgetItem* item) {
            open(item);
        });
    }

    void refresh()
    {
        const QString current = currentItem() ? currentItem()->data(Path).toString() : QString();
        const int previousRow = currentRow();
        clear();
        for (const auto& entry : m_history->displayEntries()) {
            const QFileInfo info(entry.path);
            const QString title = info.fileName().isEmpty() ? entry.path : info.fileName();
            const QString nativePath = QDir::toNativeSeparators(entry.path);
            auto* item = new QListWidgetItem(title, this);
            item->setData(Path, entry.path);
            item->setData(Kind, int(m_folders ? ItemKind::Folder : fileKind(info.suffix())));
            item->setData(Accessed, entry.accessed);
            item->setData(Pinned, entry.pinned);
            item->setStatusTip(info.fileName().isEmpty() ? QString() : QDir::toNativeSeparators(info.path()));
            item->setToolTip(nativePath.toHtmlEscaped().prepend(QStringLiteral("<qt>")).append(QStringLiteral("</qt>")));
            item->setData(Qt::AccessibleTextRole, entry.pinned
                ? StartPageWidget::tr("%1 (pinned)").arg(nativePath) : nativePath);
            if (entry.path == current)
                setCurrentItem(item);
        }
        if (currentRow() < 0 && previousRow >= 0 && count() > 0)
            setCurrentRow(qMin(previousRow, count() - 1));
        m_row->hoveredPinRow = -1;
        updateHeight();
    }

    std::function<void(const QString&)> openPath;

    void resyncHover()
    {
        setHoveredPin(underMouse() || m_row->hoveredPinRow >= 0
            ? pinRowAt(viewport()->mapFromGlobal(QCursor::pos())) : -1);
        m_hover->resync();
    }

    void setScale(double scale)
    {
        if (qFuzzyCompare(m_row->scale, scale))
            return;
        m_row->scale = scale;
        doItemsLayout();
        updateHeight();
        viewport()->update();
    }

protected:
    void keyPressEvent(QKeyEvent* event) override
    {
        if ((event->key() == Qt::Key_Return || event->key() == Qt::Key_Enter) && currentItem()) {
            open(currentItem());
            return;
        }
        QListWidget::keyPressEvent(event);
    }

    void mouseMoveEvent(QMouseEvent* event) override
    {
        QListWidget::mouseMoveEvent(event);
        setHoveredPin(pinRowAt(event->position().toPoint()));
    }

    void leaveEvent(QEvent* event) override
    {
        QListWidget::leaveEvent(event);
        setHoveredPin(-1);
    }

    void mouseReleaseEvent(QMouseEvent* event) override
    {
        const QPoint pos = event->position().toPoint();
        QListWidgetItem* item = itemAt(pos);
        if (event->button() == Qt::LeftButton && item && pinRect(visualItemRect(item), m_row->scale).contains(pos)) {
            m_history->setPinned(item->data(Path).toString(), !item->data(Pinned).toBool());
            return;
        }
        QListWidget::mouseReleaseEvent(event);
    }

    bool viewportEvent(QEvent* event) override
    {
        if (event->type() == QEvent::ToolTip) {
            auto* help = static_cast<QHelpEvent*>(event);
            const int row = pinRowAt(help->pos());
            if (row >= 0) {
                QToolTip::showText(help->globalPos(), item(row)->data(Pinned).toBool()
                    ? StartPageWidget::tr("Unpin") : StartPageWidget::tr("Pin"), viewport(),
                    pinRect(visualItemRect(item(row)), m_row->scale));
                return true;
            }
        }
        return QListWidget::viewportEvent(event);
    }

    void focusInEvent(QFocusEvent* event) override
    {
        QListWidget::focusInEvent(event);
        if (currentRow() < 0 && count() > 0)
            setCurrentRow(0);
        viewport()->update();
    }

    void focusOutEvent(QFocusEvent* event) override
    {
        QListWidget::focusOutEvent(event);
        viewport()->update();
    }

    void contextMenuEvent(QContextMenuEvent* event) override
    {
        QListWidgetItem* item = event->reason() == QContextMenuEvent::Keyboard
            ? currentItem() : itemAt(viewport()->mapFromGlobal(event->globalPos()));
        if (!item)
            return;
        const QString path = item->data(Path).toString();
        const bool pinned = item->data(Pinned).toBool();
        QMenu menu(this);
        menu.addAction(pinned ? StartPageWidget::tr("Unpin") : StartPageWidget::tr("Pin"), this,
                       [this, path, pinned] { m_history->setPinned(path, !pinned); });
        menu.addAction(StartPageWidget::tr("Remove from Recent"), this,
                       [this, path] { m_history->remove(path); });
        if (!m_folders)
            menu.addAction(StartPageWidget::tr("Open Containing Folder"), this, [path] {
                QDesktopServices::openUrl(QUrl::fromLocalFile(QFileInfo(path).absolutePath()));
            });
        const QPoint anchor = viewport()->mapToGlobal(visualItemRect(item).center());
        menu.exec(event->reason() == QContextMenuEvent::Keyboard ? anchor : event->globalPos());
    }

    void changeEvent(QEvent* event) override
    {
        QListWidget::changeEvent(event);
        if (event->type() == QEvent::FontChange || event->type() == QEvent::StyleChange)
            updateHeight();
    }

private:
    int pinRowAt(const QPoint& pos) const
    {
        QListWidgetItem* hit = itemAt(pos);
        return hit && pinRect(visualItemRect(hit), m_row->scale).contains(pos) ? row(hit) : -1;
    }

    void setHoveredPin(int row)
    {
        if (m_row->hoveredPinRow == row)
            return;
        m_row->hoveredPinRow = row;
        viewport()->update();
    }

    void updateHeight()
    {
        if (count() > 0)
            setFixedHeight(count() * sizeHintForRow(0) + 2 * frameWidth());
    }

    void open(QListWidgetItem* item)
    {
        openPath(item->data(Path).toString());
    }

    RecentHistory* m_history;
    bool m_folders;
    RecentRow* m_row;
    RowHoverFade* m_hover = nullptr;
};

// A Start Page quick action: icon and label centred together, the shortcut in
// the tooltip. Painted rather than styled because the global QToolButton QSS
// would impose toolbar metrics. The button only triggers an existing QAction.
class QuickActionButton final : public QAbstractButton {
public:
    QuickActionButton(QAction* action, const QString& label, const QString& tipLabel, QChar glyph,
                      bool accent, QWidget* parent)
        : QAbstractButton(parent), m_action(action), m_tipLabel(tipLabel), m_glyph(glyph), m_accent(accent)
    {
        setObjectName(QStringLiteral("startPageAction"));
        setText(label);
        setAttribute(Qt::WA_Hover);
        setCursor(Qt::PointingHandCursor);
        // Mouse clicks do not take focus, so the accent focus border only
        // appears for keyboard navigation.
        setFocusPolicy(Qt::TabFocus);
        setAccessibleName(label);
        // The grid shares the width equally, whatever each label measures.
        setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
        connect(this, &QAbstractButton::clicked, action, &QAction::trigger);
        connect(action, &QAction::changed, this, &QuickActionButton::syncAction);
        syncAction();
    }

    void setScale(double scale)
    {
        m_scale = scale;
        update();
    }

    // The page scrolled under a resting cursor: follow it without a fade.
    void resyncHover()
    {
        if (m_hoverFade)
            m_hoverFade->stop();
        const bool over = underMouse() && rect().contains(mapFromGlobal(QCursor::pos()));
        const qreal hover = over ? 1.0 : 0.0;
        if (m_hover != hover) {
            m_hover = hover;
            update();
        }
    }

    // Width that keeps the icon and label on one line.
    int naturalWidth() const
    {
        // Fractional advances, rounded up, so the label never wraps at the
        // width the button asked for.
        const qreal label = QFontMetricsF(labelFont()).horizontalAdvance(text());
        return qCeil(label) + decorationWidth() + 2 * px(kActionPadX);
    }

    // Height needed at the given width, counting a wrapped label.
    int heightFor(int width) const
    {
        return qMax(px(kActionHeight), labelSize(width).height() + 2 * px(kActionPadY));
    }

    QSize sizeHint() const override { return {naturalWidth(), heightFor(naturalWidth())}; }
    QSize minimumSizeHint() const override { return {px(kActionHeight), px(kActionHeight)}; }

protected:
    void paintEvent(QPaintEvent*) override
    {
        const bool dark = ApplicationTheme::isDark();
        const bool enabled = isEnabled();
        const qreal hover = enabled ? m_hover : 0.0;
        const bool pressed = enabled && isDown();
        QColor accent = ThemePalette::color(ThemePalette::Accent, dark);

        QColor fill = Qt::transparent;
        QColor border = ThemePalette::color(ThemePalette::Border, dark);
        if (m_accent && enabled) {
            fill = accent;
            const qreal rest = dark ? 0.14 : 0.08;
            const qreal over = dark ? 0.20 : 0.14;
            fill.setAlphaF(float(pressed ? 0.24 : rest + (over - rest) * hover));
            border = accent;
            border.setAlphaF(dark ? 0.45 : 0.35);
        } else if (pressed) {
            fill = ThemePalette::color(ThemePalette::Active, dark);
        } else if (hover > 0.0) {
            fill = ThemePalette::color(ThemePalette::RowHover, dark);
            fill.setAlphaF(float(hover));
        }
        if (hasFocus())
            border = accent;

        QPainter painter(this);
        ThemeCard::paintRounded(painter, rect(), fill, border, ThemeCard::ButtonRadius * m_scale);

        const QColor textColor = ThemePalette::color(enabled ? ThemePalette::Text : ThemePalette::Disabled, dark);
        const QColor secondary = ThemePalette::color(enabled ? ThemePalette::TextSecondary
                                                             : ThemePalette::Disabled, dark);
        const QSize label = labelSize(width());
        const int iconSize = px(kActionIconSize);
        const int gap = px(kActionIconGap);
        const int top = (height() - label.height() + 1) / 2;
        const int middle = top + label.height() / 2;
        const int left = qMax(0, (width() - decorationWidth() - label.width()) / 2);
        const QRect iconBox(left, middle - iconSize / 2, iconSize, iconSize);
        IconHelper::materialIconOutlined(m_glyph, !enabled ? secondary : m_accent ? accent : secondary)
            .paint(&painter, iconBox);

        const int labelLeft = left + iconSize + gap;
        painter.setFont(labelFont());
        painter.setPen(textColor);
        painter.drawText(QRect(labelLeft, top, label.width(), label.height()),
                         Qt::AlignCenter | Qt::TextWordWrap, text());
    }

    void keyPressEvent(QKeyEvent* event) override
    {
        if ((event->key() == Qt::Key_Return || event->key() == Qt::Key_Enter) && event->modifiers() == Qt::NoModifier) {
            click();
            return;
        }
        QAbstractButton::keyPressEvent(event);
    }

    void enterEvent(QEnterEvent* event) override
    {
        QAbstractButton::enterEvent(event);
        fadeHover(1.0);
    }

    void leaveEvent(QEvent* event) override
    {
        QAbstractButton::leaveEvent(event);
        fadeHover(0.0);
    }

    void hideEvent(QHideEvent* event) override
    {
        QAbstractButton::hideEvent(event);
        if (m_hoverFade)
            m_hoverFade->stop();
        m_hover = 0.0;
    }

    void changeEvent(QEvent* event) override
    {
        QAbstractButton::changeEvent(event);
        if (event->type() == QEvent::StyleChange || event->type() == QEvent::PaletteChange)
            update();
    }

private:
    int px(int value) const { return scaled(value, m_scale); }

    void fadeHover(qreal target)
    {
        if (!m_hoverFade) {
            m_hoverFade = new QVariantAnimation(this);
            m_hoverFade->setEasingCurve(QEasingCurve::OutCubic);
            connect(m_hoverFade, &QVariantAnimation::valueChanged, this, [this](const QVariant& value) {
                m_hover = value.toReal();
                update();
            });
        }
        // Stop first: a reversal before the first frame must cancel the fade.
        m_hoverFade->stop();
        const int duration = Motion::duration(target > m_hover ? Motion::HoverInMs : Motion::HoverOutMs);
        if (duration == 0 || target == m_hover) {
            m_hover = target;
            update();
            return;
        }
        m_hoverFade->setDuration(duration);
        m_hoverFade->setStartValue(m_hover);
        m_hoverFade->setEndValue(target);
        m_hoverFade->start();
    }

    // Icon and gap before the label.
    int decorationWidth() const
    {
        return px(kActionIconSize) + px(kActionIconGap);
    }

    // The label's box at the given button width: one line when it fits,
    // otherwise wrapped at word boundaries.
    QSize labelSize(int width) const
    {
        const QFontMetricsF metrics(labelFont());
        const int room = qMax(1, width - 2 * px(8) - decorationWidth());
        const int natural = qCeil(metrics.horizontalAdvance(text()));
        if (natural <= room)
            return {natural, qCeil(metrics.height())};
        return metrics.boundingRect(QRectF(0, 0, room, 10000), Qt::TextWordWrap, text()).size().toSize();
    }

    QFont labelFont() const
    {
        QFont face = font();
        face.setFamily(QStringLiteral("Segoe UI"));
        face.setPixelSize(px(kActionLabelSize));
        face.setWeight(QFont::DemiBold);
        return face;
    }

    // "Open File (Ctrl+O)"; Import buttons name what they import as.
    void syncAction()
    {
        const QString keys = m_action->shortcut().toString(QKeySequence::NativeText);
        setEnabled(m_action->isEnabled());
        setToolTip(keys.isEmpty() ? QString() : StartPageWidget::tr("%1 (%2)").arg(m_tipLabel, keys));
        setAccessibleDescription(keys);
        update();
    }

    QAction* m_action;
    QString m_tipLabel;
    QChar m_glyph;
    bool m_accent;
    double m_scale = 1.0;
    QVariantAnimation* m_hoverFade = nullptr;
    qreal m_hover = 0.0;
};
}

using StartPageDetail::QuickActionButton;
using StartPageDetail::RecentList;

namespace {
QStringList localPaths(const QMimeData* mime)
{
    QStringList paths;
    for (const QUrl& url : mime->urls())
        if (url.isLocalFile())
            paths.append(url.toLocalFile());
    return paths;
}
}

int StartPageWidget::normalizedZoom(int percent)
{
    const int bounded = qBound(MinimumZoom, percent, MaximumZoom);
    return MinimumZoom + qRound(double(bounded - MinimumZoom) / ZoomStep) * ZoomStep;
}

int StartPageWidget::steppedZoom(int percent, int steps)
{
    return normalizedZoom(normalizedZoom(percent) + steps * ZoomStep);
}

StartPageWidget::StartPageWidget(RecentHistory* files, RecentHistory* folders,
                                 const StartPageActions& actions, QWidget* parent)
    : QWidget(parent)
{
    setObjectName(QStringLiteral("startPage"));

    auto* frame = new QVBoxLayout(this);
    frame->setContentsMargins(ThemeCard::Inset, ThemeCard::Inset, ThemeCard::Inset, ThemeCard::Inset);
    m_scroll = new QScrollArea(this);
    m_scroll->setObjectName(QStringLiteral("startPageScroll"));
    m_scroll->setWidgetResizable(true);
    m_scroll->setFrameShape(QFrame::NoFrame);
    m_scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_scroll->viewport()->setAutoFillBackground(false);
    frame->addWidget(m_scroll);

    auto* canvas = new QWidget;
    canvas->setObjectName(QStringLiteral("startPageCanvas"));
    m_outer = new QVBoxLayout(canvas);
    m_content = new QWidget(canvas);
    // Fixed height: when the page is taller than the card it must scroll, not
    // squeeze one column's heading row and misalign it with the other's.
    m_content->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    m_contentLayout = new QVBoxLayout(m_content);
    m_contentLayout->setContentsMargins(0, 0, 0, 0);

    // Quick actions come first in reading and Tab order. Their boxes start at
    // RowInset, where the row highlights below start.
    m_actions = new QWidget(m_content);
    m_actionsLayout = new QGridLayout(m_actions);
    m_actionsLayout->setContentsMargins(ThemeCard::RowInset, 0, ThemeCard::RowInset, 0);
    const struct { QAction* action; QString label; QString tip; QChar glyph; bool accent; } quick[] = {
        {actions.newFile, tr("New File"), tr("New File"), QChar(0xe89c), true},
        {actions.openFile, tr("Open File"), tr("Open File"), QChar(0xeaf3), false},
        {actions.openFolder, tr("Open Folder"), tr("Open Folder"), QChar(0xe2c8), false},
        {actions.importFile, tr("Import File"), tr("Import File as Markdown"), QChar(0xe9fc), false},
        {actions.importUrl, tr("Import URL"), tr("Import URL as Markdown"), QChar(0xe157), false},
    };
    for (const auto& entry : quick) {
        if (!entry.action)
            continue;
        auto* button = new QuickActionButton(entry.action, entry.label, entry.tip, entry.glyph,
                                             entry.accent, m_actions);
        m_buttons.append(button);
    }
    m_actions->setVisible(!m_buttons.isEmpty());
    m_contentLayout->addWidget(m_actions);

    m_sections = new QBoxLayout(QBoxLayout::TopToBottom);
    m_contentLayout->addLayout(m_sections);
    m_outer->addWidget(m_content, 0, Qt::AlignHCenter);
    m_outer->addStretch();

    auto addSection = [this](RecentHistory* history, bool isFolder) {
        auto* section = new QWidget(m_content);
        auto* column = new QVBoxLayout(section);
        column->setContentsMargins(0, 0, 0, 0);
        auto* heading = new QHBoxLayout;
        const QString title = isFolder ? tr("Recent Folders") : tr("Recent Files");
        auto* label = new QLabel(title, section);
        label->setObjectName(QStringLiteral("startPageHeading"));
        // The displayed text may be wrapped; this keeps the unbroken title.
        label->setAccessibleName(title);
        heading->addWidget(label, 1, Qt::AlignVCenter);
        auto* clear = new QToolButton(section);
        clear->setObjectName(QStringLiteral("startPageClear"));
        clear->setText(tr("Clear"));
        clear->setAutoRaise(true);
        clear->setCursor(Qt::PointingHandCursor);
        clear->setFocusPolicy(Qt::StrongFocus);
        clear->setAccessibleName(isFolder ? tr("Clear Recent Folders") : tr("Clear Recent Files"));
        clear->setToolTip(tr("Clear unpinned items. Pinned items are kept."));
        heading->addWidget(clear, 0, Qt::AlignVCenter);
        column->addLayout(heading);
        auto* list = new RecentList(history, isFolder, section);
        list->setAccessibleName(title);
        list->openPath = [this, isFolder](const QString& path) {
            if (isFolder)
                emit folderRequested(path);
            else
                emit fileRequested(path);
        };
        column->addWidget(list);
        auto* empty = new QLabel(isFolder ? tr("No recent folders") : tr("No recent files"), section);
        empty->setObjectName(QStringLiteral("startPageEmpty"));
        column->addWidget(empty);
        column->addStretch();
        connect(clear, &QToolButton::clicked, history, &RecentHistory::clear);
        const auto refresh = [history, list, empty, clear] {
            list->refresh();
            list->setVisible(list->count() > 0);
            empty->setVisible(list->count() == 0);
            clear->setEnabled(history->hasUnpinned());
        };
        connect(history, &RecentHistory::changed, section, refresh);
        refresh();
        m_sections->addWidget(section, 1);
        m_sectionParts.append({column, heading, label, clear, empty, list});
    };
    addSection(files, false);
    addSection(folders, true);

    m_startupRow = new QHBoxLayout;
    m_startup = new QCheckBox(tr("Show Start Page on startup"), m_content);
    m_startup->setObjectName(QStringLiteral("startPageStartup"));
    m_startupRow->addWidget(m_startup, 0, Qt::AlignLeft);
    m_startupRow->addStretch();
    m_contentLayout->addLayout(m_startupRow);
    connect(m_startup, &QCheckBox::toggled, this, &StartPageWidget::showOnStartupChanged);
    m_scroll->setWidget(canvas);

    // The page scrolls, not the lists, so their hover state must be told.
    connect(m_scroll->verticalScrollBar(), &QScrollBar::valueChanged, this, [this] {
        for (const auto& part : std::as_const(m_sectionParts))
            part.list->resyncHover();
        for (QuickActionButton* button : std::as_const(m_buttons))
            button->resyncHover();
    });

    // Ctrl+Wheel must zoom wherever the pointer is, so every widget of the page
    // (lists, buttons, checkbox, canvas, scroll viewport) reports to the page.
    // The set is fixed after construction; list rows are items, not widgets.
    installEventFilter(this);
    for (QWidget* child : findChildren<QWidget*>())
        child->installEventFilter(this);
    applyZoom();
}

void StartPageWidget::setShowOnStartup(bool enabled)
{
    const QSignalBlocker blocker(m_startup);
    m_startup->setChecked(enabled);
}

void StartPageWidget::setZoomPercent(int percent)
{
    percent = normalizedZoom(percent);
    if (percent == m_zoom)
        return;
    m_zoom = percent;
    applyZoom();
}

void StartPageWidget::setDropClassifier(DropClassifier classifier)
{
    m_classifyDrop = std::move(classifier);
    setAcceptDrops(bool(m_classifyDrop));
}

void StartPageWidget::dragEnterEvent(QDragEnterEvent* event)
{
    const QStringList paths = localPaths(event->mimeData());
    if (paths.isEmpty()) {
        event->ignore();
        return;
    }
    if (event->source()) {
        event->acceptProposedAction();
        return;
    }
    if (!m_dropOverlay)
        m_dropOverlay = new FileDropOverlay(this);
    m_dropOverlay->showPlan(m_classifyDrop(paths));
    trackDrag(event);
    // The enter is accepted even off a zone, or no move events would follow.
    event->accept();
}

void StartPageWidget::dragMoveEvent(QDragMoveEvent* event)
{
    if (event->source())
        event->acceptProposedAction();
    else
        trackDrag(event);
}

// Always a copy: a Move would let Explorer delete the source afterwards.
void StartPageWidget::trackDrag(QDragMoveEvent* event)
{
    const int zone = m_dropOverlay ? m_dropOverlay->zoneAt(event->position().toPoint()) : -1;
    if (m_dropOverlay)
        m_dropOverlay->setHoveredZone(zone);
    if (zone < 0) {
        event->ignore();
        return;
    }
    event->setDropAction(Qt::CopyAction);
    event->accept();
}

void StartPageWidget::dragLeaveEvent(QDragLeaveEvent* event)
{
    if (m_dropOverlay)
        m_dropOverlay->dismiss();
    event->accept();
}

void StartPageWidget::dropEvent(QDropEvent* event)
{
    if (event->source()) {
        event->acceptProposedAction();
        emit internalFilesDropped(localPaths(event->mimeData()));
        return;
    }
    const int index = m_dropOverlay ? m_dropOverlay->zoneAt(event->position().toPoint()) : -1;
    if (index < 0) {
        if (m_dropOverlay)
            m_dropOverlay->dismiss();
        event->ignore();
        return;
    }
    const FileDrop::Zone zone = m_dropOverlay->plan().zones.at(index);
    m_dropOverlay->dismiss();
    event->setDropAction(Qt::CopyAction);
    event->accept();
    emit dropRequested(zone.action, zone.paths, zone.excluded);
}

void StartPageWidget::resizeEvent(QResizeEvent* event)
{
    QWidget::resizeEvent(event);
    if (m_dropOverlay)
        m_dropOverlay->setGeometry(rect());
}

void StartPageWidget::hideEvent(QHideEvent* event)
{
    QWidget::hideEvent(event);
    if (m_dropOverlay)
        m_dropOverlay->dismiss();
}

int StartPageWidget::px(int value) const
{
    return scaled(value, m_scale);
}

void StartPageWidget::applyZoom()
{
    m_scale = m_zoom / 100.0;

    // Fonts come from the application QSS, which overrides setFont(), so the
    // zoomed sizes are a page-local sheet holding sizes only; colours and states
    // still come from the application sheet. 100% needs no sheet at all.
    QString sheet;
    if (m_zoom != DefaultZoom) {
        sheet = QStringLiteral(
            "QListWidget#startPageList, QLabel#startPageEmpty { font-size: %1px; }"
            "QLabel#startPageHeading { font-size: %2px; }"
            "QToolButton#startPageClear { font-size: %3px; padding: %4px %5px; border-radius: %6px; }"
            "QCheckBox#startPageStartup { font-size: %1px; spacing: %7px; }"
            "QCheckBox#startPageStartup::indicator { width: %8px; height: %8px; border-radius: %9px; }")
            .arg(px(13)).arg(px(15)).arg(px(12)).arg(px(3)).arg(px(8))
            .arg(px(ThemeCard::ControlRadius)).arg(px(7)).arg(px(15)).arg(px(3));
    }
    if (styleSheet() != sheet)
        setStyleSheet(sheet);

    m_contentLayout->setSpacing(px(28));
    m_actionsLayout->setSpacing(px(10));
    for (QuickActionButton* button : std::as_const(m_buttons))
        button->setScale(m_scale);
    for (const Section& part : std::as_const(m_sectionParts)) {
        part.column->setSpacing(px(6));
        part.heading->setContentsMargins(px(kIconLeft), 0, ThemeCard::RowInset, 0);
        part.empty->setContentsMargins(px(kIconLeft), 0, 0, 0);
        part.empty->setMinimumHeight(px(36));
        part.list->setScale(m_scale);
    }
    m_startupRow->setContentsMargins(px(kIconLeft), 0, 0, 0);
    updateLayout();
}

void StartPageWidget::paintEvent(QPaintEvent*)
{
    QPainter painter(this);
    ThemeCard::paint(painter, rect(), ThemePalette::Editor, ApplicationTheme::isDark());
}

bool StartPageWidget::eventFilter(QObject* watched, QEvent* event)
{
    if (event->type() == QEvent::Wheel) {
        auto* wheel = static_cast<QWheelEvent*>(event);
        if (wheel->modifiers().testFlag(Qt::ControlModifier)) {
            // High-resolution wheels and touchpads send fractions of a notch;
            // one zoom step per accumulated notch, restarting on reversal.
            const int delta = wheel->angleDelta().y();
            if ((delta > 0) != (m_wheelRemainder > 0))
                m_wheelRemainder = 0;
            m_wheelRemainder += delta;
            while (qAbs(m_wheelRemainder) >= 120) {
                const int step = m_wheelRemainder > 0 ? 1 : -1;
                m_wheelRemainder -= step * 120;
                emit zoomRequested(step);
            }
            wheel->accept();
            return true;
        }
    }
    if (watched == m_scroll->viewport() && event->type() == QEvent::Resize)
        updateLayout();
    return QWidget::eventFilter(watched, event);
}

void StartPageWidget::changeEvent(QEvent* event)
{
    QWidget::changeEvent(event);
    if (event->type() == QEvent::StyleChange || event->type() == QEvent::PaletteChange)
        update();
}

void StartPageWidget::updateLayout()
{
    // The margins track the card's width so a narrow window keeps its rows
    // instead of spending them on whitespace; wide windows cap the content and
    // centre it near the top, like a document column. Every threshold is
    // zoomed with the content, so a larger page stacks sooner and scrolls
    // vertically rather than overflowing.
    const int available = m_scroll->viewport()->width();
    const bool wide = available >= px(kTwoColumnWidth);
    const int side = available >= px(560) ? px(28) : px(12);
    m_outer->setContentsMargins(side, wide ? px(36) : px(20), side, px(24));
    m_sections->setDirection(wide ? QBoxLayout::LeftToRight : QBoxLayout::TopToBottom);
    m_sections->setSpacing(wide ? px(40) : px(28));
    // Horizontal alignment limits the content position but also opts out of
    // stretching, so size it explicitly to the available canvas width.
    const int contentWidth = qBound(0, available - 2 * side, px(kMaxContentWidth));
    m_content->setFixedWidth(contentWidth);

    layoutActions(contentWidth - 2 * ThemeCard::RowInset);
    wrapStartupText(contentWidth - px(kIconLeft));
    wrapHeadings(contentWidth);
}

int StartPageWidget::actionColumnsFor(int width, int natural, int spacing, int count)
{
    const auto fits = [&](int columns) { return columns * natural + (columns - 1) * spacing <= width; };
    if (count <= 1 || fits(count))
        return qMax(1, count);
    // Five buttons fall back to three over two rather than leaving one alone.
    const int split = (count + 1) / 2;
    if (count > 3 && fits(split))
        return split;
    return 1;
}

void StartPageWidget::layoutActions(int width)
{
    if (m_buttons.isEmpty())
        return;
    int natural = 0;
    for (QuickActionButton* button : std::as_const(m_buttons))
        natural = qMax(natural, button->naturalWidth());
    const int spacing = m_actionsLayout->horizontalSpacing();
    const int count = int(m_buttons.size());
    const int columns = actionColumnsFor(width, natural, spacing, count);

    // A split layout uses a grid of columns * (count - columns) cells so that
    // both rows span the full width: each first-row button takes (count -
    // columns) cells and each second-row button takes columns cells.
    const bool split = columns > 1 && columns < count;
    const int lower = count - columns;
    const int gridColumns = split ? columns * lower : columns;
    if (columns != m_actionColumns) {
        for (QuickActionButton* button : std::as_const(m_buttons))
            m_actionsLayout->removeWidget(button);
        const int stretchColumns = qMax(gridColumns, m_actionGridColumns);
        for (int column = 0; column < stretchColumns; ++column)
            m_actionsLayout->setColumnStretch(column, column < gridColumns ? 1 : 0);
        for (int i = 0; i < count; ++i) {
            if (!split)
                m_actionsLayout->addWidget(m_buttons.at(i), i / columns, i % columns);
            else if (i < columns)
                m_actionsLayout->addWidget(m_buttons.at(i), 0, i * lower, 1, lower);
            else
                m_actionsLayout->addWidget(m_buttons.at(i), 1, (i - columns) * columns, 1, columns);
        }
        m_actionColumns = columns;
        m_actionGridColumns = gridColumns;
    }

    const int cell = (width - (columns - 1) * spacing) / columns;
    int height = 0;
    for (QuickActionButton* button : std::as_const(m_buttons))
        height = qMax(height, button->heightFor(cell));
    for (QuickActionButton* button : std::as_const(m_buttons))
        button->setFixedHeight(height);
}

// A check box cannot wrap by itself, and a word-wrapping QLabel would make the
// fixed-height content misjudge its height, so both get explicit line breaks.
void StartPageWidget::wrapStartupText(int width)
{
    const QString text = tr("Show Start Page on startup");
    m_startup->ensurePolished();
    m_startup->setText(text);
    const QFontMetrics metrics = m_startup->fontMetrics();
    const int indicator = m_startup->sizeHint().width() - metrics.horizontalAdvance(text);
    m_startup->setText(wrapWords(text, metrics, width - indicator));
}

// Side by side, the columns always have room. Stacked in a narrow, zoomed page
// a title wraps rather than pushing its Clear button off the card.
void StartPageWidget::wrapHeadings(int width)
{
    const bool stacked = m_sections->direction() == QBoxLayout::TopToBottom;
    for (const Section& part : std::as_const(m_sectionParts)) {
        part.title->ensurePolished();
        part.clear->ensurePolished();
        const QMargins margins = part.heading->contentsMargins();
        const int room = width - margins.left() - margins.right() - part.heading->spacing()
            - part.clear->sizeHint().width();
        const QString text = part.title->accessibleName();
        part.title->setText(stacked ? wrapWords(text, part.title->fontMetrics(), room) : text);
    }
}
