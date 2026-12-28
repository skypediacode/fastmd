#include "FileDropOverlay.h"

#include "ApplicationTheme.h"
#include "IconHelper.h"
#include "ThemePalette.h"

#include <QFileInfo>
#include <QPainter>
#include <QTextLayout>

namespace {
constexpr int kZoneGap = 16;
constexpr int kSingleMaxWidth = 640;
constexpr int kPairMaxWidth = 900;
constexpr int kZoneMaxHeight = 340;
constexpr int kIconSize = 40;
constexpr int kTextPad = 16;

struct Block {
    QString text;
    QFont font;
    QColor color;
    int maxLines;
    int gap;
};

// Word-wraps to at most maxLines, eliding whatever is left into the last one.
QStringList wrapped(const Block& block, int width)
{
    const QFontMetrics metrics(block.font);
    QStringList lines;
    QTextLayout layout(block.text, block.font);
    QTextOption option;
    option.setWrapMode(QTextOption::WrapAtWordBoundaryOrAnywhere);
    layout.setTextOption(option);
    layout.beginLayout();
    for (QTextLine line = layout.createLine(); line.isValid(); line = layout.createLine()) {
        line.setLineWidth(width);
        if (lines.size() == block.maxLines - 1) {
            lines.append(metrics.elidedText(block.text.mid(line.textStart()), Qt::ElideRight, width));
            break;
        }
        lines.append(block.text.mid(line.textStart(), line.textLength()).trimmed());
    }
    layout.endLayout();
    return lines;
}

QFont face(const QFont& base, int pixels, QFont::Weight weight = QFont::Normal)
{
    QFont font = base;
    font.setFamily(QStringLiteral("Segoe UI"));
    font.setPixelSize(pixels);
    font.setWeight(weight);
    return font;
}

// An icon over centred text, the pair centred in box. The icon gives way first
// when the zone is too short for both.
void paintContent(QPainter& painter, const QRect& box, QChar glyph, const QColor& iconColor,
                  const QList<Block>& blocks)
{
    const int width = qMax(1, box.width() - 2 * kTextPad);
    QList<QStringList> lines;
    int textHeight = 0;
    for (const Block& block : blocks) {
        lines.append(wrapped(block, width));
        textHeight += block.gap + int(lines.last().size()) * QFontMetrics(block.font).height();
    }
    const bool icon = box.height() >= textHeight + kIconSize + 16;
    int y = box.top() + qMax(0, (box.height() - textHeight - (icon ? kIconSize : 0)) / 2);
    if (icon) {
        IconHelper::materialIconOutlined(glyph, iconColor)
            .paint(&painter, QRect(box.center().x() - kIconSize / 2, y, kIconSize, kIconSize));
        y += kIconSize;
    }
    for (int i = 0; i < blocks.size(); ++i) {
        const Block& block = blocks.at(i);
        const int lineHeight = QFontMetrics(block.font).height();
        y += block.gap;
        painter.setFont(block.font);
        painter.setPen(block.color);
        for (const QString& line : lines.at(i)) {
            painter.drawText(QRect(box.left() + kTextPad, y, width, lineHeight), Qt::AlignCenter, line);
            y += lineHeight;
        }
    }
}
}

FileDropOverlay::FileDropOverlay(QWidget* parent)
    : QWidget(parent)
{
    setObjectName(QStringLiteral("fileDropOverlay"));
    setAttribute(Qt::WA_TransparentForMouseEvents);
    hide();
}

void FileDropOverlay::showPlan(const FileDrop::Plan& plan)
{
    m_plan = plan;
    m_hovered = -1;
    setGeometry(parentWidget()->rect());
    raise();
    show();
    update();
}

void FileDropOverlay::dismiss()
{
    m_plan = {};
    m_hovered = -1;
    hide();
}

QRect FileDropOverlay::panelRect(int index, int count) const
{
    const int margin = width() >= 560 ? 24 : 12;
    const QRect room = rect().adjusted(margin, margin, -margin, -margin);
    const int total = qMin(room.width(), count > 1 ? kPairMaxWidth : kSingleMaxWidth);
    const int height = qMin(room.height(), kZoneMaxHeight);
    const int each = (total - (count - 1) * kZoneGap) / count;
    return QRect(room.left() + (room.width() - total) / 2 + index * (each + kZoneGap),
                 room.top() + (room.height() - height) / 2, qMax(0, each), qMax(0, height));
}

QRect FileDropOverlay::zoneRect(int index) const
{
    const int count = int(m_plan.zones.size());
    return index >= 0 && index < count ? panelRect(index, count) : QRect();
}

int FileDropOverlay::zoneAt(const QPoint& pos) const
{
    for (int i = 0; i < m_plan.zones.size(); ++i)
        if (zoneRect(i).contains(pos))
            return i;
    return -1;
}

void FileDropOverlay::setHoveredZone(int index)
{
    if (m_hovered == index)
        return;
    m_hovered = index;
    update();
}

QString FileDropOverlay::nameList(const QStringList& paths)
{
    constexpr int kShown = 3;
    QStringList names;
    for (int i = 0; i < qMin<qsizetype>(paths.size(), kShown); ++i) {
        const QString name = QFileInfo(paths.at(i)).fileName();
        names.append(name.isEmpty() ? paths.at(i) : name);
    }
    const QString list = names.join(QStringLiteral(", "));
    const int more = int(paths.size()) - kShown;
    return more > 0 ? tr("%1 and %n more", nullptr, more).arg(list) : list;
}

void FileDropOverlay::paintEvent(QPaintEvent*)
{
    const bool dark = ApplicationTheme::isDark();
    const QColor accent = ThemePalette::color(ThemePalette::Accent, dark);
    const QColor text = ThemePalette::color(ThemePalette::Text, dark);
    const QColor secondary = ThemePalette::color(ThemePalette::TextSecondary, dark);
    const QFont titleFont = face(font(), 15, QFont::DemiBold);
    const QFont bodyFont = face(font(), 13);
    const QFont detailFont = face(font(), 12);

    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.setPen(Qt::NoPen);
    painter.setBrush(QColor(0, 0, 0, dark ? 120 : 45));
    painter.drawRoundedRect(QRectF(rect()), ThemeCard::Radius, ThemeCard::Radius);

    const auto panel = [&](const QRect& box, bool hovered) {
        const QRectF outline = QRectF(box).adjusted(1, 1, -1, -1);
        painter.setPen(Qt::NoPen);
        painter.setBrush(ThemePalette::color(ThemePalette::Elevated, dark));
        painter.drawRoundedRect(outline, ThemeCard::Radius, ThemeCard::Radius);
        QColor tint = accent;
        tint.setAlphaF(hovered ? (dark ? 0.18f : 0.10f) : 0.0f);
        QColor border = hovered ? accent : secondary;
        if (!hovered)
            border.setAlphaF(0.65f);
        painter.setBrush(tint);
        painter.setPen(QPen(border, hovered ? 2.0 : 1.25, Qt::DashLine));
        painter.drawRoundedRect(outline, ThemeCard::Radius, ThemeCard::Radius);
    };

    if (m_plan.zones.isEmpty()) {
        const QRect box = panelRect(0, 1);
        panel(box, false);
        const QString title = m_plan.tooManyFolders ? tr("Drop one folder at a time")
                                                    : tr("This can't be opened or imported");
        paintContent(painter, box, QChar(0xe14b), secondary,
                     {{title, titleFont, text, 2, 12},
                      {nameList(m_plan.rejected), detailFont, secondary, 2, 6}});
        return;
    }

    for (int i = 0; i < m_plan.zones.size(); ++i) {
        const FileDrop::Zone& zone = m_plan.zones.at(i);
        const bool several = zone.paths.size() > 1;
        QString title;
        QString hint;
        QChar glyph;
        switch (zone.action) {
        case FileDrop::Action::Open: {
            const bool folder = QFileInfo(zone.paths.first()).isDir();
            title = folder ? tr("Open Folder and Files") : several ? tr("Open Files") : tr("Open File");
            hint = folder ? tr("Use the folder as the workspace and open the files")
                          : tr("Open in the original format");
            glyph = QChar(0xeaf3);
            break;
        }
        case FileDrop::Action::OpenFolder:
            title = tr("Open Folder");
            hint = tr("Use as the workspace folder");
            glyph = QChar(0xe2c8);
            break;
        case FileDrop::Action::Import:
            title = several ? tr("Import Files") : tr("Import File");
            hint = tr("Convert to Markdown");
            glyph = QChar(0xe9fc);
            break;
        }
        QList<Block> blocks{
            {title, titleFont, text, 2, 12},
            {hint, bodyFont, secondary, 2, 4},
            {several ? tr("%1 items").arg(zone.paths.size()) : nameList(zone.paths),
             detailFont, secondary, 1, 10},
        };
        if (!zone.excluded.isEmpty())
            blocks.append({tr("Not included: %1").arg(nameList(zone.excluded)), detailFont, text, 2, 8});
        const QRect box = zoneRect(i);
        panel(box, i == m_hovered);
        paintContent(painter, box, glyph, i == m_hovered ? accent : secondary, blocks);
    }
}
