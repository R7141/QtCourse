// PlantCare P0-B minimal Qt MQTT probe.
// Not PlantCare business code: only verifies QtMqtt compile/link/run and
// connect -> subscribe -> publish -> receive -> disconnect against a broker.
//
// Usage: qt-mqtt-probe.exe [host] [port] [topic] [payload]
// Defaults: 127.0.0.1 18883 plantcare/p0b/probe {"msg":"plantcare-p0b-probe","seq":1}

#include <QCoreApplication>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMqttClient>
#include <QMqttMessage>
#include <QMqttSubscription>
#include <QMqttTopicFilter>
#include <QMqttTopicName>
#include <QStringList>
#include <QTimer>
#include <QtMqtt/qtmqttversion.h>

#include <cstdio>
#include <functional>

static int g_failures = 0;

static void check(bool ok, const char *name, const QString &detail = QString())
{
    std::printf("[P0B] %s %s%s%s\n", ok ? "PASS" : "FAIL", name,
                detail.isEmpty() ? "" : " | ", detail.toUtf8().constData());
    std::fflush(stdout);
    if (!ok) {
        ++g_failures;
    }
}

int main(int argc, char *argv[])
{
    QCoreApplication app(argc, argv);
    const QString host = argc > 1 ? QString::fromLocal8Bit(argv[1]) : QStringLiteral("127.0.0.1");
    const quint16 port = argc > 2 ? static_cast<quint16>(QString::fromLocal8Bit(argv[2]).toUShort()) : quint16(18883);
    const QString topic = argc > 3 ? QString::fromLocal8Bit(argv[3]) : QStringLiteral("plantcare/p0b/probe");
    const QByteArray payload = argc > 4 ? QByteArray(argv[4])
                                        : QByteArrayLiteral("{\"msg\":\"plantcare-p0b-probe\",\"seq\":1}");

    std::printf("[P0B] Qt runtime=%s  QtMqtt=%s  host=%s  port=%u  topic=%s\n",
                qVersion(), QTMQTT_VERSION_STR, host.toUtf8().constData(),
                static_cast<unsigned>(port), topic.toUtf8().constData());
    std::fflush(stdout);

    QMqttClient client;
    const QString clientId = QStringLiteral("plantcare-p0b-probe-%1").arg(QCoreApplication::applicationPid());
    client.setProtocolVersion(QMqttClient::MQTT_3_1_1);
    client.setHostname(host);
    client.setPort(port);
    client.setClientId(clientId);
    client.setKeepAlive(30);
    client.setCleanSession(true);
    client.setAutoKeepAlive(true);

    check(client.state() == QMqttClient::Disconnected, "client_instantiated",
          QStringLiteral("clientId=%1 state=%2").arg(clientId).arg(static_cast<int>(client.state())));

    bool connectedSeen = false;
    bool subscribedSeen = false;
    bool publishRequested = false;
    bool receivedSeen = false;
    bool payloadParsed = false;
    bool disconnectedSeen = false;
    bool finished = false;
    QStringList stateTrace;
    QMqttSubscription *sub = nullptr;
    std::function<void()> onSubscribed;
    QTimer timeout;
    timeout.setSingleShot(true);

    auto finish = [&]() {
        if (finished) {
            return;
        }
        finished = true;
        timeout.stop();
        if (client.state() != QMqttClient::Disconnected) {
            client.disconnectFromHost();
        }
        QTimer::singleShot(100, &app, &QCoreApplication::quit);
    };

    QObject::connect(&timeout, &QTimer::timeout, [&]() {
        check(false, "overall_timeout", QStringLiteral("stateTrace=%1").arg(stateTrace.join(QLatin1Char('>'))));
        finish();
    });

    QObject::connect(&client, &QMqttClient::stateChanged, [&](QMqttClient::ClientState state) {
        QString name;
        switch (state) {
        case QMqttClient::Disconnected: name = QStringLiteral("Disconnected"); break;
        case QMqttClient::Connecting: name = QStringLiteral("Connecting"); break;
        case QMqttClient::Connected: name = QStringLiteral("Connected"); break;
        default: name = QStringLiteral("Unknown(%1)").arg(static_cast<int>(state)); break;
        }
        stateTrace << name;
        std::printf("[P0B] state -> %s\n", name.toUtf8().constData());
        std::fflush(stdout);
        if (state == QMqttClient::Disconnected && connectedSeen) {
            disconnectedSeen = true;
        }
    });

    QObject::connect(&client, &QMqttClient::errorChanged, [&](QMqttClient::ClientError error) {
        if (error != QMqttClient::NoError) {
            std::printf("[P0B] client error -> %d\n", static_cast<int>(error));
            std::fflush(stdout);
        }
    });

    QObject::connect(&client, &QMqttClient::connected, [&]() {
        connectedSeen = true;
        check(client.state() == QMqttClient::Connected, "connected_signal",
              QStringLiteral("host=%1 port=%2").arg(host).arg(port));

        sub = client.subscribe(QMqttTopicFilter(topic), 1);
        check(sub != nullptr, "subscribe_requested", QStringLiteral("topic=%1 qos=1").arg(topic));
        if (sub == nullptr) {
            finish();
            return;
        }

        onSubscribed = [&]() {
            if (subscribedSeen || sub == nullptr) {
                return;
            }
            subscribedSeen = true;
            check(sub->qos() == 1, "subscribed_qos1",
                  QStringLiteral("subscriptionState=%1 grantedQos=%2")
                      .arg(static_cast<int>(sub->state())).arg(static_cast<int>(sub->qos())));

            const qint32 id = client.publish(QMqttTopicName(topic), payload, 1, false);
            publishRequested = (id >= 0);
            check(publishRequested, "publish_requested",
                  QStringLiteral("id=%1 qos=1 payload=%2")
                      .arg(id).arg(QString::fromUtf8(payload)));
        };

        QObject::connect(sub, &QMqttSubscription::stateChanged,
                         [&](QMqttSubscription::SubscriptionState state) {
            std::printf("[P0B] subscription state -> %d\n", static_cast<int>(state));
            std::fflush(stdout);
            if (state == QMqttSubscription::Subscribed) {
                onSubscribed();
            } else if (state == QMqttSubscription::Error) {
                check(false, "subscription_error");
                finish();
            }
        });
        // QMqttSubscription::messageReceived(const QMqttMessage &) carries payload,
        // topic, QoS and retain flags for messages matched by this subscription.
        QObject::connect(sub, &QMqttSubscription::messageReceived, [&](const QMqttMessage &msg) {
            if (receivedSeen) {
                return;
            }
            const QByteArray gotPayload = msg.payload();
            const QString gotTopic = msg.topic().name();
            receivedSeen = (gotTopic == topic && gotPayload == payload);
            check(receivedSeen, "message_received",
                  QStringLiteral("topic=%1 qos=%2 retain=%3 payloadBytes=%4")
                      .arg(gotTopic).arg(static_cast<int>(msg.qos()))
                      .arg(msg.retain() ? 1 : 0).arg(gotPayload.size()));

            QJsonParseError parseError;
            const QJsonDocument doc = QJsonDocument::fromJson(gotPayload, &parseError);
            const QJsonObject obj = doc.object();
            payloadParsed = (parseError.error == QJsonParseError::NoError && doc.isObject()
                             && obj.value(QStringLiteral("msg")).toString() == QStringLiteral("plantcare-p0b-probe")
                             && obj.value(QStringLiteral("seq")).toInt() == 1);
            check(payloadParsed, "payload_json_parsed",
                  QStringLiteral("msg=%1 seq=%2")
                      .arg(obj.value(QStringLiteral("msg")).toString())
                      .arg(obj.value(QStringLiteral("seq")).toInt()));

            // Defer disconnect so the subscription's messageReceived emission
            // finishes before the client tears its subscriptions down.
            QTimer::singleShot(100, &client, [&]() { client.disconnectFromHost(); });
            QTimer::singleShot(3000, &app, [&]() {
                if (!disconnectedSeen && client.state() == QMqttClient::Disconnected) {
                    disconnectedSeen = true;
                }
                finish();
            });
        });

        if (sub->state() == QMqttSubscription::Subscribed) {
            onSubscribed();
        }
    });

    timeout.start(20000);
    client.connectToHost();
    app.exec();

    if (client.state() == QMqttClient::Disconnected && connectedSeen) {
        disconnectedSeen = true;
    }
    check(connectedSeen, "connected_seen");
    check(subscribedSeen, "subscribed_seen");
    check(publishRequested, "publish_seen");
    check(receivedSeen, "received_seen");
    check(payloadParsed, "json_parse_seen");
    check(stateTrace.contains(QStringLiteral("Connected")), "state_connected_recorded",
          QStringLiteral("stateTrace=%1").arg(stateTrace.join(QLatin1Char('>'))));
    check(disconnectedSeen, "disconnected_seen",
          QStringLiteral("stateTrace=%1").arg(stateTrace.join(QLatin1Char('>'))));

    const bool allOk = (g_failures == 0 && connectedSeen && subscribedSeen && publishRequested
                        && receivedSeen && payloadParsed && disconnectedSeen);
    std::printf("[P0B] SUMMARY %s failures=%d\n", allOk ? "PASS" : "FAIL", g_failures);
    std::fflush(stdout);
    return allOk ? 0 : 1;
}
