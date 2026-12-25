#pragma once

#include <QAbstractButton>
#include <QEvent>

// Gives an icon-only button its tooltip as the name screen readers announce,
// also when the tooltip changes with the button's state.
inline void nameAfterToolTip(QAbstractButton* button)
{
    class Follower : public QObject {
    public:
        using QObject::QObject;
        bool eventFilter(QObject* object, QEvent* event) override
        {
            if (event->type() == QEvent::ToolTipChange) {
                auto* widget = static_cast<QWidget*>(object);
                widget->setAccessibleName(widget->toolTip());
            }
            return false;
        }
    };
    button->setAccessibleName(button->toolTip());
    button->installEventFilter(new Follower(button));
}
