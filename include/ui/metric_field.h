#pragma once

#include "model/monitor_snapshot.h"

#include <QWidget>

class QLabel;

namespace monitor
{

[[nodiscard]] QString formatMemoryUsage(const MemorySnapshot& snapshot);

class MemoryMeter;

class MemoryUsage final : public QWidget
{
public:
    explicit MemoryUsage(QWidget* parent = nullptr);

    void setSnapshot(const MemorySnapshot& snapshot);

private:
    QLabel* m_label{nullptr};
    QLabel* m_valueLabel{nullptr};
    MemoryMeter* m_meter{nullptr};
};

class MetricField final : public QWidget
{
public:
    explicit MetricField(const QString& label, QWidget* parent = nullptr);

    void setLabel(const QString& label);
    void setValue(const MetricValue& metric, int decimalPlaces = 1);

private:
    QLabel* m_label{nullptr};
    QLabel* m_valueLabel{nullptr};
    QLabel* m_unitLabel{nullptr};
};

} // namespace monitor

