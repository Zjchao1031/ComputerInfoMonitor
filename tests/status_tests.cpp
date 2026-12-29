#include "core/monitor_service.h"

#include <QCoreApplication>
#include <QFile>
#include <QNetworkProxy>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTemporaryDir>

#include <cstdlib>

using namespace monitor;

int main(int argc, char** argv)
{
    QCoreApplication app(argc, argv);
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
        + "\n[monitor]\nhistory_window_seconds=60\nrefresh_period_ms=3500\n";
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

    // 第一次请求成功，第二次服务故障。计划内的等待不能掩盖真正的 503。
    int requests = 0;
    QObject::connect(&server, &QTcpServer::newConnection, &app, [&]()
    {
        auto* client = server.nextPendingConnection();
        QObject::connect(client, &QTcpSocket::disconnected, client, &QObject::deleteLater);
        QObject::connect(client, &QTcpSocket::readyRead, client, [client, &requests]()
        {
            if (!client->peek(8192).contains("\r\n\r\n"))
                return;

            client->readAll();
            if (++requests == 1)
            {
                const QByteArray body = R"({"Children":[{"HardwareId":"/intelcpu/0","Text":"Test CPU","Children":[{"Type":"Power","SensorId":"/intelcpu/0/power/0","Text":"CPU Package","Value":"40 W"}]}]})";
                client->write("HTTP/1.1 200 OK\r\nConnection: close\r\nContent-Length: "
                    + QByteArray::number(body.size()) + "\r\n\r\n" + body);
            }
            else
            {
                client->write("HTTP/1.1 503 Service Unavailable\r\nConnection: close\r\nContent-Length: 0\r\n\r\n");
            }
            client->disconnectFromHost();
        });
    });

    MonitorService service(*settings);
    const QVector<ConnectionState> expected{ConnectionState::Online, ConnectionState::ServiceUnavailable, ConnectionState::Delayed};
    int seen = 0;
    QObject::connect(&service, &MonitorService::snapshotUpdated, &app, [&](const MonitorSnapshot& snapshot)
    {
        if (snapshot.connectionState != expected.at(seen) || snapshot.cpu.packagePower.value != 40.0)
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
