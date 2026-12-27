// PlantCare P1 external test publisher.
// A tiny standalone MQTT client used only by integration tests to publish one
// message as an "external device" (separate process and separate Client ID).
//
// Usage: plantcare-test-publisher <host> <port> <topic> <payload> [qos=1] [retain=0]

#include <QCoreApplication>
#include <QMqttClient>
#include <QMqttTopicName>
#include <QTimer>

#include <cstdio>

static QString statusName(QMqtt::MessageStatus status)
{
    switch (status) {
    case QMqtt::MessageStatus::Unknown: return QStringLiteral("Unknown");
    case QMqtt::MessageStatus::Published: return QStringLiteral("Published");
    case QMqtt::MessageStatus::Acknowledged: return QStringLiteral("Acknowledged");
    case QMqtt::MessageStatus::Received: return QStringLiteral("Received");
    case QMqtt::MessageStatus::Released: return QStringLiteral("Released");
    case QMqtt::MessageStatus::Completed: return QStringLiteral("Completed");
    }
    return QStringLiteral("Unknown");
}

int main(int argc, char *argv[])
{
    QCoreApplication app(argc, argv);
    if (argc < 5) {
        std::fprintf(stderr,
                     "usage: plantcare-test-publisher <host> <port> <topic> <payload> [qos] [retain]\n");
        return 2;
    }

    const QString host = QString::fromLocal8Bit(argv[1]);
    bool portOk = false;
    const uint portValue = QString::fromLocal8Bit(argv[2]).toUInt(&portOk);
    const QString topic = QString::fromLocal8Bit(argv[3]);
    const QByteArray payload = QString::fromLocal8Bit(argv[4]).toUtf8();
    bool qosOk = true;
    const uint qosValue = argc > 5 ? QString::fromLocal8Bit(argv[5]).toUInt(&qosOk) : 1u;
    const bool retain = argc > 6 && QString::fromLocal8Bit(argv[6]).toInt() != 0;
    if (!portOk || portValue == 0 || portValue > 65535 || !qosOk || qosValue > 2
        || host.isEmpty() || topic.isEmpty()) {
        std::fprintf(stderr, "[PUB] FAIL invalid arguments\n");
        return 2;
    }

    QMqttClient client;
    client.setProtocolVersion(QMqttClient::MQTT_3_1_1);
    client.setHostname(host);
    client.setPort(static_cast<quint16>(portValue));
    client.setClientId(QStringLiteral("plantcare-test-pub-%1").arg(QCoreApplication::applicationPid()));
    client.setKeepAlive(15);
    client.setCleanSession(true);

    bool connected = false;
    bool finished = false;
    qint32 publishId = -1;

    QTimer timeout;
    timeout.setSingleShot(true);
    QObject::connect(&timeout, &QTimer::timeout, [&]() {
        if (!finished) {
            finished = true;
            std::fprintf(stderr, "[PUB] FAIL timeout topic=%s\n", topic.toUtf8().constData());
            std::fflush(stderr);
            app.exit(1);
        }
    });

    auto succeed = [&](const QString &status) {
        if (finished) {
            return;
        }
        finished = true;
        timeout.stop();
        std::printf("[PUB] PUBLISHED id=%d status=%s topic=%s bytes=%d qos=%u retain=%d\n",
                    publishId, status.toUtf8().constData(), topic.toUtf8().constData(),
                    payload.size(), qosValue, retain ? 1 : 0);
        std::fflush(stdout);
        QTimer::singleShot(120, &client, [&]() {
            client.disconnectFromHost();
            app.quit();
        });
    };

    QObject::connect(&client, &QMqttClient::connected, [&]() {
        connected = true;
        std::printf("[PUB] CONNECTED host=%s port=%u clientId=%s\n",
                    host.toUtf8().constData(), portValue,
                    client.clientId().toUtf8().constData());
        std::fflush(stdout);
        publishId = client.publish(QMqttTopicName(topic), payload,
                                   static_cast<quint8>(qosValue), retain);
        if (publishId < 0) {
            finished = true;
            timeout.stop();
            std::fprintf(stderr, "[PUB] FAIL publish() returned %d\n", publishId);
            app.exit(1);
            return;
        }
        if (qosValue == 0) {
            // QoS 0 has no broker acknowledgement; wait until the message was
            // written to the socket (Published) or fall back to a short delay.
            QTimer::singleShot(300, &app, [&]() { succeed(QStringLiteral("QoS0Sent")); });
        }
    });

    QObject::connect(&client, &QMqttClient::messageStatusChanged,
                     [&](qint32 id, QMqtt::MessageStatus status, const QMqttMessageStatusProperties &) {
        if (id != publishId || finished) {
            return;
        }
        std::printf("[PUB] STATUS id=%d status=%s\n", id, statusName(status).toUtf8().constData());
        std::fflush(stdout);
        if (status == QMqtt::MessageStatus::Published
            || status == QMqtt::MessageStatus::Acknowledged
            || status == QMqtt::MessageStatus::Completed) {
            succeed(statusName(status));
        }
    });

    QObject::connect(&client, &QMqttClient::errorChanged, [&](QMqttClient::ClientError error) {
        if (error == QMqttClient::NoError || finished) {
            return;
        }
        std::fprintf(stderr, "[PUB] ERROR code=%d connected=%d topic=%s\n",
                     static_cast<int>(error), connected ? 1 : 0, topic.toUtf8().constData());
        std::fflush(stderr);
        if (!connected) {
            finished = true;
            timeout.stop();
            app.exit(1);
        }
    });

    timeout.start(8000);
    QTimer::singleShot(0, &client, [&]() { client.connectToHost(); });
    return app.exec();
}
