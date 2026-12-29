#include "ui/cpu_detail_page.h"

#include "model/history_series_ids.h"
#include "reading_display.h"
#include "ui/cpu_sensor_tree.h"
#include "ui/detail_header.h"
#include "ui/history_chart.h"
#include "ui/theme.h"

#include <QColor>
#include <QHBoxLayout>
#include <QVBoxLayout>

namespace monitor
{

CpuDetailPage::CpuDetailPage(QWidget* parent)
    : QWidget(parent)
{
    setObjectName(QStringLiteral("page"));

    auto* rootLayout = new QVBoxLayout(this);
    rootLayout->setContentsMargins(0, 0, 0, 0);
    rootLayout->setSpacing(4);

    m_header = new DetailHeader(this);
    rootLayout->addWidget(m_header);
    connect(m_header, &DetailHeader::backRequested, this, &CpuDetailPage::backRequested);

    auto* bodyLayout = new QHBoxLayout();
    bodyLayout->setContentsMargins(0, 0, 0, 0);
    bodyLayout->setSpacing(10);

    auto* chartLayout = new QVBoxLayout();
    chartLayout->setContentsMargins(0, 0, 0, 0);
    chartLayout->setSpacing(4);
    m_powerChart = new HistoryChart(QStringLiteral("CPU Package 功耗"), QColor(theme::kAccentYellow), 1, this);
    m_clockChart = new HistoryChart(cpuClockTitle(), QColor(theme::kAccentCyan), 1, this);
    m_temperatureChart = new HistoryChart(QStringLiteral("Core Max 温度"), QColor(theme::kOffline), 1, this);
    chartLayout->addWidget(m_powerChart);
    chartLayout->addWidget(m_clockChart);
    chartLayout->addWidget(m_temperatureChart);

    m_sensorTree = new CpuSensorTree(this);
    connect(m_sensorTree, &CpuSensorTree::scrollingChanged, this, &CpuDetailPage::handleSensorScrollingChanged);

    bodyLayout->addLayout(chartLayout, 3);
    bodyLayout->addWidget(m_sensorTree, 2);
    rootLayout->addLayout(bodyLayout, 1);
}

void CpuDetailPage::setSnapshot(const MonitorSnapshot& snapshot, const QVector<HistorySeries>& histories)
{
    const CpuSnapshot& cpu = snapshot.cpu;
    m_header->setSnapshot(cpu.name.isEmpty() ? QStringLiteral("CPU") : cpu.name, snapshot);
    m_powerChart->setData(findHistorySeries(histories, history_id::kCpuPower), &cpu.packagePower);
    m_clockChart->setTitle(cpuClockTitle(cpu.usesGenericCoreClock));
    m_clockChart->setData(findHistorySeries(histories, history_id::kCpuClock), &cpu.maximumPCoreClock);
    m_temperatureChart->setData(findHistorySeries(histories, history_id::kCpuTemperature), &cpu.coreMaximumTemperature);

    if (m_sensorUpdatesPaused)
    {
        m_pendingGroups = cpu.sensorGroups;
        m_hasPendingGroups = true;
    }
    else
    {
        m_sensorTree->setGroups(cpu.sensorGroups);
    }
}

void CpuDetailPage::handleSensorScrollingChanged(bool scrolling)
{
    m_sensorUpdatesPaused = scrolling;
    if (!scrolling && m_hasPendingGroups)
    {
        m_sensorTree->setGroups(m_pendingGroups);
        m_pendingGroups.clear();
        m_hasPendingGroups = false;
    }
}

} // namespace monitor

