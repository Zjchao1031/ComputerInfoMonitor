#include "ui/history_chart.h"

#include "reading_display.h"
#include "ui/theme.h"

#include <QEvent>
#include <QFont>
#include <QPainter>
#include <QLineF>
#include <QPaintEvent>
#include <QResizeEvent>
#include <QShowEvent>
#include <QStringLiteral>

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <optional>
#include <utility>

namespace monitor
{

namespace
{

QRectF plotRectFor(const QSize& size)
{
    return QRectF(52.0, 28.0, size.width() - 60.0, size.height() - 48.0);
}

} // namespace

HistoryChart::HistoryChart(const QString& title, const QColor& lineColor, int decimalPlaces, QWidget* parent)
    : QWidget(parent)
    , m_title(title)
    , m_gridPen(QColor(88, 217, 255, 42), 1.0)
    , m_curvePen(lineColor, 1.6, Qt::SolidLine, Qt::SquareCap)
    , m_titleColor(QColor(theme::kTextPrimary))
    , m_currentColor(QColor(theme::kAccentYellow))
    , m_axisLabelColor(QColor(theme::kTextSecondary))
    , m_decimalPlaces(decimalPlaces)
{
    setAccessibleName(title);
    refreshFonts();
    setMinimumHeight(90);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
}

void HistoryChart::setTitle(const QString& title)
{
    if (m_title == title)
        return;

    m_title = title;
    setAccessibleName(title);
    invalidateStaticLayer();
    update();
}

void HistoryChart::setData(const HistorySeries* history, const MetricValue* current)
{
    QString currentText;
    if (current != nullptr)
    {
        const QString unit = current->unit.isEmpty() && history != nullptr ? history->unit : current->unit;
        const QString number = hasReading(current->value, isCapacityUnit(unit))
            ? readingNumber(*current->value, m_decimalPlaces) : QStringLiteral("--");
        currentText = unit.isEmpty() ? number : QStringLiteral("%1 %2").arg(number, unit);
    }

    const int window = history != nullptr ? history->windowSeconds : 0;
    const int interval = history != nullptr ? history->sampleIntervalMs : 0;
    const bool capacity = history && isCapacityUnit(history->unit);
    // 历史窗口完全为空时，后续缺测不改变画面。最后一个有效点过期仍需清屏。
    const bool empty = !history || std::none_of(history->points.crbegin(), history->points.crend(),
        [capacity](const HistoryPoint& point) { return hasReading(point.value, capacity); });
    const bool samePoints = empty ? m_points.isEmpty() :
        (m_points.size() == history->points.size() && m_points.constData() == history->points.constData());
    const bool sameHistory = samePoints && m_windowSeconds == window && m_sampleIntervalMs == interval && m_capacity == capacity;
    if (sameHistory && m_currentText == currentText)
        return;

    if (m_windowSeconds != window)
        invalidateStaticLayer();

    if (m_currentText != currentText)
    {
        m_currentText = currentText;
        setAccessibleDescription(currentText);
    }
    if (sameHistory)
    {
        update(0, 0, width(), 22);
        return;
    }

    m_windowSeconds = window;
    m_sampleIntervalMs = interval;
    m_capacity = capacity;
    m_points = empty ? QVector<HistoryPoint>{} : history->points;
    update();
}

void HistoryChart::refreshFonts()
{
    m_titleFont = font();
    m_titleFont.setPixelSize(14);
    m_titleFont.setWeight(QFont::DemiBold);

    m_currentFont = m_titleFont;
    m_currentFont.setPixelSize(17);

    m_axisFont = font();
    m_axisFont.setPixelSize(11);
}

void HistoryChart::invalidateStaticLayer()
{
    m_staticLayer = QPixmap{};
    m_staticLayerSize = QSize{};
    m_staticLayerDevicePixelRatio = 1.0;
}

void HistoryChart::ensureStaticLayer()
{
    const qreal devicePixelRatio = devicePixelRatioF();
    if (!m_staticLayer.isNull() && m_staticLayerSize == size() && m_staticLayerDevicePixelRatio == devicePixelRatio)
        return;

    const qreal validDevicePixelRatio = devicePixelRatio > 0.0 ? devicePixelRatio : 1.0;
    const int pixmapWidth = std::max(1, static_cast<int>(std::ceil(static_cast<qreal>(width()) * validDevicePixelRatio)));
    const int pixmapHeight = std::max(1, static_cast<int>(std::ceil(static_cast<qreal>(height()) * validDevicePixelRatio)));

    QPixmap staticLayer(pixmapWidth, pixmapHeight);
    staticLayer.setDevicePixelRatio(validDevicePixelRatio);
    staticLayer.fill(Qt::transparent);

    QPainter painter(&staticLayer);
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.setFont(m_titleFont);
    painter.setPen(m_titleColor);
    painter.drawText(QRectF(0.0, 0.0, width() * 0.62, 22.0), Qt::AlignLeft | Qt::AlignVCenter, m_title);

    const QRectF plotRect = plotRectFor(size());
    if (plotRect.width() > 1.0 && plotRect.height() > 1.0)
    {
        painter.setPen(m_gridPen);
        for (int line = 0; line <= 2; ++line)
        {
            const qreal y = plotRect.top() + plotRect.height() * static_cast<qreal>(line) / 2.0;
            painter.drawLine(QPointF(plotRect.left(), y), QPointF(plotRect.right(), y));
        }
        if (m_windowSeconds > 0)
        {
            painter.setFont(m_axisFont);
            painter.setPen(m_axisLabelColor);
            const QRectF labels(plotRect.left(), plotRect.bottom() + 2.0, plotRect.width(), 17.0);
            painter.drawText(labels, Qt::AlignLeft | Qt::AlignVCenter, QStringLiteral("-%1 s").arg(m_windowSeconds));
            painter.drawText(labels, Qt::AlignRight | Qt::AlignVCenter, QStringLiteral("0 s"));
        }
    }

    m_staticLayer = std::move(staticLayer);
    m_staticLayerSize = size();
    m_staticLayerDevicePixelRatio = validDevicePixelRatio;
}

void HistoryChart::paintEvent(QPaintEvent* event)
{
    QWidget::paintEvent(event);
    if (!isVisible())
        return;

    ensureStaticLayer();

    QPainter painter(this);
    if (!m_staticLayer.isNull())
        painter.drawPixmap(QPoint(0, 0), m_staticLayer);

    painter.setRenderHint(QPainter::Antialiasing, true);

    painter.setFont(m_currentFont);
    painter.setPen(m_currentColor);
    painter.drawText(QRectF(width() * 0.45, 0.0, width() * 0.55, 22.0), Qt::AlignRight | Qt::AlignVCenter, m_currentText);

    if (event->rect().bottom() < 22)
        return;

    const QRectF plotRect = plotRectFor(size());
    if (plotRect.width() <= 1.0 || plotRect.height() <= 1.0)
        return;

    const qint64 windowMs = std::max<qint64>(1, static_cast<qint64>(m_windowSeconds) * 1000);
    const qint64 endMs = m_points.isEmpty() ? 0 : m_points.constLast().sampleTimeMs;
    const qint64 startMs = endMs - windowMs;
    bool hasVisibleValue = false;
    double dataMinimumValue = 0.0;
    double dataMaximumValue = 0.0;
    for (const HistoryPoint& point : std::as_const(m_points))
    {
        if (point.sampleTimeMs < startMs || !hasReading(point.value, m_capacity))
            continue;

        const double value = *point.value;
        if (!hasVisibleValue)
        {
            dataMinimumValue = value;
            dataMaximumValue = value;
            hasVisibleValue = true;
        }
        else
        {
            dataMinimumValue = std::min(dataMinimumValue, value);
            dataMaximumValue = std::max(dataMaximumValue, value);
        }
    }

    painter.setFont(m_axisFont);
    painter.setPen(m_axisLabelColor);
    if (!hasVisibleValue)
    {
        painter.drawText(plotRect, Qt::AlignCenter, QStringLiteral("暂无读数"));
        return;
    }

    const double range = dataMaximumValue - dataMinimumValue;
    // 小幅波动也要保证三条刻度在指定小数位下互不重复。
    const double tick = std::pow(10.0, -m_decimalPlaces);
    const double padding = range <= std::numeric_limits<double>::epsilon()
        ? std::max(1.0, std::abs(dataMaximumValue) * 0.05) : std::max(range * 0.08, tick - range / 2.0);
    const double minimumValue = m_capacity ? std::max(0.0, dataMinimumValue - padding) : dataMinimumValue - padding;
    const double maximumValue = std::max(dataMaximumValue + padding, minimumValue + 2.0 * tick);
    const double scale = maximumValue - minimumValue;
    if (!std::isfinite(scale) || scale <= 0)
    {
        painter.drawText(plotRect, Qt::AlignCenter, QStringLiteral("读数超出显示范围"));
        return;
    }
    const std::array<QString, 3> ticks{
        readingNumber(maximumValue, m_decimalPlaces),
        readingNumber(maximumValue - scale / 2.0, m_decimalPlaces),
        readingNumber(minimumValue, m_decimalPlaces)
    };
    // 极大量级的相邻值可能舍入为同一文本。全部相同时只保留中线，否则优先显示上下界。
    const bool sameBounds = ticks.front() == ticks.back();
    const bool showMiddle = sameBounds || (ticks[1] != ticks.front() && ticks[1] != ticks.back());
    for (int line = 0; line <= 2; ++line)
    {
        if ((line == 1 && !showMiddle) || (line != 1 && sameBounds))
            continue;
        const qreal y = plotRect.top() + plotRect.height() * line / 2.0;
        painter.drawText(QRectF(0.0, y - 8.0, 50.0, 16.0), Qt::AlignRight | Qt::AlignVCenter, ticks[line]);
    }

    // 服务知道相邻两次采样间是否中断。仅在没有这项信息时按时间间隔判断。
    const qint64 maxGapMs = static_cast<qint64>(m_sampleIntervalMs) * 3 / 2;
    // 软件光栅化时直接批量绘制线段，避免为密集折线构造描边路径。
    QVector<QLineF> segments;
    segments.reserve(m_points.size());
    const HistoryPoint* previous = nullptr;
    QPointF lastPosition;
    bool singlePoint = false;
    painter.setPen(m_curvePen);
    for (const HistoryPoint& point : std::as_const(m_points))
    {
        if (point.sampleTimeMs < startMs)
            continue;

        const bool valid = hasReading(point.value, m_capacity);
        const bool continuous = valid && previous != nullptr && point.sampleTimeMs > previous->sampleTimeMs
            && (point.link == HistoryPoint::Link::Continuous
                || (point.link == HistoryPoint::Link::ByInterval && point.sampleTimeMs - previous->sampleTimeMs <= maxGapMs));
        if (!continuous && singlePoint)
            painter.drawPoint(lastPosition);

        if (!valid)
        {
            previous = nullptr;
            singlePoint = false;
            continue;
        }

        const qreal x = static_cast<qreal>(point.sampleTimeMs - startMs) / windowMs;
        const qreal y = (maximumValue - *point.value) / scale;
        const QPointF position(plotRect.left() + x * plotRect.width(), plotRect.top() + y * plotRect.height());
        if (continuous)
        {
            // 同一段内的水平折线只画一次，断点后的首条线段必须单独起笔。
            if (!singlePoint && position.y() == lastPosition.y() && segments.constLast().y1() == position.y())
                segments.last().setP2(position);
            else
                segments.append(QLineF(lastPosition, position));
        }
        lastPosition = position;

        singlePoint = !continuous;
        previous = &point;
    }

    painter.drawLines(segments);
    if (previous != nullptr)
    {
        painter.setPen(Qt::NoPen);
        painter.setBrush(m_curvePen.color());
        painter.drawEllipse(lastPosition, 2.5, 2.5);
    }
}

void HistoryChart::resizeEvent(QResizeEvent* event)
{
    QWidget::resizeEvent(event);
    invalidateStaticLayer();
}

void HistoryChart::changeEvent(QEvent* event)
{
    QWidget::changeEvent(event);

    if (event == nullptr)
        return;

    if (event->type() == QEvent::FontChange || event->type() == QEvent::ApplicationFontChange)
        refreshFonts();

    if (event->type() == QEvent::FontChange || event->type() == QEvent::ApplicationFontChange || event->type() == QEvent::PaletteChange || event->type() == QEvent::StyleChange)
        invalidateStaticLayer();
}

void HistoryChart::showEvent(QShowEvent* event)
{
    QWidget::showEvent(event);
    update();
}

} // namespace monitor

