#pragma once

#include <QToolButton>

namespace monitor
{

// linuxfb 不保证合成完整的鼠标事件，首页入口和返回按钮共用同一套触摸处理。
class TouchToolButton : public QToolButton
{
public:
    explicit TouchToolButton(QWidget* parent);

protected:
    bool event(QEvent* event) override;

private:
    void cancelTouch();

    int m_touchPointId{-1};
};

} // namespace monitor
