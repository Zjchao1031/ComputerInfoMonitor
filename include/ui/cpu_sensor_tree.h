#pragma once

#include "model/monitor_snapshot.h"

#include <QListView>

class QEvent;
class QHideEvent;

namespace monitor
{

class CpuSensorModel;
class SensorRowDelegate;

class CpuSensorTree final : public QListView
{
    Q_OBJECT

public:
    explicit CpuSensorTree(QWidget* parent = nullptr);
    ~CpuSensorTree() override = default;

    void setGroups(const QVector<SensorGroup>& groups);

signals:
    void scrollingChanged(bool scrolling);

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;
    void dataChanged(const QModelIndex& topLeft, const QModelIndex& bottomRight, const QList<int>& roles) override;
    void paintEvent(QPaintEvent* event) override;
    void changeEvent(QEvent* event) override;
    void hideEvent(QHideEvent* event) override;

private:
    void beginDrag(qreal y);
    void moveDrag(qreal y);
    void finishDrag();
    void updateScrolling();
    void cancelScrolling();

    CpuSensorModel* m_model{nullptr};
    SensorRowDelegate* m_delegate{nullptr};
    int m_touchPointId{-1};
    qreal m_lastY{0.0};
    qreal m_pendingDragPixels{0.0};
    bool m_pressed{false};
    bool m_dragMoved{false};
    bool m_scrolling{false};
};

} // namespace monitor

