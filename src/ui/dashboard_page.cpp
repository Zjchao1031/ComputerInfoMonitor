#include "ui/dashboard_page.h"

#include "reading_display.h"
#include "ui/connection_status_widget.h"
#include "ui/metric_field.h"
#include "ui/monitor_card.h"

#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QStringLiteral>
#include <QVBoxLayout>

namespace monitor
{

namespace
{

constexpr int kHardwareCardsHeight = 220;
constexpr int kMemoryCardHeight = 112;

} // namespace

DashboardPage::DashboardPage(QWidget* parent)
    : QWidget(parent)
{
    setObjectName(QStringLiteral("page"));

    auto* rootLayout = new QVBoxLayout(this);
    rootLayout->setContentsMargins(0, 0, 0, 0);
    rootLayout->setSpacing(10);

    rootLayout->addWidget(createHeader(this));

    auto* metricsContainer = new QWidget(this);
    metricsContainer->setFixedHeight(kHardwareCardsHeight);

    auto* metricsRow = new QHBoxLayout(metricsContainer);
    metricsRow->setContentsMargins(0, 0, 0, 0);
    metricsRow->setSpacing(10);
    m_cpuCard = createCpuCard(this);
    m_gpuCard = createGpuCard(this);
    metricsRow->addWidget(m_cpuCard, 1);
    metricsRow->addWidget(m_gpuCard, 1);
    rootLayout->addWidget(metricsContainer);

    m_memoryCard = createMemoryCard(this);
    m_memoryCard->setFixedHeight(kMemoryCardHeight);
    rootLayout->addWidget(m_memoryCard);
    rootLayout->addWidget(createPowerStrip(this));
    rootLayout->addStretch();
}

void DashboardPage::setSnapshot(const MonitorSnapshot& snapshot)
{
    m_cpuCard->setHardwareName(snapshot.cpu.name);
    m_cpuPowerField->setValue(snapshot.cpu.packagePower);
    m_cpuClockField->setLabel(cpuClockTitle(snapshot.cpu.usesGenericCoreClock));
    m_cpuClockField->setValue(snapshot.cpu.maximumPCoreClock);
    m_cpuTemperatureField->setValue(snapshot.cpu.coreMaximumTemperature);

    m_gpuCard->setInteractive(snapshot.hasDiscreteGpu);
    m_gpuCard->setHardwareName(snapshot.hasDiscreteGpu ? snapshot.gpu.name :
        (snapshot.receivedAt.isValid() ? QStringLiteral("未检测到独立显卡") : QStringLiteral("等待数据")));
    m_gpuPowerField->setVisible(snapshot.hasDiscreteGpu);
    m_gpuClockField->setVisible(snapshot.hasDiscreteGpu);
    m_gpuTemperatureField->setVisible(snapshot.hasDiscreteGpu);
    m_gpuMemoryField->setVisible(snapshot.hasDiscreteGpu);
    if (snapshot.hasDiscreteGpu)
    {
        m_gpuPowerField->setValue(snapshot.gpu.packagePower);
        m_gpuClockField->setValue(snapshot.gpu.coreClock);
        m_gpuTemperatureField->setValue(snapshot.gpu.coreTemperature);
        m_gpuMemoryField->setValue(snapshot.gpu.memoryUsed, 0);
    }

    m_memoryUsage->setSnapshot(snapshot.memory);
    m_totalPowerTitleLabel->setText(snapshot.hasDiscreteGpu ? QStringLiteral("CPU + GPU 功耗") : QStringLiteral("CPU 功耗"));
    if (hasReading(snapshot.cpuGpuTotalPower))
        m_totalPowerValueLabel->setText(readingNumber(*snapshot.cpuGpuTotalPower.value, 1));
    else
        m_totalPowerValueLabel->setText(QStringLiteral("--"));

    m_totalPowerUnitLabel->setText(snapshot.cpuGpuTotalPower.unit.isEmpty() ? QStringLiteral("W") : snapshot.cpuGpuTotalPower.unit);
    m_connectionStatus->setSnapshot(snapshot);
}

QWidget* DashboardPage::createHeader(QWidget* parent)
{
    auto* header = new QWidget(parent);
    header->setObjectName(QStringLiteral("statusHeader"));
    header->setFixedHeight(40);

    auto* layout = new QHBoxLayout(header);
    layout->setContentsMargins(6, 0, 6, 0);
    auto* titleLabel = new QLabel(QStringLiteral("PC 监控"), header);
    titleLabel->setObjectName(QStringLiteral("pageTitle"));
    m_connectionStatus = new ConnectionStatusWidget(header);
    layout->addWidget(titleLabel, 1);
    layout->addWidget(m_connectionStatus);
    return header;
}

MonitorCard* DashboardPage::createCpuCard(QWidget* parent)
{
    auto* card = new MonitorCard(QStringLiteral("CPU"), parent);

    m_cpuPowerField = new MetricField(QStringLiteral("功耗"), card);
    m_cpuClockField = new MetricField(cpuClockTitle(), card);
    m_cpuTemperatureField = new MetricField(QStringLiteral("Core Max 温度"), card);

    card->bodyLayout()->addWidget(m_cpuPowerField);
    card->bodyLayout()->addWidget(m_cpuClockField);
    card->bodyLayout()->addWidget(m_cpuTemperatureField);
    card->bodyLayout()->addStretch();
    connect(card, &MonitorCard::clicked, this, &DashboardPage::cpuRequested);
    return card;
}

MonitorCard* DashboardPage::createGpuCard(QWidget* parent)
{
    auto* card = new MonitorCard(QStringLiteral("GPU"), parent);

    m_gpuPowerField = new MetricField(QStringLiteral("功耗"), card);
    m_gpuClockField = new MetricField(QStringLiteral("GPU Core 频率"), card);
    m_gpuTemperatureField = new MetricField(QStringLiteral("GPU Core 温度"), card);
    m_gpuMemoryField = new MetricField(QStringLiteral("显存占用"), card);

    card->bodyLayout()->addWidget(m_gpuPowerField);
    card->bodyLayout()->addWidget(m_gpuClockField);
    card->bodyLayout()->addWidget(m_gpuTemperatureField);
    card->bodyLayout()->addWidget(m_gpuMemoryField);
    card->bodyLayout()->addStretch();
    connect(card, &MonitorCard::clicked, this, &DashboardPage::gpuRequested);
    return card;
}

MonitorCard* DashboardPage::createMemoryCard(QWidget* parent)
{
    auto* card = new MonitorCard(QStringLiteral("内存"), parent);

    m_memoryUsage = new MemoryUsage(card);
    card->bodyLayout()->addWidget(m_memoryUsage);
    card->bodyLayout()->addStretch();
    connect(card, &MonitorCard::clicked, this, &DashboardPage::memoryRequested);
    return card;
}

QWidget* DashboardPage::createPowerStrip(QWidget* parent)
{
    auto* powerStrip = new QFrame(parent);
    powerStrip->setObjectName(QStringLiteral("powerStrip"));
    powerStrip->setFixedHeight(48);

    auto* layout = new QHBoxLayout(powerStrip);
    layout->setContentsMargins(10, 0, 10, 0);
    layout->setSpacing(8);

    m_totalPowerTitleLabel = new QLabel(powerStrip);
    m_totalPowerTitleLabel->setObjectName(QStringLiteral("powerTitle"));

    m_totalPowerValueLabel = new QLabel(QStringLiteral("--"), powerStrip);
    m_totalPowerValueLabel->setObjectName(QStringLiteral("powerValue"));
    m_totalPowerValueLabel->setFixedSize(132, 38);
    m_totalPowerValueLabel->setAlignment(Qt::AlignRight | Qt::AlignVCenter);

    m_totalPowerUnitLabel = new QLabel(QStringLiteral("W"), powerStrip);
    m_totalPowerUnitLabel->setObjectName(QStringLiteral("powerUnit"));
    m_totalPowerUnitLabel->setAlignment(Qt::AlignLeft | Qt::AlignVCenter);

    layout->addWidget(m_totalPowerTitleLabel);
    layout->addStretch();
    layout->addWidget(m_totalPowerValueLabel);
    layout->addWidget(m_totalPowerUnitLabel);
    return powerStrip;
}

} // namespace monitor
