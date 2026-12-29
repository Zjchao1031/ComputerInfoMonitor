#pragma once

#include "model/monitor_snapshot.h"

#include <QWidget>

namespace monitor
{

class DetailHeader;
class HistoryChart;
class MemoryUsage;

class MemoryDetailPage final : public QWidget
{
    Q_OBJECT

public:
    explicit MemoryDetailPage(QWidget* parent = nullptr);
    ~MemoryDetailPage() override = default;

    void setSnapshot(const MonitorSnapshot& snapshot, const QVector<HistorySeries>& histories);

signals:
    void backRequested();

private:
    DetailHeader* m_header{nullptr};
    MemoryUsage* m_memoryUsage{nullptr};
    HistoryChart* m_memoryChart{nullptr};
};

} // namespace monitor

