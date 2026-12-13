#include "StartPage.h"

#include "IconHelper.h"
#include "RecentHistory.h"

#include <QCheckBox>
#include <QDesktopServices>
#include <QDir>
#include <QFileInfo>
#include <QKeyEvent>
#include <QLabel>
#include <QListWidget>
#include <QLocale>
#include <QMenu>
#include <QMouseEvent>
#include <QPainter>
#include <QToolButton>
#include <QSignalBlocker>
#include <QStyledItemDelegate>
#include <QUrl>
#include <functional>
#include <QVBoxLayout>

namespace {
enum Role { Path = Qt::UserRole, Glyph, Accessed, Pinned };

QChar fileGlyph(const QString& suffix)
{
    const QString ext = suffix.toLower();
    if (ext == QStringLiteral("pdf"))
        return QChar(0xe415);
    if (ext == QStringLiteral("svg") || ext == QStringLiteral("png") || ext == QStringLiteral("jpg")
        || ext == QStringLiteral("jpeg") || ext == QStringLiteral("webp") || ext == QStringLiteral("gif")
        || ext == QStringLiteral("bmp") || ext == QStringLiteral("ico") || ext == QStringLiteral("tiff"))
        return QChar(0xe3f4);
    if (ext == QStringLiteral("html") || ext == QStringLiteral("htm"))
        return QChar(0xe86f);
    return QChar(0xe873);
}
constexpr int kPinWidth = 30;

QRect pinRect(const QRect& row)
{
    return QRect(row.right() - kPinWidth + 1, row.top(), kPinWidth, row.height());
}

class RecentRow final : public QStyledItemDelegate {
public:
    using QStyledItemDelegate::QStyledItemDelegate;

    QSize sizeHint(const QStyleOptionViewItem& option, const QModelIndex&) const override
    {
        return {0, qMax(42, 2 * option.fontMetrics.height() + 8)};
    }

    void paint(QPainter* painter, const QStyleOptionViewItem& option,
               const QModelIndex& index) const override
    {
        const auto& palette = option.palette;
        const QRect row = option.rect;
        const bool selected = option.state.testFlag(QStyle::State_Selected);
        const bool hovered = option.state.testFlag(QStyle::State_MouseOver);
        const bool focused = option.state.testFlag(QStyle::State_HasFocus);
        const QColor text = palette.color(selected ? QPalette::HighlightedText : QPalette::Text);
        QColor secondary = text;
        secondary.setAlphaF(selected ? 1.0f : 0.73f);
        painter->save();
        painter->setClipRect(row);
        if (selected || hovered)
            painter->fillRect(row, palette.brush(selected ? QPalette::Highlight : QPalette::AlternateBase));
        if (index.row() + 1 < index.model()->rowCount()) {
            QColor separator = palette.color(QPalette::Text);
            separator.setAlphaF(0.22f);
            painter->setPen(separator);
            painter->drawLine(row.bottomLeft(), row.bottomRight());
        }

        IconHelper::materialIcon(index.data(Glyph).toChar(), text).paint(
            painter, QRect(row.x() + 9, row.center().y() - 9, 18, 18));
        const bool pinned = index.data(Pinned).toBool();
        if (pinned || focused || hovered)
            IconHelper::materialIcon(QChar(0xf10d), pinned ? text : secondary).paint(
                painter, pinRect(row).adjusted(7, (row.height() - 16) / 2, -7, -(row.height() - 16) / 2));

        const QRect bounds = row.adjusted(35, 3, -kPinWidth - 5, -3);
        const int halfHeight = bounds.height() / 2;
        const QRect name(bounds.topLeft(), QSize(bounds.width(), halfHeight));
        QRect detail = bounds.adjusted(0, halfHeight, 0, 0);
        painter->setFont(option.font);
        painter->setPen(text);
        painter->drawText(name, Qt::AlignVCenter,
                          option.fontMetrics.elidedText(index.data().toString(), Qt::ElideRight, name.width()));
        const QDateTime accessed = index.data(Accessed).toDateTime();
        painter->setPen(secondary);
        if (accessed.isValid() && detail.width() >= 275) {
            const QString time = QLocale().toString(accessed.toLocalTime(), QLocale::ShortFormat);
            detail.setRight(detail.right() - option.fontMetrics.horizontalAdvance(time) - 10);
            painter->drawText(bounds.adjusted(0, halfHeight, 0, 0), Qt::AlignRight | Qt::AlignVCenter, time);
        }
        if (detail.width() > 0)
            painter->drawText(detail, Qt::AlignVCenter, option.fontMetrics.elidedText(
                index.data(Qt::StatusTipRole).toString(), Qt::ElideMiddle, detail.width()));
        if (focused) {
            QStyleOptionFocusRect focus;
            focus.initFrom(option.widget);
            focus.rect = row.adjusted(1, 1, -1, -1);
            focus.backgroundColor = palette.color(QPalette::Highlight);
            option.widget->style()->drawPrimitive(QStyle::PE_FrameFocusRect, &focus, painter, option.widget);
        }
        painter->restore();
    }
};

class RecentList final : public QListWidget {
public:
    RecentList(RecentHistory* history, bool folders, QWidget* parent)
        : QListWidget(parent), m_history(history), m_folders(folders)
    {
        setItemDelegate(new RecentRow(this));
        setMouseTracking(true);
        setUniformItemSizes(true);
        setFrameShape(QFrame::StyledPanel);
        setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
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
                item->setData(Glyph, m_folders ? QChar(0xe2c7) : fileGlyph(info.suffix()));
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
        if (event->type() == QEvent::FontChange)
            updateHeight();
    }

private:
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
};
}

StartPageWidget::StartPageWidget(RecentHistory* files, RecentHistory* folders, QWidget* parent)
    : QScrollArea(parent)
{
    setObjectName(QStringLiteral("startPage"));
    setWidgetResizable(true);
    setFrameShape(QFrame::NoFrame);
    setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);

    auto* canvas = new QWidget;
    canvas->setBackgroundRole(QPalette::Base);
    auto* outer = new QVBoxLayout(canvas);
    outer->setContentsMargins(24, 28, 24, 24);
    auto* content = new QWidget(canvas);
    content->setMaximumWidth(1050);
    auto* layout = new QVBoxLayout(content);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(20);
    m_sections = new QBoxLayout(QBoxLayout::TopToBottom);
    m_sections->setSpacing(24);
    layout->addLayout(m_sections);
    outer->addWidget(content, 0, Qt::AlignHCenter);
    content->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    outer->addStretch();

    auto addSection = [this, content](RecentHistory* history, bool isFolder) {
        auto* section = new QWidget(content);
        auto* column = new QVBoxLayout(section);
        column->setContentsMargins(0, 0, 0, 0);
        auto* heading = new QHBoxLayout;
        const QString title = isFolder ? tr("Recent Folders") : tr("Recent Files");
        auto* label = new QLabel(title, section);
        QFont font = label->font();
        font.setWeight(QFont::DemiBold);
        label->setFont(font);
        heading->addWidget(label, 1);
        auto* clear = new QToolButton(section);
        clear->setText(tr("Clear"));
        clear->setAutoRaise(true);
        clear->setFocusPolicy(Qt::StrongFocus);
        clear->setAccessibleName(isFolder ? tr("Clear Recent Folders") : tr("Clear Recent Files"));
        clear->setToolTip(tr("Clear unpinned items. Pinned items are kept."));
        heading->addWidget(clear);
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
        empty->setIndent(8);
        empty->setForegroundRole(QPalette::PlaceholderText);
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
    m_startup = new QCheckBox(tr("Show Start Page on startup"), content);
    layout->addWidget(m_startup, 0, Qt::AlignLeft);
    connect(m_startup, &QCheckBox::toggled, this, &StartPageWidget::showOnStartupChanged);
    setWidget(canvas);
}

void StartPageWidget::setShowOnStartup(bool enabled)
{
    const QSignalBlocker blocker(m_startup);
    m_startup->setChecked(enabled);
}

void StartPageWidget::resizeEvent(QResizeEvent* event)
{
    QScrollArea::resizeEvent(event);
    m_sections->setDirection(viewport()->width() >= 760 ? QBoxLayout::LeftToRight : QBoxLayout::TopToBottom);
    // Horizontal alignment limits the content position but also opts out of
    // stretching, so size it explicitly to the available canvas width.
    m_startup->parentWidget()->setFixedWidth(qBound(0, viewport()->width() - 48, 1050));
}
