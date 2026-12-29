#pragma once

#include <QDateTime>
#include <QMetaType>
#include <QString>
#include <QVector>

#include <optional>

namespace monitor
{

enum class ConnectionState
{
    Starting,
    Online,
    Delayed,
    Offline,
    NetworkUnavailable,
    ServiceUnavailable,
    ParseError
};

enum class SensorCategory
{
    Voltage,
    Clock,
    Temperature,
    Other
};

struct MetricValue
{
    std::optional<double> value;
    QString unit;

    [[nodiscard]] bool isAvailable() const noexcept
    {
        return value.has_value();
    }
};

struct SensorReading
{
    QString sensorId;
    QString type;
    QString name;
    MetricValue current;
};

struct SensorGroup
{
    SensorCategory category{SensorCategory::Other};
    QString title;
    QVector<SensorReading> sensors;
};

struct CpuSnapshot
{
    QString name;
    MetricValue packagePower;
    MetricValue maximumPCoreClock;
    MetricValue coreMaximumTemperature;
    QVector<SensorGroup> sensorGroups;
    bool usesGenericCoreClock{false};
};

struct GpuSnapshot
{
    QString name;
    MetricValue packagePower;
    MetricValue coreClock;
    MetricValue coreTemperature;
    MetricValue memoryUsed;
    MetricValue memoryTotal;
};

struct MemorySnapshot
{
    MetricValue used;
    MetricValue total;
};

struct MonitorSnapshot
{
    ConnectionState connectionState{ConnectionState::Starting};
    QDateTime receivedAt;
    CpuSnapshot cpu;
    GpuSnapshot gpu;
    MemorySnapshot memory;
    MetricValue cpuGpuTotalPower;
    bool hasDiscreteGpu{false};
};

struct HistoryPoint
{
    enum class Link
    {
        ByInterval,
        Continuous,
        Gap
    };

    qint64 sampleTimeMs{0};
    std::optional<double> value;
    Link link{Link::ByInterval};
};

struct HistorySeries
{
    QString identifier;
    QString unit;
    int windowSeconds{60};
    int sampleIntervalMs{1000};
    QVector<HistoryPoint> points;

    void append(HistoryPoint point, int capacity)
    {
        if (capacity <= 0)
        {
            points.clear();
            return;
        }

        // 系统时间回拨后从当前帧重新开始，同一毫秒的重复采样只保留最新值。
        if (!points.isEmpty() && point.sampleTimeMs < points.constLast().sampleTimeMs)
            points.clear();
        if (!points.isEmpty() && point.sampleTimeMs == points.constLast().sampleTimeMs)
        {
            // 修订同一帧的值时，不能丢掉该帧之前已经确认的中断。
            if (points.constLast().link == HistoryPoint::Link::Gap)
                point.link = HistoryPoint::Link::Gap;
            points.removeLast();
        }

        const qint64 cutoff = point.sampleTimeMs - static_cast<qint64>(windowSeconds) * 1000;
        qsizetype expired = qMax<qsizetype>(0, points.size() + 1 - capacity);
        while (expired < points.size() && points.at(expired).sampleTimeMs < cutoff)
            ++expired;
        if (expired > 0)
            points.remove(0, expired);
        points.append(point);
    }
};

} // namespace monitor

Q_DECLARE_METATYPE(monitor::ConnectionState)
Q_DECLARE_METATYPE(monitor::MonitorSnapshot)
Q_DECLARE_METATYPE(monitor::HistorySeries)

