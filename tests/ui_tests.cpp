#include "model/history_series_ids.h"
#include "ui/cpu_sensor_tree.h"
#include "ui/history_chart.h"
#include "ui/main_window.h"
#include "ui/monitor_card.h"
#include "ui/theme.h"

#include <QApplication>
#include <QLabel>
#include <QMouseEvent>
#include <QScrollBar>
#include <QStackedWidget>
#include <QTouchEvent>
#include <QWindow>

#include <cstdlib>
#include <limits>

namespace
{

using namespace monitor;

[[noreturn]] void fail(const char* message)
{
    qCritical("%s", message);
    std::exit(EXIT_FAILURE);
}

void check(bool condition, const char* message)
{
    if (!condition)
        fail(message);
}

void flushEvents()
{
    QCoreApplication::sendPostedEvents();
    QCoreApplication::processEvents();
}

void mouse(QWidget* widget, QEvent::Type type, int y)
{
    const QPoint position(20, y);
    QMouseEvent event(type, position, widget->mapToGlobal(position),
        type == QEvent::MouseMove ? Qt::NoButton : Qt::LeftButton,
        type == QEvent::MouseButtonRelease ? Qt::NoButton : Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(widget, &event);
}

void testHistoryWindow()
{
    HistorySeries history;
    history.windowSeconds = 75;
    history.sampleIntervalMs = 250;
    for (int i = 0; i < 300; ++i)
        history.append({i * 250, i * 1.0}, 300);

    const HistorySeries previous = history;
    for (int i = 300; i < 900; ++i)
        history.append({i * 250, i * 1.0}, 300);

    check(history.points.size() == 300 && history.points.constFirst().value == 600, "history capacity");
    check(previous.points.constFirst().value == 0 && previous.points.constLast().value == 299, "shared history was mutated");
    history.append({300000, 1.0}, 300);
    check(history.points.size() == 1, "expired samples retained after a long outage");
    history.append({300250, 2.0}, 300);
    history.append({300250, 3.0}, 300);
    check(history.points.size() == 2 && history.points.constLast().value == 3.0, "duplicate timestamp");
    history.append({1000, 4.0}, 300);
    check(history.points.size() == 1 && history.points.constLast().value == 4.0, "clock rollback");
    history.append({1250, 5.0}, 1);
    check(history.points.size() == 1 && history.points.constLast().value == 5.0, "single sample capacity");
    history.append({1500, 6.0, HistoryPoint::Link::Gap}, 3);
    history.append({1500, 7.0, HistoryPoint::Link::Continuous}, 3);
    check(history.points.size() == 2 && history.points.constLast().value == 7.0
        && history.points.constLast().link == HistoryPoint::Link::Gap, "same-millisecond replacement bridged a failure");
}

void testChartGaps()
{
    HistoryChart chart(QStringLiteral("CPU"), QColor(Qt::green), 1);
    chart.resize(440, 140);
    chart.show();
    HistorySeries history{QStringLiteral("cpu.package_power"), QStringLiteral("W"), 4, 1000, {}};
    for (int i = 0; i <= 4; ++i)
        history.points.append({i * 1000, 40.0});

    // 只检查测试曲线的颜色，不依赖平台字体、网格和文字的逐像素表现。
    const auto hasCurve = [&](bool center)
    {
        chart.setData(&history);
        const QImage image = chart.grab().toImage();
        const int left = center ? image.width() / 2 : 0;
        const int right = center ? left + 2 : image.width();
        for (int x = left; x < right; ++x)
        {
            for (int y = 0; y < image.height(); ++y)
            {
                const QColor color = image.pixelColor(x, y);
                if (color.green() > color.red() + 60 && color.green() > color.blue() + 60)
                    return true;
            }
        }
        return false;
    };

    check(hasCurve(true), "continuous readings lost");
    history.points[2].value.reset();
    check(!hasCurve(true) && hasCurve(false), "line bridges a missing value");
    history.points.remove(2);
    check(!hasCurve(true) && hasCurve(false), "line bridges a time gap");
    history.points[2].link = HistoryPoint::Link::Continuous;
    check(hasCurve(true), "slow consecutive successes shown as isolated points");
    history.points[2].link = HistoryPoint::Link::Gap;
    history.sampleIntervalMs = 2000;
    check(!hasCurve(true) && hasCurve(false), "failure shorter than 1.5 periods was bridged");
    history.points[2].link = HistoryPoint::Link::Continuous;
    history.points[1].value.reset();
    check(!hasCurve(true), "explicit continuity bridged a missing metric");
    history.points = {{9000, 40.0}};
    check(hasCurve(false), "single point invisible");
    history.points[0].value = std::numeric_limits<double>::quiet_NaN();
    check(!hasCurve(false), "nonfinite sample plotted");
    history.points[0].value = -2.0;
    history.unit = QStringLiteral("°C");
    check(hasCurve(false), "subzero temperature lost");
    history.unit = QStringLiteral("GB");
    check(!hasCurve(false), "negative memory plotted");
    history.unit = QStringLiteral("MB");
    const MetricValue invalid{-1024.0, history.unit};
    chart.setData(&history, &invalid);
    check(chart.accessibleDescription() == QStringLiteral("-- MB"), "negative memory shown in chart header");
    history.points[0].value = 0.0;
    check(hasCurve(false), "zero usage treated as missing");
    history.points[0].value = std::numeric_limits<double>::max();
    check(!hasCurve(false), "non-finite axis range drawn");
}

void testEmptyHistory()
{
    struct PaintCounter : QObject
    {
        int paints{0};
        bool eventFilter(QObject*, QEvent* event) override
        {
            if (event->type() == QEvent::Paint)
                ++paints;
            return false;
        }
    } counter;
    HistoryChart chart(QStringLiteral("显存"), QColor(Qt::green), 0);
    chart.resize(440, 140);
    HistorySeries history{QString::fromLatin1(history_id::kGpuMemoryUsed), QStringLiteral("MB"), 30, 500, {}};
    history.append({0, std::nullopt}, 60);
    chart.setData(&history);
    chart.show();
    flushEvents();
    chart.installEventFilter(&counter);
    history.append({500, std::nullopt}, 60);
    chart.setData(&history);
    flushEvents();
    check(counter.paints == 0, "empty chart repainted on another missing sample");
    history.append({1000, 0.0}, 60);
    chart.setData(&history);
    flushEvents();
    check(counter.paints > 0, "empty chart did not recover");
    counter.paints = 0;
    history.append({33000, std::nullopt}, 60);
    chart.setData(&history);
    flushEvents();
    check(counter.paints > 0, "expired chart left a stale line");
}

MonitorSnapshot sample()
{
    MonitorSnapshot snapshot;
    snapshot.connectionState = ConnectionState::Online;
    snapshot.receivedAt = QDate(2026, 1, 1).startOfDay().addSecs(3661);
    snapshot.cpu.name = QStringLiteral("CPU <test>");
    snapshot.cpu.packagePower = {32.0, QStringLiteral("W")};
    snapshot.gpu.name = QStringLiteral("GPU");
    snapshot.hasDiscreteGpu = true;
    snapshot.memory = {{6.0, QStringLiteral("GB")}, {16.0, QStringLiteral("GB")}};
    SensorGroup group{SensorCategory::Temperature, QStringLiteral("温度"), {}};
    for (int i = 50; i >= 1; --i)
    {
        group.sensors.append({QString::number(i), QStringLiteral("Temperature"),
            QStringLiteral("P-Core #%1").arg(i), {i * 1.0, QStringLiteral("°C")}});
    }
    snapshot.cpu.sensorGroups.append(group);
    return snapshot;
}

void testSensorUpdates()
{
    MainWindow window;
    window.show();
    MonitorSnapshot snapshot = sample();
    window.setSnapshot(snapshot);
    auto* stack = window.findChild<QStackedWidget*>();
    stack->setCurrentIndex(1);
    flushEvents();
    auto* tree = window.findChild<CpuSensorTree*>();
    auto* model = tree->model();
    auto* viewport = tree->viewport();
    const auto value = [&]() { return model->index(1, 0).data(Qt::AccessibleTextRole).toString(); };
    check(value() == QStringLiteral("P-Core #1 1.0 °C"), "natural sensor sort");

    int rowsChanged = 0;
    int resets = 0;
    QObject::connect(model, &QAbstractItemModel::dataChanged, &window, [&](const QModelIndex& first, const QModelIndex& last)
    {
        rowsChanged += last.row() - first.row() + 1;
    });
    QObject::connect(model, &QAbstractItemModel::modelReset, &window, [&]() { ++resets; });
    const auto update = [&](double temperature)
    {
        snapshot.cpu.sensorGroups[0].sensors.last().current.value = temperature;
        window.setSnapshot(snapshot);
        flushEvents();
    };

    update(1.01);
    check(rowsChanged == 0, "undisplayed precision invalidated rows");
    mouse(viewport, QEvent::MouseButtonPress, 200);
    update(2.0);
    check(rowsChanged == 1 && resets == 0 && value().contains(QStringLiteral("2.0 °C")), "stationary hold blocked update");
    mouse(viewport, QEvent::MouseMove, 160);
    check(tree->verticalScrollBar()->value() == 2, "incorrect drag distance");
    update(3.0);
    update(4.0);
    check(rowsChanged == 1, "rows repainted during scroll");
    mouse(viewport, QEvent::MouseButtonRelease, 160);
    check(rowsChanged == 2 && value().contains(QStringLiteral("4.0 °C")), "release did not flush latest reading");

    mouse(viewport, QEvent::MouseButtonPress, 200);
    mouse(viewport, QEvent::MouseMove, 140);
    update(5.0);
    QEvent cancel(QEvent::UngrabMouse);
    QApplication::sendEvent(viewport, &cancel);
    check(value().contains(QStringLiteral("5.0 °C")), "cancel did not resume sensor updates");
    auto* bar = tree->verticalScrollBar();
    bar->setSliderDown(true);
    update(6.0);
    check(value().contains(QStringLiteral("5.0 °C")), "updates changed list while holding scrollbar");
    bar->setSliderDown(false);
    check(value().contains(QStringLiteral("6.0 °C")), "scrollbar release did not resume updates");
    bar->setSliderDown(true);
    update(7.0);
    stack->setCurrentIndex(0);
    stack->setCurrentIndex(1);
    update(8.0);
    check(!bar->isSliderDown() && value().contains(QStringLiteral("8.0 °C")), "page switch left slider active");
    for (auto type : {QEvent::UngrabMouse, QEvent::WindowDeactivate})
    {
        bar->setSliderDown(true);
        QEvent event(type);
        QApplication::sendEvent(bar, &event);
        check(!bar->isSliderDown(), "cancelled scrollbar kept blocking updates");
    }

    snapshot.cpu.sensorGroups[0].sensors.last().name = QStringLiteral("E-Core #1");
    window.setSnapshot(snapshot);
    flushEvents();
    check(resets == 1 && value().startsWith(QStringLiteral("P-Core #2")), "sensor mapping not rebuilt");
    snapshot.cpu.sensorGroups.clear();
    window.setSnapshot(snapshot);
    flushEvents();
    check(model->rowCount() == 0, "stale sensors retained");
}

void testCachedSensorValues()
{
    CpuSensorTree tree;
    tree.resize(262, 160);
    tree.show();
    SensorGroup group{SensorCategory::Clock, QStringLiteral("频率"), {
        {QStringLiteral("1"), QStringLiteral("Clock"), QString(90, QLatin1Char('M')), {12345.6, QStringLiteral("MHz")}}
    }};
    const auto render = [&]()
    {
        tree.setGroups({group});
        flushEvents();
        return tree.viewport()->grab().toImage();
    };
    const auto checkFresh = [&](const QImage& updated)
    {
        tree.setGroups({});
        flushEvents();
        check(render() == updated, "cached sensor differed from a new row");
    };
    QImage previous = render();
    for (const auto value : {std::optional<double>{}, std::optional<double>{0.0}, std::optional<double>{-12345.6}})
    {
        group.sensors[0].current.value = value;
        const QImage updated = render();
        check(previous != updated, "cached sensor kept old digits");
        checkFresh(updated);
        previous = updated;
    }

    group.sensors[0].name = QStringLiteral("Core");
    const auto renamed = render();
    check(renamed != previous, "sensor kept old name after rename");
    checkFresh(renamed);
    group.sensors.append({QStringLiteral("2"), QStringLiteral("Clock"), QStringLiteral("Core"), {4040.0, QStringLiteral("MHz")}});
    const auto sameNames = render();
    group.sensors.swapItemsAt(0, 1);
    const auto reordered = render();
    check(reordered != sameNames, "reordered sensors kept values at previous positions");
    checkFresh(reordered);

    // 传感器标识、名称和分组标题完全相同也要按各自样式绘制。
    group.sensors.removeLast();
    group.sensors[0].name = QStringLiteral("频率 (1)");
    const auto distinct = render();
    group.sensors[0].sensorId = group.sensors[0].name;
    check(render() == distinct, "group and sensor shared a cached image");
}

void testPages()
{
    MainWindow window;
    window.show();
    auto* stack = window.findChild<QStackedWidget*>();
    auto* home = stack->widget(0);
    const auto label = [&](const char* name)
    {
        auto* widget = stack->currentWidget()->findChild<QLabel*>(QLatin1StringView(name));
        check(widget != nullptr, "label missing");
        return widget->text();
    };
    const auto card = [&](const QString& name) -> MonitorCard*
    {
        for (auto* widget : home->findChildren<MonitorCard*>())
        {
            if (widget->accessibleName() == name)
                return widget;
        }
        fail("card missing");
    };

    MonitorSnapshot snapshot = sample();
    window.setSnapshot(snapshot);
    flushEvents();
    for (auto* button : {card(QStringLiteral("CPU")), card(QStringLiteral("GPU"))})
    {
        auto* name = button->findChild<QLabel*>(QStringLiteral("hardwareName"));
        const QPoint hit = name->mapTo(home, name->rect().center());
        check(home->childAt(hit) == button, "hardware label intercepted card tap");
        mouse(button, QEvent::MouseButtonPress, 30);
        mouse(button, QEvent::MouseButtonRelease, 30);
        check(stack->currentIndex() == (button == card(QStringLiteral("CPU")) ? 1 : 2), "wrong detail page");
        stack->currentWidget()->findChild<QToolButton*>(QStringLiteral("backButton"))->click();
        check(stack->currentWidget() == home, "back button failed");
    }

    for (int page = 0; page <= 3; ++page)
    {
        stack->setCurrentIndex(page);
        for (ConnectionState state : {ConnectionState::Offline, ConnectionState::Delayed, ConnectionState::ParseError,
                                      ConnectionState::ServiceUnavailable, ConnectionState::NetworkUnavailable, ConnectionState::Online})
        {
            snapshot.connectionState = state;
            window.setSnapshot(snapshot);
            flushEvents();
            check(label("connectionText") == theme::connectionStateText(state), "wrong connection state");
            const QString time = label("lastUpdated");
            check(time.endsWith(QStringLiteral("01:01:01")), "last successful update missing");
            check(time.contains(QStringLiteral("上次")) == (state != ConnectionState::Online), "stale readings not identified");
        }
    }

    check(label("memoryValue") == QStringLiteral("6.0 / 16.0 GB"), "initial memory value");
    HistorySeries memory{QString::fromLatin1(history_id::kMemoryUsed), QStringLiteral("GB"), 30, 500, {}};
    memory.append({snapshot.receivedAt.toMSecsSinceEpoch(), 6.0}, 60);
    window.setHistorySeries({memory});
    flushEvents();
    HistoryChart* chart = nullptr;
    for (auto* widget : stack->currentWidget()->findChildren<QWidget*>())
    {
        if (auto* candidate = dynamic_cast<HistoryChart*>(widget))
            chart = candidate;
    }
    check(chart != nullptr, "memory chart missing");
    const QImage initialChart = chart->grab().toImage();
    stack->setCurrentIndex(0);
    snapshot.receivedAt = snapshot.receivedAt.addMSecs(500);
    snapshot.memory.used.value = 12.0;
    snapshot.memory.total.value.reset();
    snapshot.cpu.packagePower.value = 42.0;
    window.setSnapshot(snapshot);
    memory.append({snapshot.receivedAt.toMSecsSinceEpoch(), 12.0}, 60);
    window.setHistorySeries({memory});
    flushEvents();
    check(label("memoryValue") == QStringLiteral("12.0 / -- GB"), "partial memory value lost");
    check(!home->findChild<QWidget*>(QStringLiteral("memoryMeter"))->isVisible(), "percentage shown without total");
    stack->setCurrentIndex(3);
    check(label("memoryValue") == QStringLiteral("12.0 / -- GB"), "old memory value on reentry");
    check(chart->grab().toImage() != initialChart, "history lost while on dashboard");
    stack->setCurrentIndex(1);
    bool found = false;
    for (auto* widget : stack->currentWidget()->findChildren<QWidget*>())
    {
        if (dynamic_cast<HistoryChart*>(widget) && widget->accessibleDescription() == QStringLiteral("42.0 W"))
            found = true;
    }
    check(found, "current value waits for a history signal");

    stack->setCurrentIndex(2);
    snapshot.hasDiscreteGpu = false;
    snapshot.gpu = {};
    window.setSnapshot(snapshot);
    flushEvents();
    auto* gpu = card(QStringLiteral("GPU"));
    check(!gpu->isEnabled() && stack->currentWidget() == home, "missing GPU did not disable navigation");
    gpu->click();
    check(stack->currentWidget() == home && label("powerTitle") == QStringLiteral("CPU 功耗"), "invalid GPU entry or power title");
}

void testReadings()
{
    MainWindow window;
    window.show();
    auto* stack = window.findChild<QStackedWidget*>();
    MonitorSnapshot snapshot;
    snapshot.receivedAt = QDateTime::currentDateTime();
    snapshot.connectionState = ConnectionState::Online;
    snapshot.hasDiscreteGpu = true;
    snapshot.gpu.memoryUsed = {-1024.0, QStringLiteral("MB")};
    snapshot.memory.used = {-2.0, QStringLiteral("GB")};
    const auto update = [&]()
    {
        window.setSnapshot(snapshot);
        flushEvents();
        return stack->currentWidget()->findChild<QLabel*>(QStringLiteral("connectionText"));
    };
    auto* status = update();
    check(status->text().contains(QStringLiteral("暂无读数")) && status->property("connectionTone") == "warning",
        "empty online data shown as healthy");
    for (auto* label : stack->currentWidget()->findChildren<QLabel*>(QStringLiteral("metricValue")))
        check(label->text() == QStringLiteral("--"), "invalid capacity shown on dashboard");

    snapshot.cpu.packagePower = {0.0, QStringLiteral("W")};
    check(update()->text() == theme::connectionStateText(ConnectionState::Online), "zero power did not restore online state");
    snapshot.cpu.packagePower.value.reset();
    snapshot.cpu.sensorGroups = {{SensorCategory::Temperature, QStringLiteral("温度"),
        {{QStringLiteral("1"), QStringLiteral("Temperature"), QStringLiteral("CPU Package"), {61.0, QStringLiteral("°C")}}}}};
    stack->setCurrentIndex(1);
    check(update()->text() == theme::connectionStateText(ConnectionState::Online), "valid sensor reported as empty");
    auto* model = window.findChild<CpuSensorTree*>()->model();
    check(model->rowCount() == 2 && model->index(1, 0).data(Qt::AccessibleTextRole).toString() == QStringLiteral("CPU Package 61.0 °C"),
        "only CPU temperature hidden");
    const auto id = QStringLiteral("/intelcpu/0/temperature/0");
    snapshot.cpu.sensorGroups[0].sensors[0].sensorId = id;
    snapshot.cpu.sensorGroups[0].sensors[0].name.clear();
    update();
    check(model->index(1, 0).data(Qt::AccessibleTextRole).toString() == id + QStringLiteral(" 61.0 °C"),
        "unnamed sensor missing identifier");
    for (const auto& name : {QStringLiteral("Bus\nSpeed"), QStringLiteral("core  AVERAGE")})
    {
        snapshot.cpu.sensorGroups[0].sensors[0].name = name;
        check(update()->text().contains(QStringLiteral("暂无读数")) && model->rowCount() == 0,
            "hidden reading with extra whitespace counted as visible");
    }
    snapshot.cpu.sensorGroups[0].sensors[0].name = QStringLiteral("CPU Package");
    snapshot.cpu.sensorGroups[0].sensors[0].current.value.reset();
    check(update()->text().contains(QStringLiteral("暂无读数")), "empty sensor list did not update status");
    snapshot.connectionState = ConnectionState::Offline;
    check(update()->text() == theme::connectionStateText(ConnectionState::Offline), "empty readings obscured offline status");
}

void testDisplayBounds()
{
    MainWindow window;
    window.show();
    auto* stack = window.findChild<QStackedWidget*>();
    auto* home = stack->widget(0);
    auto snapshot = sample();
    snapshot.cpu.name = QStringLiteral("AMD\nRyzen\u2028Test");
    snapshot.gpu.name = QStringLiteral("External\nGPU\nName\nTest\nOne\nTwo\nThree\nFour");
    snapshot.cpu.usesGenericCoreClock = true;
    snapshot.cpu.maximumPCoreClock = {4750.0, QStringLiteral("MHz")};
    snapshot.cpu.packagePower.value = -12345678.9;
    snapshot.gpu.memoryUsed = {23456789.0, QStringLiteral("MB")};
    snapshot.cpuGpuTotalPower = {12347819.1, QStringLiteral("W")};
    snapshot.memory = {{123456.0, QStringLiteral("GB")}, {234567.0, QStringLiteral("GB")}};
    window.setSnapshot(snapshot);
    flushEvents();
    bool hasClock = false;
    bool hasNegative = false;
    for (auto* label : home->findChildren<QLabel*>())
    {
        if (!label->isVisible())
            continue;
        const auto name = label->objectName();
        if (name == QStringLiteral("hardwareName"))
        {
            check(label->text() == label->accessibleName().simplified(), "multiline model escaped the card");
        }
        if (name == QStringLiteral("metricLabel") && label->text() == QStringLiteral("核心最高频率"))
            hasClock = true;
        if (name == QStringLiteral("metricValue") || name == QStringLiteral("memoryValue") || name == QStringLiteral("powerValue"))
        {
            const int textWidth = label->fontMetrics().horizontalAdvance(label->text());
            if (textWidth > label->contentsRect().width())
            {
                qCritical() << name << label->text() << textWidth << label->contentsRect().width();
                fail("truncated numeric value");
            }
            if (label->text().startsWith(QStringLiteral("-1")) && label->text().contains(QStringLiteral("e7")))
                hasNegative = true;
        }
    }
    check(hasNegative, "compact reading lost sign or exponent");
    check(hasClock, "generic core frequency labeled P-Core");

    stack->setCurrentIndex(1);
    flushEvents();
    const auto chartTitle = [&]()
    {
        for (auto* widget : stack->currentWidget()->findChildren<QWidget*>())
        {
            if (dynamic_cast<HistoryChart*>(widget) && widget->accessibleDescription().endsWith(QStringLiteral("MHz")))
                return widget->accessibleName();
        }
        return QString{};
    };
    check(chartTitle() == QStringLiteral("核心最高频率"), "generic clock chart title");
    snapshot.cpu.usesGenericCoreClock = false;
    window.setSnapshot(snapshot);
    flushEvents();
    check(chartTitle() == QStringLiteral("P-Core 最高频率"), "P-Core title not restored when source changes");
}

void testCrossCardTouch()
{
    MainWindow window;
    window.show();
    window.setSnapshot(sample());
    flushEvents();
    auto* stack = window.findChild<QStackedWidget*>();
    MonitorCard* cpu = nullptr;
    MonitorCard* gpu = nullptr;
    for (auto* card : stack->widget(0)->findChildren<MonitorCard*>())
    {
        if (card->accessibleName() == QStringLiteral("CPU"))
            cpu = card;
        if (card->accessibleName() == QStringLiteral("GPU"))
            gpu = card;
    }
    check(cpu && gpu, "missing touch targets");

    // 同一帧中的触点到达各个子控件之前，需要在窗口层识别多指操作。
    using State = QEventPoint::State;
    QPointingDevice device(QStringLiteral("test"), 42, QInputDevice::DeviceType::TouchScreen,
        QPointingDevice::PointerType::Finger, QInputDevice::Capability::Position, 5, 0);
    const auto point = [&](int id, QWidget* card, State state)
    {
        const QPoint position = card->rect().center();
        return QEventPoint(id, state, card->mapTo(&window, position), card->mapToGlobal(position));
    };
    const auto send = [&](QEvent::Type type, const QList<QEventPoint>& points)
    {
        QTouchEvent event(type, &device, Qt::NoModifier, points);
        QApplication::sendEvent(window.windowHandle(), &event);
    };
    send(QEvent::TouchBegin, {point(1, cpu, State::Pressed)});
    check(cpu->isDown(), "first touch failed");
    send(QEvent::TouchUpdate, {point(1, cpu, State::Stationary), point(2, gpu, State::Pressed)});
    check(!cpu->isDown() && !gpu->isDown(), "cross-card touch kept a button pressed");
    send(QEvent::TouchEnd, {point(1, cpu, State::Released), point(2, gpu, State::Released)});
    check(stack->currentIndex() == 0, "two fingers triggered navigation");
    send(QEvent::TouchBegin, {point(1, gpu, State::Pressed)});
    check(gpu->isDown(), "new touch after cancellation failed");
    send(QEvent::TouchCancel, {});
    check(!gpu->isDown(), "native cancellation left a pressed button");
    send(QEvent::TouchBegin, {point(1, cpu, State::Pressed)});
    send(QEvent::TouchEnd, {point(1, cpu, State::Released)});
    check(stack->currentIndex() == 1, "reusing a cancelled touch ID lost the next click");

    flushEvents();
    auto* tree = window.findChild<CpuSensorTree*>();
    auto* viewport = tree->viewport();
    check(tree->verticalScrollBar()->maximum() >= 5, "touch test needs five scrollable rows");
    const auto drag = [&](State state, double y)
    {
        const QPointF local(20.0, y);
        return QEventPoint(1, state, viewport->mapTo(&window, local), viewport->mapToGlobal(local));
    };
    send(QEvent::TouchBegin, {drag(State::Pressed, 249.66666666666663)});
    send(QEvent::TouchEnd, {drag(State::Released, 149.66666666666666)});
    check(tree->verticalScrollBar()->value() == 5, "fractional display scaling lost a row");
    send(QEvent::TouchBegin, {drag(State::Pressed, 100.0)});
    send(QEvent::TouchEnd, {drag(State::Released, 119.9)});
    check(tree->verticalScrollBar()->value() == 5, "short drag rounded up to a full row");
}

void testDeepScroll()
{
    CpuSensorTree tree;
    tree.resize(262, 445);
    tree.show();
    SensorGroup group{SensorCategory::Clock, QStringLiteral("频率"), {}};
    for (int i = 0; i < 384; ++i)
    {
        group.sensors.append({QString::number(i), QStringLiteral("Clock"),
            QStringLiteral("Core #%1").arg(i), {3200.0, QStringLiteral("MHz")}});
    }
    tree.setGroups({group});
    tree.doItemsLayout();
    for (int pass = 0; pass < 10; ++pass)
        flushEvents();

    QScrollBar* bar = tree.verticalScrollBar();
    bar->setValue(260);
    const auto firstVisible = [&]() { return tree.indexAt(QPoint(5, 5)).data().toString(); };
    const QString anchor = firstVisible();
    check(bar->value() == 260 && !anchor.isEmpty(), "test list not fully laid out");

    group.sensors.removeLast();
    tree.setGroups({group});
    for (int pass = 0; pass < 10; ++pass)
        flushEvents();
    check(bar->value() == 260 && firstVisible() == anchor, "list jumped after tail removal");

    group.sensors.removeFirst();
    tree.setGroups({group});
    flushEvents();
    check(firstVisible() == anchor, "sensor moved when rows above it changed");

    SensorGroup other{SensorCategory::Voltage, QStringLiteral("电压"), group.sensors.mid(120)};
    group.sensors.resize(120);
    tree.setGroups({group, other});
    bar->setValue(121);
    const QString heading = firstVisible();
    check(heading.startsWith(QStringLiteral("电压")), "test did not align group heading");
    group.sensors.removeFirst();
    tree.setGroups({group, other});
    flushEvents();
    check(firstVisible() == heading, "group heading scrolled away after removal");
    tree.setGroups({other});
    flushEvents();
    check(bar->value() == 0 && firstVisible() == heading, "first group lost its heading when prior group disappeared");

    other.sensors[20].sensorId = other.sensors.at(70).sensorId;
    tree.setGroups({other});
    flushEvents();
    bar->setValue(71);
    const auto duplicate = firstVisible();
    check(duplicate == other.sensors.at(70).name, "test did not reach the second duplicate");
    other.sensors.removeLast();
    tree.setGroups({other});
    flushEvents();
    check(bar->value() == 71 && firstVisible() == duplicate, "tail removal jumped to the first matching identifier");

    group.sensors.resize(8);
    tree.setGroups({group});
    flushEvents();
    check(bar->value() == 0 && !firstVisible().isEmpty(), "shortened list left a blank viewport");
}

} // namespace

int main(int argc, char** argv)
{
    QApplication app(argc, argv);
    testDisplayBounds();
    testEmptyHistory();
    testReadings();
    testCrossCardTouch();
    testDeepScroll();
    testHistoryWindow();
    testChartGaps();
    testSensorUpdates();
    testCachedSensorValues();
    testPages();
    return EXIT_SUCCESS;
}
