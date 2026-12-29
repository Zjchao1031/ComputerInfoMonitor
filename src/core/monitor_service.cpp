#include "core/monitor_service.h"

#include "core/fixed_parameters.h"
#include "lhm_parser_worker.h"
#include "model/history_series_ids.h"

#include <QDateTime>
#include <QMetaType>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QTimer>
#include <QUrl>
#include <QVariant>

#include <algorithm>
#include <limits>
#include <utility>

namespace monitor
{

namespace
{

constexpr int kReferenceRefreshPeriodMs = 500;

qint64 extraRefreshWait(int refreshPeriodMs)
{
    // 成功后才安排下一次轮询。慢刷新多出的计划等待不算延迟，默认及更快周期保留原阈值。
    return std::max(0, refreshPeriodMs - kReferenceRefreshPeriodMs);
}

ConnectionState connectionStateForNetworkError(QNetworkReply::NetworkError error)
{
    switch (error)
    {
    case QNetworkReply::HostNotFoundError:
    case QNetworkReply::NetworkSessionFailedError:
    case QNetworkReply::TemporaryNetworkFailureError:
    case QNetworkReply::UnknownNetworkError:
        return ConnectionState::NetworkUnavailable;
    case QNetworkReply::NoError:
        return ConnectionState::Online;
    default:
        return ConnectionState::ServiceUnavailable;
    }
}

bool responseLengthIsComplete(QNetworkReply* reply, const QByteArray& payload)
{
    const QVariant contentLengthValue = reply->header(QNetworkRequest::ContentLengthHeader);
    if (!contentLengthValue.isValid())
        return true;

    bool conversionSucceeded = false;
    const qint64 contentLength = contentLengthValue.toLongLong(&conversionSucceeded);
    if (!conversionSucceeded || contentLength < 0)
        return true;

    return payload.size() == contentLength;
}

} // namespace

MonitorService::MonitorService(AppConfig config, QObject* parent)
    : QObject(parent)
    , m_config(std::move(config))
    , m_networkManager(new QNetworkAccessManager(this))
    , m_refreshTimer(new QTimer(this))
    , m_connectionTimeoutTimer(new QTimer(this))
    , m_readTimeoutTimer(new QTimer(this))
    , m_statusTimer(new QTimer(this))
{
    m_refreshTimer->setSingleShot(true);
    m_connectionTimeoutTimer->setSingleShot(true);
    m_readTimeoutTimer->setSingleShot(true);
    m_statusTimer->setSingleShot(true);
    m_statusTimer->setTimerType(Qt::PreciseTimer);

    connect(m_refreshTimer, &QTimer::timeout, this, &MonitorService::startRequest);
    connect(m_connectionTimeoutTimer, &QTimer::timeout, this, &MonitorService::handleConnectionTimeout);
    connect(m_readTimeoutTimer, &QTimer::timeout, this, &MonitorService::handleReadTimeout);
    connect(m_statusTimer, &QTimer::timeout, this, &MonitorService::updateConnectionState);

    qRegisterMetaType<MonitorSnapshot>("monitor::MonitorSnapshot");
    m_parserThread.setObjectName(QStringLiteral("LhmParserThread"));
    m_parserWorker = new LhmParserWorker;
    m_parserWorker->moveToThread(&m_parserThread);
    connect(&m_parserThread, &QThread::finished, m_parserWorker, &QObject::deleteLater);
    connect(this, &MonitorService::parseRequested, m_parserWorker, &LhmParserWorker::parse, Qt::QueuedConnection);
    connect(m_parserWorker, &LhmParserWorker::parseSucceeded, this, &MonitorService::handleParseSucceeded, Qt::QueuedConnection);
    connect(m_parserWorker, &LhmParserWorker::parseFailed, this, &MonitorService::handleParseFailed, Qt::QueuedConnection);
    m_parserThread.start();

    m_histories.reserve(8);
}

MonitorService::~MonitorService()
{
    stop();
    m_parserThread.quit();
    m_parserThread.wait();
    m_parserWorker = nullptr;
}

void MonitorService::stop()
{
    m_started = false;
    m_startNewHistorySegment = true;
    m_refreshTimer->stop();
    m_connectionTimeoutTimer->stop();
    m_readTimeoutTimer->stop();
    m_statusTimer->stop();

    releaseNetworkReply(true);
    m_requestActive = false;
}

void MonitorService::start()
{
    if (m_started)
        return;

    m_started = true;
    updateConnectionState();
    startRequest();
}

void MonitorService::startRequest()
{
    if (!m_started || m_requestActive)
        return;

    m_requestActive = true;
    m_responseHeadersReceived = false;
    m_terminalFailureHandled = false;
    m_activeRequestSerial = ++m_requestSerial;

    QUrl url;
    url.setScheme(QStringLiteral("http"));
    url.setHost(m_config.pcIpAddress());
    url.setPort(static_cast<int>(m_config.lhmPort()));
    url.setPath(QString::fromLatin1(fixed::kDataPath));

    QNetworkRequest request(url);
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QVariant::fromValue(QNetworkRequest::ManualRedirectPolicy));
    request.setRawHeader(QByteArrayLiteral("Accept-Encoding"), QByteArrayLiteral("identity"));

    m_reply = m_networkManager->get(request);
    connect(m_reply.data(), &QNetworkReply::metaDataChanged, this, &MonitorService::handleReplyMetaDataChanged);
    connect(m_reply.data(), &QNetworkReply::finished, this, &MonitorService::handleReplyFinished);
    m_connectionTimeoutTimer->start(fixed::kConnectionTimeoutMs);
}

void MonitorService::handleReplyMetaDataChanged()
{
    if (!m_requestActive || m_responseHeadersReceived || m_reply.isNull() || m_terminalFailureHandled)
        return;

    const QVariant statusCode = m_reply->attribute(QNetworkRequest::HttpStatusCodeAttribute);
    if (!statusCode.isValid())
        return;

    m_responseHeadersReceived = true;
    m_connectionTimeoutTimer->stop();
    m_readTimeoutTimer->start(fixed::kReadTimeoutMs);
}

void MonitorService::handleReplyFinished()
{
    if (!m_requestActive || m_reply.isNull() || m_terminalFailureHandled)
        return;

    QNetworkReply* reply = m_reply.data();
    m_connectionTimeoutTimer->stop();
    m_readTimeoutTimer->stop();

    if (reply->error() != QNetworkReply::NoError)
    {
        finishWithFailure(connectionStateForNetworkError(reply->error()), false);
        return;
    }

    const QVariant statusCode = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute);
    if (!statusCode.isValid() || statusCode.toInt() != 200)
    {
        finishWithFailure(ConnectionState::ServiceUnavailable, false);
        return;
    }

    const QByteArray payload = reply->readAll();
    if (!responseLengthIsComplete(reply, payload))
    {
        finishWithFailure(ConnectionState::ParseError, false);
        return;
    }

    const quint64 requestSerial = m_activeRequestSerial;
    releaseNetworkReply(false);
    emit parseRequested(requestSerial, payload);
}

void MonitorService::handleConnectionTimeout()
{
    if (m_requestActive && !m_responseHeadersReceived)
        finishWithFailure(ConnectionState::ServiceUnavailable, true);
}

void MonitorService::handleReadTimeout()
{
    if (m_requestActive)
        finishWithFailure(ConnectionState::ServiceUnavailable, true);
}

void MonitorService::finishWithFailure(ConnectionState failureState, bool abortRequest)
{
    if (!m_requestActive || m_terminalFailureHandled)
        return;

    m_terminalFailureHandled = true;
    releaseNetworkReply(abortRequest);
    m_requestActive = false;
    ++m_consecutiveFailures;
    m_lastFailureState = failureState;
    updateConnectionState();
    scheduleNextRequest();
}

void MonitorService::handleParseSucceeded(quint64 requestSerial, const MonitorSnapshot& snapshot)
{
    if (!isActiveRequest(requestSerial))
        return;

    const ConnectionState previousState = m_latestSnapshot.connectionState;
    MonitorSnapshot received = snapshot;
    received.connectionState = ConnectionState::Online;
    received.receivedAt = QDateTime::currentDateTime();
    // 同一 CPU 短时缺测时只沿用频率标题，空读数仍在曲线上留下断点。
    if (!received.cpu.maximumPCoreClock.value && m_latestSnapshot.receivedAt.isValid()
        && received.cpu.name == m_latestSnapshot.cpu.name)
        received.cpu.usesGenericCoreClock = m_latestSnapshot.cpu.usesGenericCoreClock;
    appendHistory(received);
    m_latestSnapshot = std::move(received);
    m_consecutiveFailures = 0;
    m_lastFailureState = ConnectionState::Online;
    m_lastSuccessAgeTimer.start();

    m_requestActive = false;
    updateConnectionState();
    if (previousState != ConnectionState::Online)
        emit connectionStateChanged(ConnectionState::Online);

    emit snapshotUpdated(m_latestSnapshot);
    emit historyUpdated(m_histories);
    scheduleNextRequest();
}

void MonitorService::handleParseFailed(quint64 requestSerial, const QString& errorMessage)
{
    if (!isActiveRequest(requestSerial))
        return;

    Q_UNUSED(errorMessage)
    finishWithFailure(ConnectionState::ParseError, false);
}

void MonitorService::releaseNetworkReply(bool abortRequest)
{
    m_connectionTimeoutTimer->stop();
    m_readTimeoutTimer->stop();

    if (!m_reply.isNull())
    {
        QNetworkReply* reply = m_reply.data();
        m_reply.clear();
        QObject::disconnect(reply, nullptr, this, nullptr);
        if (abortRequest)
            reply->abort();
        reply->deleteLater();
    }
}

bool MonitorService::isActiveRequest(quint64 requestSerial) const
{
    return m_started && m_requestActive && requestSerial == m_activeRequestSerial;
}

void MonitorService::scheduleNextRequest()
{
    if (m_started)
        m_refreshTimer->start(m_config.refreshPeriodMs());
}

void MonitorService::appendHistory(const MonitorSnapshot& snapshot)
{
    // 同一帧的所有指标共用毫秒时间戳，绘图时无需对每个点做本地时区转换。
    const qint64 now = snapshot.receivedAt.toMSecsSinceEpoch();
    // 请求用时也会拉长采样间隔。健康的慢响应可以连线，故障、停采和过期数据不能连线。
    const qint64 delayedAt = extraRefreshWait(m_config.refreshPeriodMs()) + fixed::kDelayedDataThresholdMs;
    const qint64 gap = m_latestSnapshot.receivedAt.msecsTo(snapshot.receivedAt);
    const bool continuous = !m_startNewHistorySegment && m_latestSnapshot.connectionState == ConnectionState::Online
        && gap > 0 && gap < delayedAt && m_lastSuccessAgeTimer.isValid() && m_lastSuccessAgeTimer.elapsed() < delayedAt;
    const auto link = continuous ? HistoryPoint::Link::Continuous : HistoryPoint::Link::Gap;
    m_startNewHistorySegment = false;
    const bool cpuChanged = snapshot.cpu.name != m_latestSnapshot.cpu.name;
    const bool gpuChanged = snapshot.hasDiscreteGpu != m_latestSnapshot.hasDiscreteGpu || snapshot.gpu.name != m_latestSnapshot.gpu.name;
    qsizetype index = 0;
    const auto append = [&](const char* id, const MetricValue& metric, bool reset)
    {
        if (index == m_histories.size())
            m_histories.append({QString::fromLatin1(id), metric.unit, m_config.historyWindowSeconds(), m_config.refreshPeriodMs(), {}});

        HistorySeries& history = m_histories[index++];
        if (reset || history.unit != metric.unit)
        {
            history.points.clear();
            history.unit = metric.unit;
        }
        history.append({now, metric.value, link}, m_config.historySampleCapacity());
    };

    append(history_id::kCpuPower, snapshot.cpu.packagePower, cpuChanged);
    append(history_id::kCpuClock, snapshot.cpu.maximumPCoreClock,
        cpuChanged || snapshot.cpu.usesGenericCoreClock != m_latestSnapshot.cpu.usesGenericCoreClock);
    append(history_id::kCpuTemperature, snapshot.cpu.coreMaximumTemperature, cpuChanged);
    append(history_id::kGpuPower, snapshot.gpu.packagePower, gpuChanged);
    append(history_id::kGpuClock, snapshot.gpu.coreClock, gpuChanged);
    append(history_id::kGpuTemperature, snapshot.gpu.coreTemperature, gpuChanged);
    append(history_id::kGpuMemoryUsed, snapshot.gpu.memoryUsed, gpuChanged);
    append(history_id::kMemoryUsed, snapshot.memory.used, false);
}

void MonitorService::updateConnectionState()
{
    if (!m_started)
        return;

    const qint64 extraWait = extraRefreshWait(m_config.refreshPeriodMs());
    const qint64 delayedAt = extraWait + fixed::kDelayedDataThresholdMs;
    const qint64 offlineAt = extraWait + fixed::kOfflineDataThresholdMs;
    const qint64 age = m_lastSuccessAgeTimer.isValid() ? m_lastSuccessAgeTimer.elapsed() : -1;
    ConnectionState desiredState = ConnectionState::Starting;

    if (m_consecutiveFailures >= 5 || age >= offlineAt)
        desiredState = ConnectionState::Offline;
    else if (m_consecutiveFailures >= 3 || age >= delayedAt)
        desiredState = ConnectionState::Delayed;
    else if (m_consecutiveFailures > 0)
        desiredState = m_lastFailureState;
    else if (age >= 0)
        desiredState = ConnectionState::Online;

    // 请求完成时会立即重评。空闲期间只在下一个可能改变显示状态的时刻检查。
    if (age >= 0 && desiredState != ConnectionState::Offline)
    {
        const qint64 next = desiredState == ConnectionState::Delayed ? offlineAt : delayedAt;
        const auto wait = std::min<qint64>(next - age, std::numeric_limits<int>::max());
        m_statusTimer->start(static_cast<int>(wait));
    }
    else
    {
        m_statusTimer->stop();
    }

    if (desiredState == m_latestSnapshot.connectionState)
        return;

    m_latestSnapshot.connectionState = desiredState;
    emit connectionStateChanged(desiredState);
    emit snapshotUpdated(m_latestSnapshot);
}

} // namespace monitor

