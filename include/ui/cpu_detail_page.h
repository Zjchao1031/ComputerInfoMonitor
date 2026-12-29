#pragma once

#include "model/monitor_snapshot.h"

#include <QWidget>

namespace monitor
{

class CpuSensorTree;
class DetailHeader;
class HistoryChart;

class CpuDetailPage final : public QWidget
{
    Q_OBJECT

public:
    explicit CpuDetailPage(QWidget* parent = nullptr);
    ~CpuDetailPage() override = default;

    void setSnapshot(const MonitorSnapshot& snapshot, const QVector<HistorySeries>& histories);

signals:
    void backRequested();

private:
    void handleSensorScrollingChanged(bool scrolling);

    DetailHeader* m_header{nullptr};
    HistoryChart* m_powerChart{nullptr};
    HistoryChart* m_clockChart{nullptr};
    HistoryChart* m_temperatureChart{nullptr};
    CpuSensorTree* m_sensorTree{nullptr};
    QVector<SensorGroup> m_pendingGroups;
    bool m_hasPendingGroups{false};
    bool m_sensorUpdatesPaused{false};
};

} // namespace monitor

