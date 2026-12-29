#include "ui/connection_status_widget.h"

#include "reading_display.h"
#include "ui/theme.h"

#include <QHBoxLayout>
#include <QLabel>
#include <QStyle>
#include <QStringLiteral>

namespace monitor
{

namespace
{

bool hasVisibleReading(const MonitorSnapshot& snapshot)
{
    const auto& cpu = snapshot.cpu;
    const auto& gpu = snapshot.gpu;
    if (hasReading(cpu.packagePower) || hasReading(cpu.maximumPCoreClock) || hasReading(cpu.coreMaximumTemperature)
        || hasReading(snapshot.memory.used) || hasReading(snapshot.memory.total) || hasReading(snapshot.cpuGpuTotalPower))
        return true;

    if (snapshot.hasDiscreteGpu && (hasReading(gpu.packagePower) || hasReading(gpu.coreClock)
        || hasReading(gpu.coreTemperature) || hasReading(gpu.memoryUsed)))
        return true;

    for (const auto& group : cpu.sensorGroups)
    {
        for (const auto& sensor : group.sensors)
        {
            if (hasReading(sensor.current) && shouldDisplaySensor(sensor))
                return true;
        }
    }
    return false;
}

QString connectionTone(ConnectionState state)
{
    switch (state)
    {
    case ConnectionState::Starting:
        return QStringLiteral("starting");
    case ConnectionState::Online:
        return QStringLiteral("online");
    case ConnectionState::Delayed:
    case ConnectionState::ParseError:
        return QStringLiteral("warning");
    case ConnectionState::Offline:
    case ConnectionState::NetworkUnavailable:
    case ConnectionState::ServiceUnavailable:
        return QStringLiteral("critical");
    }

    return QStringLiteral("unavailable");
}

void setConnectionTone(QWidget* widget, const QString& tone)
{
    if (widget->property("connectionTone").toString() == tone)
        return;

    widget->setProperty("connectionTone", tone);
    widget->style()->unpolish(widget);
    widget->style()->polish(widget);
    widget->update();
}

} // namespace

ConnectionStatusWidget::ConnectionStatusWidget(QWidget* parent)
    : QWidget(parent)
{
    setObjectName(QStringLiteral("connectionStatus"));
    setAttribute(Qt::WA_StyledBackground);
    setFixedHeight(32);
    auto* layout = new QHBoxLayout(this);
    layout->setContentsMargins(10, 0, 10, 0);
    layout->setSpacing(8);

    m_lastUpdatedLabel = new QLabel(this);
    m_lastUpdatedLabel->setObjectName(QStringLiteral("lastUpdated"));
    m_lastUpdatedLabel->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    m_lastUpdatedLabel->setFixedSize(120, 24);
    layout->addWidget(m_lastUpdatedLabel);
    layout->addSpacing(6);

    m_dotLabel = new QLabel(this);
    m_dotLabel->setObjectName(QStringLiteral("connectionDot"));
    m_dotLabel->setFixedSize(12, 12);

    m_stateLabel = new QLabel(this);
    m_stateLabel->setObjectName(QStringLiteral("connectionText"));

    layout->addWidget(m_dotLabel);
    layout->addWidget(m_stateLabel);
}

void ConnectionStatusWidget::setSnapshot(const MonitorSnapshot& snapshot)
{
    const ConnectionState state = snapshot.connectionState;
    if (snapshot.receivedAt.isValid())
    {
        const QString time = snapshot.receivedAt.toString(QStringLiteral("HH:mm:ss"));
        m_lastUpdatedLabel->setText(state == ConnectionState::Online
            ? QStringLiteral("更新 %1").arg(time)
            : QStringLiteral("上次数据 %1").arg(time));
    }
    else
    {
        m_lastUpdatedLabel->setText(QStringLiteral("暂无数据"));
    }

    const bool noReadings = state == ConnectionState::Online && !hasVisibleReading(snapshot);
    if (!m_hasState || state != m_state || m_noReadings != noReadings)
    {
        m_state = state;
        m_hasState = true;
        m_noReadings = noReadings;

        const QString tone = noReadings ? QStringLiteral("warning") : connectionTone(state);
        m_stateLabel->setText(noReadings ? QStringLiteral("在线 · 暂无读数") : theme::connectionStateText(state));
        setConnectionTone(m_dotLabel, tone);
        setConnectionTone(m_stateLabel, tone);
    }
}

} // namespace monitor

