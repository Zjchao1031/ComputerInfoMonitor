#pragma once

#include "model/monitor_snapshot.h"

#include <QColor>
#include <QFont>
#include <QPen>
#include <QPixmap>
#include <QSize>
#include <QWidget>

class QEvent;
class QPaintEvent;
class QResizeEvent;
class QShowEvent;

namespace monitor
{

class HistoryChart final : public QWidget
{
public:
    explicit HistoryChart(const QString& title, const QColor& lineColor, int decimalPlaces, QWidget* parent = nullptr);

    void setTitle(const QString& title);
    void setData(const HistorySeries* history, const MetricValue* current = nullptr);

protected:
    void paintEvent(QPaintEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;
    void changeEvent(QEvent* event) override;
    void showEvent(QShowEvent* event) override;

private:
    void refreshFonts();
    void invalidateStaticLayer();
    void ensureStaticLayer();

    QString m_title;
    QString m_currentText;
    QFont m_currentFont;
    QFont m_titleFont;
    QFont m_axisFont;
    QPen m_gridPen;
    QPen m_curvePen;
    QColor m_titleColor;
    QColor m_currentColor;
    QColor m_axisLabelColor;
    int m_decimalPlaces{1};
    int m_windowSeconds{0};
    int m_sampleIntervalMs{1000};
    bool m_capacity{false};
    QVector<HistoryPoint> m_points;
    QPixmap m_staticLayer;
    QSize m_staticLayerSize;
    qreal m_staticLayerDevicePixelRatio{1.0};
};

} // namespace monitor

