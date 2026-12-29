#pragma once

#include "model/monitor_snapshot.h"

#include <QWidget>

namespace monitor
{

class DetailHeader;
class HistoryChart;

class GpuDetailPage final : public QWidget
{
    Q_OBJECT

public:
    explicit GpuDetailPage(QWidget* parent = nullptr);
    ~GpuDetailPage() override = default;

    void setSnapshot(const MonitorSnapshot& snapshot, const QVector<HistorySeries>& histories);

signals:
    void backRequested();

private:
    DetailHeader* m_header{nullptr};
    HistoryChart* m_powerChart{nullptr};
    HistoryChart* m_clockChart{nullptr};
    HistoryChart* m_temperatureChart{nullptr};
    HistoryChart* m_memoryChart{nullptr};
};

} // namespace monitor

