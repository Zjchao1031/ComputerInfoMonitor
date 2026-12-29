#pragma once

#include "model/monitor_snapshot.h"

#include <QStringView>

#include <cmath>

namespace monitor
{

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
