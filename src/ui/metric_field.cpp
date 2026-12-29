#include "ui/metric_field.h"

#include "reading_display.h"
#include "ui/theme.h"

#include <QHBoxLayout>
#include <QLabel>
#include <QPainter>
#include <QVBoxLayout>
#include <QStringLiteral>

#include <cmath>

namespace monitor
{

QString formatMemoryUsage(const MemorySnapshot& snapshot)
{
    const auto formatted = [](const MetricValue& metric)
    {
        return hasReading(metric.value, true)
            ? readingNumber(*metric.value, 1) : QStringLiteral("--");
    };
    return QStringLiteral("%1 / %2 GB").arg(formatted(snapshot.used), formatted(snapshot.total));
}

// 进度与数值共用一次异步刷新，避免采样时额外同步重绘整个窗口。
class MemoryMeter final : public QWidget
{
public:
    explicit MemoryMeter(QWidget* parent)
        : QWidget(parent)
    {
        setObjectName(QStringLiteral("memoryMeter"));
        setFixedHeight(7);
    }

    void setPercent(int percent)
    {
        if (percent == m_percent)
            return;

        m_percent = percent;
        update();
    }

protected:
    void paintEvent(QPaintEvent*) override
    {
        QPainter painter(this);
        const QColor accent(theme::kAccentCyan);
        QColor track(accent);
        track.setAlpha(46);
        painter.fillRect(rect(), track);
        painter.fillRect(0, 0, qRound(width() * m_percent / 100.0), height(), accent);
    }

private:
    int m_percent{0};
};

MemoryUsage::MemoryUsage(QWidget* parent)
    : QWidget(parent)
{
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(8);

    auto* row = new QHBoxLayout();
    m_label = new QLabel(this);
    m_label->setObjectName(QStringLiteral("metricLabel"));
    m_label->setFixedSize(160, 36);
    m_valueLabel = new QLabel(this);
    m_valueLabel->setObjectName(QStringLiteral("memoryValue"));
    m_valueLabel->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    m_valueLabel->setFixedSize(320, 36);
    row->addWidget(m_label);
    row->addStretch();
    row->addWidget(m_valueLabel);
    layout->addLayout(row);

    m_meter = new MemoryMeter(this);
    layout->addWidget(m_meter);
}

void MemoryUsage::setSnapshot(const MemorySnapshot& snapshot)
{
    m_valueLabel->setText(formatMemoryUsage(snapshot));
    const auto& used = snapshot.used.value;
    const auto& total = snapshot.total.value;
    const bool valid = used && total && std::isfinite(*used) && std::isfinite(*total)
        && *used >= 0.0 && *total > 0.0 && *used <= *total;
    m_meter->setVisible(valid);
    if (valid)
    {
        const int percent = qRound(*used / *total * 100.0);
        m_label->setText(QStringLiteral("已使用 %1%").arg(percent));
        m_meter->setPercent(percent);
    }
    else
    {
        m_label->setText(QStringLiteral("已使用 / 总容量"));
    }
}

MetricField::MetricField(const QString& label, QWidget* parent)
    : QWidget(parent)
{
    auto* layout = new QHBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);

    m_label = new QLabel(label, this);
    m_label->setObjectName(QStringLiteral("metricLabel"));

    m_valueLabel = new QLabel(QStringLiteral("--"), this);
    m_valueLabel->setObjectName(QStringLiteral("metricValue"));
    m_valueLabel->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    // 1024 × 600 面板为数字保留固定区域，读数变化无需逐层重新布局。
    m_valueLabel->setFixedSize(108, 32);

    m_unitLabel = new QLabel(this);
    m_unitLabel->setObjectName(QStringLiteral("metricUnit"));
    m_unitLabel->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    m_unitLabel->setMinimumWidth(42);

    layout->addWidget(m_label);
    layout->addStretch();
    layout->addWidget(m_valueLabel);
    layout->addSpacing(8);
    layout->addWidget(m_unitLabel);
}

void MetricField::setLabel(const QString& label)
{
    m_label->setText(label);
}

void MetricField::setValue(const MetricValue& metric, int decimalPlaces)
{
    QString valueText = QStringLiteral("--");
    if (hasReading(metric))
        valueText = readingNumber(*metric.value, decimalPlaces);

    if (m_valueLabel->text() != valueText)
        m_valueLabel->setText(valueText);

    if (m_unitLabel->text() != metric.unit)
        m_unitLabel->setText(metric.unit);
}

} // namespace monitor

