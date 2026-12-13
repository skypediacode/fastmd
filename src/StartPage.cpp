#include "StartPage.h"

#include "ApplicationTheme.h"
#include "IconHelper.h"
#include "RecentHistory.h"
#include "ThemePalette.h"

#include <QCheckBox>
#include <QDesktopServices>
#include <QDir>
#include <QFileInfo>
#include <QHelpEvent>
#include <QKeyEvent>
#include <QLabel>
#include <QListWidget>
#include <QLocale>
#include <QMenu>
#include <QMouseEvent>
#include <QPainter>
#include <QScrollArea>
#include <QSignalBlocker>
#include <QStyledItemDelegate>
#include <QToolButton>
#include <QToolTip>
#include <QUrl>
#include <QVBoxLayout>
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

QFont secondaryFont(const QFont& base)
{
    QFont font = base;
    if (base.pixelSize() > 0)
        font.setPixelSize(qMax(10, base.pixelSize() - 1));
    else
        font.setPointSizeF(qMax(7.0, base.pointSizeF() - 0.75));
    return font;
}

QRect pinRect(const QRect& row)
{
    return QRect(row.right() - kPinRight - kPinBox + 1, row.center().y() - kPinBox / 2 + 1,
                 kPinBox, kPinBox);
}

class RecentRow final : public QStyledItemDelegate {
public:
    using QStyledItemDelegate::QStyledItemDelegate;

    int hoveredPinRow = -1;

    QSize sizeHint(const QStyleOptionViewItem& option, const QModelIndex&) const override
    {
        const QFontMetrics detail(secondaryFont(option.font));
        return {0, qMax(48, option.fontMetrics.height() + detail.height() + 16)};
    }

    void paint(QPainter* painter, const QStyleOptionViewItem& option,
               const QModelIndex& index) const override
    {
        const bool dark = ApplicationTheme::isDark();
        const QRect row = option.rect;
        const auto* view = qobject_cast<const QAbstractItemView*>(option.widget);
        const bool focusedView = view && view->hasFocus();
        const bool current = focusedView && view->currentIndex() == index;
        const bool hovered = option.state.testFlag(QStyle::State_MouseOver);
        const bool pinned = index.data(Pinned).toBool();
        const QColor text = ThemePalette::color(ThemePalette::Text, dark);
        const QColor secondary = ThemePalette::color(ThemePalette::TextSecondary, dark);

        painter->save();
        painter->setClipRect(row);
        ThemeCard::paintRow(*painter, row, dark, current, hovered);

        const int middle = row.top() + row.height() / 2;
        paintKindIcon(painter, QRect(row.x() + kIconLeft, middle - kIconSize / 2, kIconSize, kIconSize),
                      ItemKind(index.data(Kind).toInt()), dark);

        const QRect pin = pinRect(row);
        if (pinned || hovered || current) {
            if (index.row() == hoveredPinRow) {
                painter->setRenderHint(QPainter::Antialiasing, true);
                painter->setPen(Qt::NoPen);
                painter->setBrush(ThemePalette::color(ThemePalette::Active, dark));
                painter->drawRoundedRect(QRectF(pin), ThemeCard::ControlRadius, ThemeCard::ControlRadius);
            }
            const QIcon icon = pinned ? IconHelper::materialIcon(QChar(0xf10d), text)
                                      : IconHelper::materialIconOutlined(QChar(0xf10d), secondary);
            icon.paint(painter, pin.adjusted(6, 6, -6, -6));
        }

        const QFont nameFont = option.font;
        const QFont detailFont = secondaryFont(nameFont);
        const QFontMetrics nameMetrics(nameFont);
        const QFontMetrics detailMetrics(detailFont);
        const int left = row.x() + kTextLeft;
        const int right = pin.left() - 8;
        const int gap = 2;
        const int blockHeight = nameMetrics.height() + gap + detailMetrics.height();
        const int top = row.top() + (row.height() - blockHeight + 1) / 2;
        QRect name(left, top, qMax(0, right - left), nameMetrics.height());
        const QRect detail(left, name.bottom() + 1 + gap, name.width(), detailMetrics.height());

        const QDateTime accessed = index.data(Accessed).toDateTime();
        if (accessed.isValid() && row.width() >= kTimeMinRowWidth) {
            const QString time = QLocale().toString(accessed.toLocalTime(), QLocale::ShortFormat);
            const int timeWidth = detailMetrics.horizontalAdvance(time);
            painter->setFont(detailFont);
            painter->setPen(secondary);
            const QRect timeBox(name.right() - timeWidth + 1, name.top(), timeWidth, name.height());
            painter->drawText(timeBox, Qt::AlignRight | Qt::AlignVCenter, time);
            name.setRight(timeBox.left() - 16);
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
        setUniformItemSizes(true);
        setFrameShape(QFrame::NoFrame);
        setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
        viewport()->setAutoFillBackground(false);
        viewport()->setCursor(Qt::PointingHandCursor);
        connect(this, &QListWidget::itemClicked, this, [this](QListWidgetItem* item) {
            open(item);
        });
    }

    void refresh()
    {
        const QString current = currentItem() ? currentItem()->data(Path).toString() : QString();
        const int previousRow = currentRow();
        clear();
        int unpinned = 0;
        for (bool pinned : {true, false}) {
            for (const auto& entry : m_history->entries()) {
                if (entry.pinned != pinned || (!pinned && ++unpinned > (m_folders ? 10 : 15)))
                    continue;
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
        }
        if (currentRow() < 0 && previousRow >= 0 && count() > 0)
            setCurrentRow(qMin(previousRow, count() - 1));
        m_row->hoveredPinRow = -1;
        updateHeight();
    }

    std::function<void(const QString&)> openPath;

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
        if (event->button() == Qt::LeftButton && item && pinRect(visualItemRect(item)).contains(pos)) {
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
                    pinRect(visualItemRect(item(row))));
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
        return hit && pinRect(visualItemRect(hit)).contains(pos) ? row(hit) : -1;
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
};
}

StartPageWidget::StartPageWidget(RecentHistory* files, RecentHistory* folders, QWidget* parent)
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
    m_scroll->viewport()->installEventFilter(this);
    frame->addWidget(m_scroll);

    auto* canvas = new QWidget;
    canvas->setObjectName(QStringLiteral("startPageCanvas"));
    m_outer = new QVBoxLayout(canvas);
    m_content = new QWidget(canvas);
    m_content->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Maximum);
    auto* layout = new QVBoxLayout(m_content);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(28);
    m_sections = new QBoxLayout(QBoxLayout::TopToBottom);
    layout->addLayout(m_sections);
    m_outer->addWidget(m_content, 0, Qt::AlignHCenter);
    m_outer->addStretch();

    auto addSection = [this](RecentHistory* history, bool isFolder) {
        auto* section = new QWidget(m_content);
        auto* column = new QVBoxLayout(section);
        column->setContentsMargins(0, 0, 0, 0);
        column->setSpacing(6);
        auto* heading = new QHBoxLayout;
        heading->setContentsMargins(kIconLeft, 0, ThemeCard::RowInset, 0);
        const QString title = isFolder ? tr("Recent Folders") : tr("Recent Files");
        auto* label = new QLabel(title, section);
        label->setObjectName(QStringLiteral("startPageHeading"));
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
        empty->setContentsMargins(kIconLeft, 0, 0, 0);
        empty->setMinimumHeight(36);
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
    };
    addSection(files, false);
    addSection(folders, true);

    auto* startupRow = new QHBoxLayout;
    startupRow->setContentsMargins(kIconLeft, 0, 0, 0);
    m_startup = new QCheckBox(tr("Show Start Page on startup"), m_content);
    m_startup->setObjectName(QStringLiteral("startPageStartup"));
    startupRow->addWidget(m_startup, 0, Qt::AlignLeft);
    startupRow->addStretch();
    layout->addLayout(startupRow);
    connect(m_startup, &QCheckBox::toggled, this, &StartPageWidget::showOnStartupChanged);
    m_scroll->setWidget(canvas);
    updateLayout();
}

void StartPageWidget::setShowOnStartup(bool enabled)
{
    const QSignalBlocker blocker(m_startup);
    m_startup->setChecked(enabled);
}

void StartPageWidget::paintEvent(QPaintEvent*)
{
    QPainter painter(this);
    ThemeCard::paint(painter, rect(), ThemePalette::Editor, ApplicationTheme::isDark());
}

bool StartPageWidget::eventFilter(QObject* watched, QEvent* event)
{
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
    // centre it near the top, like a document column.
    const int available = m_scroll->viewport()->width();
    const bool wide = available >= kTwoColumnWidth;
    const int side = available >= 560 ? 28 : 12;
    m_outer->setContentsMargins(side, wide ? 36 : 20, side, 24);
    m_sections->setDirection(wide ? QBoxLayout::LeftToRight : QBoxLayout::TopToBottom);
    m_sections->setSpacing(wide ? 40 : 28);
    // Horizontal alignment limits the content position but also opts out of
    // stretching, so size it explicitly to the available canvas width.
    m_content->setFixedWidth(qBound(0, available - 2 * side, kMaxContentWidth));
}
