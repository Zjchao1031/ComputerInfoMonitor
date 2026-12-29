#pragma once

#include "model/monitor_snapshot.h"

#include <QWidget>

namespace monitor
{

class ConnectionStatusWidget;
class ElidedLabel;

class DetailHeader final : public QWidget
{
    Q_OBJECT

public:
    explicit DetailHeader(QWidget* parent = nullptr);
    ~DetailHeader() override = default;

    void setSnapshot(const QString& title, const MonitorSnapshot& snapshot);

signals:
    void backRequested();

private:
    ElidedLabel* m_titleLabel{nullptr};
    ConnectionStatusWidget* m_connectionStatus{nullptr};
};

} // namespace monitor

