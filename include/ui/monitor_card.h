#pragma once

#include "ui/touch_tool_button.h"

class QLabel;
class QVBoxLayout;

namespace monitor
{

class ElidedLabel;

class MonitorCard final : public TouchToolButton
{
    Q_OBJECT

public:
    explicit MonitorCard(const QString& title, QWidget* parent = nullptr);
    ~MonitorCard() override = default;

    void setHardwareName(const QString& name);
    void setInteractive(bool interactive);
    [[nodiscard]] QVBoxLayout* bodyLayout() const noexcept;

private:
    QLabel* m_arrowLabel{nullptr};
    ElidedLabel* m_hardwareNameLabel{nullptr};
    QVBoxLayout* m_bodyLayout{nullptr};
};

} // namespace monitor

