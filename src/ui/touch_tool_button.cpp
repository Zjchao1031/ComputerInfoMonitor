#include "ui/touch_tool_button.h"

#include <QTouchEvent>

namespace monitor
{

TouchToolButton::TouchToolButton(QWidget* parent)
    : QToolButton(parent)
{
    setAttribute(Qt::WA_AcceptTouchEvents);
    setFocusPolicy(Qt::StrongFocus);
}

bool TouchToolButton::event(QEvent* event)
{
    switch (event->type())
    {
    case QEvent::TouchBegin:
    case QEvent::TouchUpdate:
    case QEvent::TouchEnd:
    {
        const auto* touch = static_cast<QTouchEvent*>(event);
        if (!isEnabled() || touch->points().size() != 1)
        {
            cancelTouch();
        }
        else
        {
            const auto& point = touch->points().constFirst();
            const bool inside = rect().contains(mapFromGlobal(point.globalPosition()).toPoint());
            if (event->type() == QEvent::TouchBegin && inside)
                m_touchPointId = point.id();

            const bool active = m_touchPointId == point.id() && inside;
            if (event->type() == QEvent::TouchEnd)
            {
                cancelTouch();
                if (active)
                    click();
            }
            else
            {
                setDown(active);
            }
        }
        event->accept();
        return true;
    }
    case QEvent::TouchCancel:
        cancelTouch();
        event->accept();
        return true;
    case QEvent::Hide:
    case QEvent::EnabledChange:
    case QEvent::WindowDeactivate:
        cancelTouch();
        break;
    default:
        break;
    }

    return QToolButton::event(event);
}

void TouchToolButton::cancelTouch()
{
    m_touchPointId = -1;
    setDown(false);
}

} // namespace monitor
