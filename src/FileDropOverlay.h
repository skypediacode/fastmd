#pragma once

#include "FileDropPlan.h"

#include <QCoreApplication>
#include <QWidget>

// The drop zones painted over the Start Page during a file drag. It only
// paints: it is transparent to hit testing, so the page stays the single drag
// target and moving between zones can never enter or leave a widget.
class FileDropOverlay final : public QWidget {
    Q_DECLARE_TR_FUNCTIONS(FileDropOverlay)
public:
    explicit FileDropOverlay(QWidget* parent);

    void showPlan(const FileDrop::Plan& plan);
    void dismiss();

    const FileDrop::Plan& plan() const { return m_plan; }
    int zoneAt(const QPoint& pos) const;
    QRect zoneRect(int index) const;
    int hoveredZone() const { return m_hovered; }
    void setHoveredZone(int index);

    // "a.zip, b.exe and 3 more"
    static QString nameList(const QStringList& paths);

protected:
    void paintEvent(QPaintEvent* event) override;

private:
    QRect panelRect(int index, int count) const;

    FileDrop::Plan m_plan;
    int m_hovered = -1;
};
