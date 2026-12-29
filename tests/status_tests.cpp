#include "core/monitor_service.h"
#include "model/history_series_ids.h"

#include <QCoreApplication>
#include <QFile>
#include <QNetworkProxy>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTemporaryDir>
#include <QTimer>

#include <cstdlib>

using namespace monitor;

int main(int argc, char** argv)
{
    QCoreApplication app(argc, argv);
    const bool checkHistory = app.arguments().contains(QStringLiteral("--history"));
    QNetworkProxy::setApplicationProxy(QNetworkProxy::NoProxy);
    QTcpServer server;
    QTemporaryDir dir;
    if (!server.listen(QHostAddress::LocalHost) || !dir.isValid())
    {
        qCritical() << "Loopback test setup failed" << server.errorString() << dir.errorString();
        return EXIT_FAILURE;
    }

    QFile ini(dir.filePath(QStringLiteral("monitor.ini")));
    const QByteArray config = "[server]\npc_ip=127.0.0.1\nport=" + QByteArray::number(server.serverPort())
        + "\n[monitor]\nhistory_window_seconds=60\nrefresh_period_ms=" + (checkHistory ? "250\n" : "3500\n");
    if (!ini.open(QFile::WriteOnly) || ini.write(config) != config.size())
    {
        qCritical() << ini.errorString();
        return EXIT_FAILURE;
    }
    ini.close();
    QString error;
    const auto settings = AppConfig::loadFromFile(ini.fileName(), error);
    if (!settings)
    {
        qCritical() << error;
        return EXIT_FAILURE;
    }

    // 状态测试在第二次请求返回 503，历史测试在故障前增加一次健康的慢响应。
    int requests = 0;
    QObject::connect(&server, &QTcpServer::newConnection, &app, [&]()
    {
        auto* client = server.nextPendingConnection();
        QObject::connect(client, &QTcpSocket::disconnected, client, &QObject::deleteLater);
        QObject::connect(client, &QTcpSocket::readyRead, client, [client, &requests, checkHistory]()
        {
            if (!client->peek(8192).contains("\r\n\r\n"))
                return;

            client->readAll();
            if (++requests != (checkHistory ? 3 : 2))
            {
                QByteArray body = R"({"Children":[{"HardwareId":"/amdcpu/0","Text":"Test CPU","Children":[
                    {"Type":"Power","SensorId":"/amdcpu/0/power/0","Text":"CPU Package","Value":"40 W"},
                    {"Type":"Clock","SensorId":"/amdcpu/0/clock/1","Text":"Core #1","Value":"4750 MHz"}
                ]}]})";
                // P-Core 暂时缺测后恢复，第五次请求才真正切换到普通核心。
                if (checkHistory && requests < 5)
                {
                    body.replace("Core #1", "P-Core #1");
                    body.replace("4750 MHz", requests == 2 ? "N/A" : "5100 MHz");
                }
                client->write("HTTP/1.1 200 OK\r\nConnection: close\r\nContent-Length: "
                    + QByteArray::number(body.size()) + "\r\n\r\n");
                QTimer::singleShot(checkHistory && requests == 2 ? 220 : 0, client, [client, body]()
                {
                    client->write(body);
                    client->disconnectFromHost();
                });
            }
            else
            {
                client->write("HTTP/1.1 503 Service Unavailable\r\nConnection: close\r\nContent-Length: 0\r\n\r\n");
                client->disconnectFromHost();
            }
        });
    });

    MonitorService service(*settings);
    if (checkHistory)
    {
        bool genericClock = false;
        QObject::connect(&service, &MonitorService::snapshotUpdated, &app, [&](const MonitorSnapshot& snapshot)
        {
            genericClock = snapshot.cpu.usesGenericCoreClock;
        });
        QObject::connect(&service, &MonitorService::historyUpdated, &app, [&](const QVector<HistorySeries>& histories)
        {
            if (genericClock != (requests >= 5))
            {
                qCritical() << "Incorrect clock title at request" << requests;
                app.exit(EXIT_FAILURE);
                return;
            }
            if (requests < 4)
                return;

            const auto* power = findHistorySeries(histories, history_id::kCpuPower);
            const auto* clock = findHistorySeries(histories, history_id::kCpuClock);
            if (!power || !clock || power->points.size() != requests - 1
                || power->points.at(1).link != HistoryPoint::Link::Continuous
                || power->points.at(2).link != HistoryPoint::Link::Gap)
            {
                qCritical() << "Incorrect continuity across a slow response or a failed request";
                app.exit(EXIT_FAILURE);
                return;
            }
            if (requests == 4 && clock->points.size() == 3 && !clock->points.at(1).value
                && clock->points.constLast().value == 5100.0)
                return;
            if (requests == 5 && clock->points.size() == 1 && clock->points.constFirst().value == 4750.0)
            {
                app.quit();
                return;
            }
            qCritical() << "Clock history mixed sources or lost samples at request" << requests;
            app.exit(EXIT_FAILURE);
        });
        service.start();
        return app.exec();
    }

    const QVector<ConnectionState> expected{ConnectionState::Online, ConnectionState::ServiceUnavailable, ConnectionState::Delayed};
    int seen = 0;
    QObject::connect(&service, &MonitorService::snapshotUpdated, &app, [&](const MonitorSnapshot& snapshot)
    {
        if (snapshot.connectionState != expected.at(seen) || snapshot.cpu.packagePower.value != 40.0
            || snapshot.cpu.maximumPCoreClock.value != 4750.0 || !snapshot.cpu.usesGenericCoreClock)
        {
            qCritical() << "Unexpected status" << static_cast<int>(snapshot.connectionState) << "after" << requests << "requests";
            app.exit(EXIT_FAILURE);
            return;
        }
        if (++seen == expected.size())
            app.quit();
    });
    service.start();
    return app.exec();
}
