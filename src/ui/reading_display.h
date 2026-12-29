#pragma once

#include "model/monitor_snapshot.h"

#include <QStringView>

#include <cmath>

namespace monitor
{

inline QString cpuClockTitle(bool genericCore = false)
{
    return genericCore ? QStringLiteral("核心最高频率") : QStringLiteral("P-Core 最高频率");
}

inline QString readingNumber(double value, int decimalPlaces)
{
    if (!std::isfinite(value))
        return QStringLiteral("--");

    // 数值栏、传感器行和纵轴都能容纳七个数字。超宽时先省略小数，再用科学计数法保留符号和量级。
    constexpr int maxCharacters = 7;
    const QString fixed = QString::number(value, 'f', decimalPlaces);
    if (fixed.size() <= maxCharacters)
        return fixed;

    if (decimalPlaces > 0)
    {
        const QString integer = QString::number(value, 'f', 0);
        if (integer.size() <= maxCharacters)
            return integer;
    }
    const int precision = std::abs(value) < 1e99 ? 3 : 2;
    QString compact = QString::number(value, 'g', precision);
    compact.replace(QStringLiteral("e+0"), QStringLiteral("e"));
    compact.replace(QStringLiteral("e+"), QStringLiteral("e"));
    return compact;
}

inline bool isCapacityUnit(QStringView unit)
{
    return unit == u"GB" || unit == u"MB";
}

inline bool hasReading(const std::optional<double>& value, bool capacity)
{
    return value && std::isfinite(*value) && (!capacity || *value >= 0.0);
}

inline bool hasReading(const MetricValue& metric)
{
    return hasReading(metric.value, isCapacityUnit(metric.unit));
}

inline bool shouldDisplaySensor(const SensorReading& sensor)
{
    const auto name = QStringView(sensor.name).trimmed();
    return name.compare(u"Bus Speed", Qt::CaseInsensitive) != 0
        && name.compare(u"Core Average", Qt::CaseInsensitive) != 0;
}

} // namespace monitor
