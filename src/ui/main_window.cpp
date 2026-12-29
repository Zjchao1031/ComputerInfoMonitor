#include "ui/main_window.h"

#include "ui/cpu_detail_page.h"
#include "ui/dashboard_page.h"
#include "ui/gpu_detail_page.h"
#include "ui/memory_detail_page.h"
#include "ui/theme.h"

#include <QCloseEvent>
#include <QCoreApplication>
#include <QEvent>
#include <QGuiApplication>
#include <QMouseEvent>
#include <QPalette>
#include <QPaintEvent>
#include <QPainter>
#include <QPixmap>
#include <QStackedWidget>
#include <QStringLiteral>
#include <QTimer>
#include <QTouchEvent>
#include <QVBoxLayout>
#include <QWidget>
#include <QWindow>

namespace monitor
{

namespace
{

class BackgroundWidget final : public QWidget
{
public:
    explicit BackgroundWidget(QWidget* parent = nullptr)
        : QWidget(parent)
        , m_backgroundPixmap(QStringLiteral(":/images/interface-background.png"))
    {
        setObjectName(QStringLiteral("centralWidget"));
        setAttribute(Qt::WA_OpaquePaintEvent, true);
        setAutoFillBackground(false);
    }

protected:
    void paintEvent(QPaintEvent* event) override
    {
        Q_UNUSED(event)

        QPainter painter(this);
        painter.drawPixmap(rect(), m_backgroundPixmap);
    }

private:
    QPixmap m_backgroundPixmap;
};

// 背景两侧和底部均有高亮电路图形，内容需要保持在中央安全区内。
constexpr int kSafeAreaLeft = 180;
constexpr int kSafeAreaTop = 29;
constexpr int kSafeAreaRight = 180;
constexpr int kSafeAreaBottom = 82;

} // namespace

MainWindow::MainWindow(QWidget* parent)
    : QMainWindow(parent)
{
    setWindowTitle(QStringLiteral("电脑信息监控终端"));
    setFixedSize(1024, 600);

    auto* centralWidget = new BackgroundWidget(this);

    auto* rootLayout = new QVBoxLayout(centralWidget);
    rootLayout->setContentsMargins(kSafeAreaLeft, kSafeAreaTop, kSafeAreaRight, kSafeAreaBottom);
    rootLayout->setSpacing(0);

    m_pageStack = new QStackedWidget(centralWidget);
    m_pageStack->setObjectName(QStringLiteral("pageStack"));
    m_pageStack->setAttribute(Qt::WA_StyledBackground, true);

    m_dashboardPage = new DashboardPage(m_pageStack);
    m_cpuDetailPage = new CpuDetailPage(m_pageStack);
    m_gpuDetailPage = new GpuDetailPage(m_pageStack);
    m_memoryDetailPage = new MemoryDetailPage(m_pageStack);

    connect(m_dashboardPage, &DashboardPage::cpuRequested, this, &MainWindow::showCpuDetailPage);
    connect(m_dashboardPage, &DashboardPage::gpuRequested, this, &MainWindow::showGpuDetailPage);
    connect(m_dashboardPage, &DashboardPage::memoryRequested, this, &MainWindow::showMemoryDetailPage);
    connect(m_cpuDetailPage, &CpuDetailPage::backRequested, this, &MainWindow::showDashboardPage);
    connect(m_gpuDetailPage, &GpuDetailPage::backRequested, this, &MainWindow::showDashboardPage);
    connect(m_memoryDetailPage, &MemoryDetailPage::backRequested, this, &MainWindow::showDashboardPage);

    m_pageStack->addWidget(m_dashboardPage);
    m_pageStack->addWidget(m_cpuDetailPage);
    m_pageStack->addWidget(m_gpuDetailPage);
    m_pageStack->addWidget(m_memoryDetailPage);
    m_pageStack->setCurrentWidget(m_dashboardPage);
    connect(m_pageStack, &QStackedWidget::currentChanged, this, &MainWindow::handleCurrentPageChanged);
    setPageUpdatesEnabled(m_pageStack->currentIndex());

    rootLayout->addWidget(m_pageStack);
    setCentralWidget(centralWidget);
    setStyleSheet(theme::styleSheet());

    setSnapshot(MonitorSnapshot{});
}

void MainWindow::setSnapshot(const MonitorSnapshot& snapshot)
{
    m_latestSnapshot = snapshot;

    if (!snapshot.hasDiscreteGpu && currentPageId() == PageId::Gpu)
    {
        m_pageStack->setCurrentWidget(m_dashboardPage);
        return;
    }

    markCurrentPageDirty();
    scheduleCurrentPageRefresh();
}

void MainWindow::setHistorySeries(const QVector<HistorySeries>& histories)
{
    // 保存隐式共享的完整窗口，切页时可立即显示最近一段采样，隐藏页不重绘。
    m_histories = histories;
    if (currentPageId() == PageId::Dashboard)
        return;

    markCurrentPageDirty();
    scheduleCurrentPageRefresh();
}

void MainWindow::prepareForShutdown()
{
    if (m_shutdownPrepared)
        return;

    m_shutdownPrepared = true;

    auto* shutdownOverlay = new QWidget(this);
    shutdownOverlay->setAutoFillBackground(true);

    QPalette overlayPalette = shutdownOverlay->palette();
    overlayPalette.setColor(QPalette::Window, Qt::black);
    shutdownOverlay->setPalette(overlayPalette);
    shutdownOverlay->setGeometry(rect());
    shutdownOverlay->show();
    shutdownOverlay->raise();
    shutdownOverlay->repaint();

    QCoreApplication::sendPostedEvents(shutdownOverlay, QEvent::Paint);
    QGuiApplication::sync();
}

void MainWindow::closeEvent(QCloseEvent* event)
{
    event->ignore();
    if (m_shutdownRequested)
        return;

    m_shutdownRequested = true;
    QCoreApplication::quit();
}

void MainWindow::showEvent(QShowEvent* event)
{
    QMainWindow::showEvent(event);
    if (auto* handle = windowHandle())
        handle->installEventFilter(this);
}

void MainWindow::cancelTouch(const QPointingDevice* device)
{
    if (!m_touchTarget)
        return;

    QTouchEvent cancel(QEvent::TouchCancel, device);
    QCoreApplication::sendEvent(m_touchTarget, &cancel);
    m_touchTarget.clear();
}

bool MainWindow::eventFilter(QObject* watched, QEvent* event)
{
    if (watched != windowHandle())
        return QMainWindow::eventFilter(watched, event);

    const auto type = event->type();
    if (type == QEvent::MouseButtonPress || type == QEvent::MouseButtonRelease || type == QEvent::MouseMove)
    {
        const auto* mouse = static_cast<QMouseEvent*>(event);
        if (mouse->source() == Qt::MouseEventSynthesizedByQt)
        {
            if (type == QEvent::MouseMove)
                return m_multiTouch;
            m_synthesizedMouseDown = type == QEvent::MouseButtonPress;
        }
        return false;
    }

    if (type != QEvent::TouchBegin && type != QEvent::TouchUpdate && type != QEvent::TouchEnd && type != QEvent::TouchCancel)
        return QMainWindow::eventFilter(watched, event);

    return handleWindowTouch(static_cast<QTouchEvent*>(event));
}

bool MainWindow::handleWindowTouch(QTouchEvent* event)
{
    const auto type = event->type();
    if (type == QEvent::TouchCancel || type == QEvent::TouchBegin)
    {
        m_multiTouch = false;
        cancelTouch(event->pointingDevice());
        if (type == QEvent::TouchCancel)
            return false;
    }

    // Qt 会把同一帧拆成不同控件上的单指事件，需在分发前取消整个手势。
    if (!m_multiTouch && event->points().size() > 1)
    {
        m_multiTouch = true;
        cancelTouch(event->pointingDevice());
    }
    if (m_multiTouch)
    {
        if (type == QEvent::TouchEnd)
            m_multiTouch = false;
        // 保留滚动条已合成的鼠标释放事件。
        event->setAccepted(!m_synthesizedMouseDown);
        return true;
    }

    // 原生取消后触点 ID 可能马上复用。每次以首触位置选定目标，整段手势都发给它。
    if (type == QEvent::TouchBegin && event->points().size() == 1)
    {
        m_touchTarget = childAt(mapFromGlobal(event->points().constFirst().globalPosition()).toPoint());
        while (m_touchTarget && !m_touchTarget->testAttribute(Qt::WA_AcceptTouchEvents))
            m_touchTarget = m_touchTarget->parentWidget();
    }
    if (!m_touchTarget)
    {
        if (!m_synthesizedMouseDown || type == QEvent::TouchBegin)
            return false;
        event->ignore();
        return true;
    }

    QCoreApplication::sendEvent(m_touchTarget, event);
    if (type == QEvent::TouchEnd)
        m_touchTarget.clear();
    event->accept();
    return true;
}

void MainWindow::showPage(QWidget* page)
{
    m_pageStack->setCurrentWidget(page);
}

void MainWindow::showDashboardPage()
{
    showPage(m_dashboardPage);
}

void MainWindow::showCpuDetailPage()
{
    showPage(m_cpuDetailPage);
}

void MainWindow::showGpuDetailPage()
{
    if (m_latestSnapshot.hasDiscreteGpu)
        showPage(m_gpuDetailPage);
}

void MainWindow::showMemoryDetailPage()
{
    showPage(m_memoryDetailPage);
}

void MainWindow::handleCurrentPageChanged(int index)
{
    setPageUpdatesEnabled(index);
    refreshCurrentPage();
}

void MainWindow::setPageUpdatesEnabled(int currentIndex)
{
    for (int index = 0; index < m_pageStack->count(); ++index)
        m_pageStack->widget(index)->setUpdatesEnabled(index == currentIndex);
}

void MainWindow::markCurrentPageDirty()
{
    const PageId page = currentPageId();
    if (page == PageId::Count)
        return;

    m_pageDirty[static_cast<std::size_t>(page)] = true;
}

void MainWindow::scheduleCurrentPageRefresh()
{
    if (m_pageRefreshScheduled)
        return;

    m_pageRefreshScheduled = true;
    QTimer::singleShot(0, this, [this]()
    {
        m_pageRefreshScheduled = false;
        refreshCurrentPageIfDirty();
    });
}

void MainWindow::refreshCurrentPage()
{
    const PageId page = currentPageId();
    if (page == PageId::Count)
        return;

    m_pageDirty[static_cast<std::size_t>(page)] = false;
    refreshPage(page);
}

void MainWindow::refreshCurrentPageIfDirty()
{
    const PageId page = currentPageId();
    if (page == PageId::Count)
        return;

    bool& dirty = m_pageDirty[static_cast<std::size_t>(page)];
    if (!dirty)
        return;

    refreshCurrentPage();
}

void MainWindow::refreshPage(PageId page)
{
    switch (page)
    {
    case PageId::Dashboard:
        m_dashboardPage->setSnapshot(m_latestSnapshot);
        break;
    case PageId::Cpu:
        m_cpuDetailPage->setSnapshot(m_latestSnapshot, m_histories);
        break;
    case PageId::Gpu:
        m_gpuDetailPage->setSnapshot(m_latestSnapshot, m_histories);
        break;
    case PageId::Memory:
        m_memoryDetailPage->setSnapshot(m_latestSnapshot, m_histories);
        break;
    case PageId::Count:
        break;
    }
}

MainWindow::PageId MainWindow::currentPageId() const noexcept
{
    const QWidget* currentPage = m_pageStack->currentWidget();
    if (currentPage == m_dashboardPage)
        return PageId::Dashboard;
    if (currentPage == m_cpuDetailPage)
        return PageId::Cpu;
    if (currentPage == m_gpuDetailPage)
        return PageId::Gpu;
    if (currentPage == m_memoryDetailPage)
        return PageId::Memory;

    return PageId::Count;
}

} // namespace monitor
