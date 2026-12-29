#include "ui/memory_detail_page.h"

#include "model/history_series_ids.h"
#include "ui/detail_header.h"
#include "ui/history_chart.h"
#include "ui/metric_field.h"
#include "ui/theme.h"

#include <QColor>
#include <QStringLiteral>
#include <QVBoxLayout>

namespace monitor
{

MemoryDetailPage::MemoryDetailPage(QWidget* parent)
    : QWidget(parent)
{
    setObjectName(QStringLiteral("page"));

    auto* rootLayout = new QVBoxLayout(this);
    rootLayout->setContentsMargins(0, 0, 0, 0);
    rootLayout->setSpacing(4);

    m_header = new DetailHeader(this);
    rootLayout->addWidget(m_header);
    connect(m_header, &DetailHeader::backRequested, this, &MemoryDetailPage::backRequested);

    m_memoryUsage = new MemoryUsage(this);
    m_memoryUsage->setObjectName(QStringLiteral("memoryDetail"));
    rootLayout->addWidget(m_memoryUsage);
    rootLayout->addSpacing(12);

    m_memoryChart = new HistoryChart(QStringLiteral("已用内存 (GB)"), QColor(theme::kAccentYellow), 1, this);
    rootLayout->addWidget(m_memoryChart, 1);
}

void MemoryDetailPage::setSnapshot(const MonitorSnapshot& snapshot, const QVector<HistorySeries>& histories)
{
    m_header->setSnapshot(QStringLiteral("内存"), snapshot);
    m_memoryUsage->setSnapshot(snapshot.memory);
    m_memoryChart->setData(findHistorySeries(histories, history_id::kMemoryUsed));
}

} // namespace monitor
