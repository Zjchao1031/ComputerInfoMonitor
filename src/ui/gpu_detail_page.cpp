#include "ui/gpu_detail_page.h"

#include "model/history_series_ids.h"
#include "ui/detail_header.h"
#include "ui/history_chart.h"
#include "ui/theme.h"

#include <QColor>
#include <QVBoxLayout>

namespace monitor
{

GpuDetailPage::GpuDetailPage(QWidget* parent)
    : QWidget(parent)
{
    setObjectName(QStringLiteral("page"));

    auto* rootLayout = new QVBoxLayout(this);
    rootLayout->setContentsMargins(0, 0, 0, 0);
    rootLayout->setSpacing(4);

    m_header = new DetailHeader(this);
    rootLayout->addWidget(m_header);
    connect(m_header, &DetailHeader::backRequested, this, &GpuDetailPage::backRequested);

    m_powerChart = new HistoryChart(QStringLiteral("GPU Package 功耗"), QColor(theme::kAccentYellow), 1, this);
    m_clockChart = new HistoryChart(QStringLiteral("GPU Core 频率"), QColor(theme::kAccentCyan), 1, this);
    m_temperatureChart = new HistoryChart(QStringLiteral("GPU Core 温度"), QColor(theme::kOffline), 1, this);
    m_memoryChart = new HistoryChart(QStringLiteral("显存占用"), QColor(theme::kAccentYellow), 0, this);
    rootLayout->addWidget(m_powerChart, 1);
    rootLayout->addWidget(m_clockChart, 1);
    rootLayout->addWidget(m_temperatureChart, 1);
    rootLayout->addWidget(m_memoryChart, 1);
}

void GpuDetailPage::setSnapshot(const MonitorSnapshot& snapshot, const QVector<HistorySeries>& histories)
{
    const GpuSnapshot& gpu = snapshot.gpu;
    m_header->setSnapshot(gpu.name.isEmpty() ? QStringLiteral("GPU") : gpu.name, snapshot);
    m_powerChart->setData(findHistorySeries(histories, history_id::kGpuPower), &gpu.packagePower);
    m_clockChart->setData(findHistorySeries(histories, history_id::kGpuClock), &gpu.coreClock);
    m_temperatureChart->setData(findHistorySeries(histories, history_id::kGpuTemperature), &gpu.coreTemperature);
    m_memoryChart->setData(findHistorySeries(histories, history_id::kGpuMemoryUsed), &gpu.memoryUsed);
}

} // namespace monitor

