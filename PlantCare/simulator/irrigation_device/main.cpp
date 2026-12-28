// PlantCare standalone simulated irrigation device.
//
// A console process that speaks the PlantCare v1 MQTT protocol as a clearly
// marked simulation device (source=simulation). It subscribes to
// plantcare/v1/device/{device_id}/command, validates/executes start/stop
// commands on a simulated pump (never real hardware) and publishes ACKs to
// plantcare/v1/device/{device_id}/ack.
//
// Usage: plantcare-irrigation-simulator --host 127.0.0.1 --port 1883
//          --device-id PLANT_SIM_001 [--fault none|fail|reject]
//          [--response-delay-ms 0] [--offline-after-ack-ms 0]
//          [--soil-moisture 20.0] [--log-file sim.log] [--quit-after-ms 0]

#include "irrigationsimulatordevice.h"

#include "../../desktop/mqtt/mqttprotocol.h"

#include <QCommandLineOption>
#include <QCommandLineParser>
#include <QCoreApplication>
#include <QDateTime>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMqttClient>
#include <QMqttSubscription>
#include <QMqttTopicName>
#include <QTextStream>
#include <QTimer>

#include <cstdio>

using namespace PlantCare;

namespace {

QFile *g_logFile = nullptr;

void writeLog(const QString &level, const QString &text)
{
    const QString line = QStringLiteral("[%1] [%2] %3")
        .arg(QDateTime::currentDateTime().toString(QStringLiteral("HH:mm:ss.zzz")),
             level, text);
    const QByteArray bytes = line.toUtf8();
    std::fprintf(stdout, "[SIM] %s\n", bytes.constData());
    std::fflush(stdout);
    if (g_logFile != nullptr && g_logFile->isOpen()) {
        g_logFile->write(bytes);
        g_logFile->write("\n");
        g_logFile->flush();
    }
}

QByteArray envelopeBytes(const QString &deviceId, const QString &msgType, qint64 timestamp,
                         qint64 seq, const QJsonObject &payload)
{
    QJsonObject envelope;
    envelope.insert(QStringLiteral("device_id"), deviceId);
    envelope.insert(QStringLiteral("msg_type"), msgType);
    envelope.insert(QStringLiteral("timestamp"), static_cast<double>(timestamp));
    envelope.insert(QStringLiteral("seq"), static_cast<double>(seq));
    envelope.insert(QStringLiteral("source"), QStringLiteral("simulation"));
    envelope.insert(QStringLiteral("payload"), payload);
    return QJsonDocument(envelope).toJson(QJsonDocument::Compact);
}

} // namespace

int main(int argc, char *argv[])
{
    QCoreApplication app(argc, argv);
    QCoreApplication::setApplicationName(QStringLiteral("PlantCareIrrigationSimulator"));
    QCoreApplication::setApplicationVersion(QStringLiteral("0.4.0"));

    QCommandLineParser parser;
    parser.setApplicationDescription(
        QStringLiteral("PlantCare standalone simulated irrigation device (source=simulation only)."));
    parser.addHelpOption();
    parser.addVersionOption();
    parser.addOption(QCommandLineOption(QStringList() << QStringLiteral("host"),
                                        QStringLiteral("MQTT broker host (default 127.0.0.1)."),
                                        QStringLiteral("host"), QStringLiteral("127.0.0.1")));
    parser.addOption(QCommandLineOption(QStringList() << QStringLiteral("port"),
                                        QStringLiteral("MQTT broker port (default 1883)."),
                                        QStringLiteral("port"), QStringLiteral("1883")));
    parser.addOption(QCommandLineOption(QStringList() << QStringLiteral("device-id"),
                                        QStringLiteral("Simulated device ID (default PLANT_SIM_IRR_001)."),
                                        QStringLiteral("id"), QStringLiteral("PLANT_SIM_IRR_001")));
    parser.addOption(QCommandLineOption(QStringList() << QStringLiteral("client-id"),
                                        QStringLiteral("MQTT client ID (default plantcare-irrigation-sim-<pid>)."),
                                        QStringLiteral("id"),
                                        QStringLiteral("plantcare-irrigation-sim-%1")
                                            .arg(QCoreApplication::applicationPid())));
    parser.addOption(QCommandLineOption(QStringList() << QStringLiteral("fault"),
                                        QStringLiteral("Fault injection: none, fail or reject (default none)."),
                                        QStringLiteral("mode"), QStringLiteral("none")));
    parser.addOption(QCommandLineOption(QStringList() << QStringLiteral("response-delay-ms"),
                                        QStringLiteral("Delay before publishing ACK (default 0)."),
                                        QStringLiteral("ms"), QStringLiteral("0")));
    parser.addOption(QCommandLineOption(QStringList() << QStringLiteral("offline-after-ack-ms"),
                                        QStringLiteral("Simulate a link drop for N ms after the first ACK (0 = off)."),
                                        QStringLiteral("ms"), QStringLiteral("0")));
    parser.addOption(QCommandLineOption(QStringList() << QStringLiteral("reconnect-delay-ms"),
                                        QStringLiteral("Delay before reconnecting after a link drop (default 1000)."),
                                        QStringLiteral("ms"), QStringLiteral("1000")));
    parser.addOption(QCommandLineOption(QStringList() << QStringLiteral("heartbeat-interval-ms"),
                                        QStringLiteral("Heartbeat publish interval in ms (default 1000)."),
                                        QStringLiteral("ms"), QStringLiteral("1000")));
    parser.addOption(QCommandLineOption(QStringList() << QStringLiteral("telemetry-interval-ms"),
                                        QStringLiteral("Telemetry publish interval when --soil-moisture is set (default 1000)."),
                                        QStringLiteral("ms"), QStringLiteral("1000")));
    parser.addOption(QCommandLineOption(QStringList() << QStringLiteral("soil-moisture"),
                                        QStringLiteral("If set (0..100), publish simulated telemetry with this soil_moisture."),
                                        QStringLiteral("percent")));
    parser.addOption(QCommandLineOption(QStringList() << QStringLiteral("log-file"),
                                        QStringLiteral("Also write simulator logs to this UTF-8 file."),
                                        QStringLiteral("path")));
    parser.addOption(QCommandLineOption(QStringList() << QStringLiteral("quit-after-ms"),
                                        QStringLiteral("Quit automatically after this many milliseconds (0 = never)."),
                                        QStringLiteral("ms"), QStringLiteral("0")));
    parser.process(app);

    bool portOk = false;
    const uint portValue = parser.value(QStringLiteral("port")).toUInt(&portOk);
    const QString deviceId = parser.value(QStringLiteral("device-id")).trimmed();
    const QString host = parser.value(QStringLiteral("host")).trimmed();
    const QString clientId = parser.value(QStringLiteral("client-id")).trimmed();
    bool delayOk = false;
    const int delayMs = parser.value(QStringLiteral("response-delay-ms")).toInt(&delayOk);
    bool offlineOk = false;
    const int offlineAfterAckMs = parser.value(QStringLiteral("offline-after-ack-ms")).toInt(&offlineOk);
    bool reconnectOk = false;
    const int reconnectDelayMs = parser.value(QStringLiteral("reconnect-delay-ms")).toInt(&reconnectOk);
    bool heartbeatOk = false;
    const int heartbeatMs = parser.value(QStringLiteral("heartbeat-interval-ms")).toInt(&heartbeatOk);
    bool telemetryOk = false;
    const int telemetryMs = parser.value(QStringLiteral("telemetry-interval-ms")).toInt(&telemetryOk);
    bool quitOk = false;
    const int quitAfterMs = parser.value(QStringLiteral("quit-after-ms")).toInt(&quitOk);
    const QString faultText = parser.value(QStringLiteral("fault")).trimmed().toLower();
    bool hasSoil = parser.isSet(QStringLiteral("soil-moisture"));
    bool soilOk = true;
    double soilMoisture = 0.0;
    if (hasSoil) {
        soilMoisture = parser.value(QStringLiteral("soil-moisture")).toDouble(&soilOk);
        soilOk = soilOk && soilMoisture >= 0.0 && soilMoisture <= 100.0;
    }
    if (!portOk || portValue == 0 || portValue > 65535 || host.isEmpty() || clientId.isEmpty()
        || !isValidDeviceId(deviceId) || !delayOk || delayMs < 0 || !offlineOk
        || offlineAfterAckMs < 0 || !reconnectOk || reconnectDelayMs < 50
        || !heartbeatOk || heartbeatMs < 100 || !telemetryOk || telemetryMs < 100
        || !quitOk || quitAfterMs < 0 || !soilOk
        || (faultText != QLatin1String("none") && faultText != QLatin1String("fail")
            && faultText != QLatin1String("reject"))) {
        std::fprintf(stderr, "[SIM] FAIL invalid arguments (use --help)\n");
        return 2;
    }

    if (parser.isSet(QStringLiteral("log-file"))) {
        g_logFile = new QFile(parser.value(QStringLiteral("log-file")));
        if (!g_logFile->open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text)) {
            std::fprintf(stderr, "[SIM] FAIL cannot open log file\n");
            return 2;
        }
    }

    IrrigationSimulatorDevice device(deviceId);
    if (faultText == QLatin1String("fail")) {
        device.setFaultMode(IrrigationSimulatorDevice::FaultMode::Fail);
    } else if (faultText == QLatin1String("reject")) {
        device.setFaultMode(IrrigationSimulatorDevice::FaultMode::Reject);
    }
    device.setResponseDelayMs(delayMs);

    QObject::connect(&device, &IrrigationSimulatorDevice::logMessage,
                     [](const QString &level, const QString &text) {
                         writeLog(level, text);
                     });

    QMqttClient client;
    client.setProtocolVersion(QMqttClient::MQTT_3_1_1);
    client.setKeepAlive(15);
    client.setCleanSession(true);
    client.setAutoKeepAlive(true);

    bool quitting = false;
    bool reconnectScheduled = false;
    bool dropAfterFirstAck = offlineAfterAckMs > 0;
    qint64 offlineUntilMs = 0;

    QTimer heartbeatTimer;
    heartbeatTimer.setInterval(heartbeatMs);
    QTimer telemetryTimer;
    telemetryTimer.setInterval(telemetryMs);
    QTimer tickTimer;
    tickTimer.setInterval(200);

    auto publishStatus = [&](bool online) {
        if (client.state() != QMqttClient::Connected) {
            return;
        }
        QJsonObject payload;
        payload.insert(QStringLiteral("online"), online);
        const QByteArray bytes = envelopeBytes(deviceId, QStringLiteral("status"),
                                               device.nowSec(), device.nextSeq(), payload);
        const qint32 id = client.publish(QMqttTopicName(MqttProtocol::statusTopic(deviceId)),
                                         bytes, 1, false);
        writeLog(QStringLiteral("INFO"),
                 QStringLiteral("发布 status online=%1 id=%2（source=simulation，仅模拟设备）")
                     .arg(online ? QStringLiteral("true") : QStringLiteral("false")).arg(id));
    };
    auto publishHeartbeat = [&]() {
        if (client.state() != QMqttClient::Connected) {
            return;
        }
        QJsonObject payload;
        payload.insert(QStringLiteral("uptime_s"), 60);
        const QByteArray bytes = envelopeBytes(deviceId, QStringLiteral("heartbeat"),
                                               device.nowSec(), device.nextSeq(), payload);
        client.publish(QMqttTopicName(MqttProtocol::heartbeatTopic(deviceId)), bytes, 1, false);
    };
    auto publishTelemetry = [&]() {
        if (!hasSoil || client.state() != QMqttClient::Connected) {
            return;
        }
        QJsonObject payload;
        payload.insert(QStringLiteral("temperature"), 25.0);
        payload.insert(QStringLiteral("air_humidity"), 60.0);
        payload.insert(QStringLiteral("light"), 500);
        payload.insert(QStringLiteral("soil_moisture"), soilMoisture);
        const QByteArray bytes = envelopeBytes(deviceId, QStringLiteral("telemetry"),
                                               device.nowSec(), device.nextSeq(), payload);
        client.publish(QMqttTopicName(MqttProtocol::telemetryTopic(deviceId)), bytes, 1, false);
        writeLog(QStringLiteral("INFO"),
                 QStringLiteral("发布模拟遥测 soil_moisture=%1%（source=simulation）")
                     .arg(soilMoisture, 0, 'f', 1));
    };
    auto scheduleReconnect = [&]() {
        if (quitting || reconnectScheduled) {
            return;
        }
        reconnectScheduled = true;
        qint64 delay = reconnectDelayMs;
        const qint64 nowMs = QDateTime::currentMSecsSinceEpoch();
        if (offlineUntilMs > nowMs) {
            delay = offlineUntilMs - nowMs;
        }
        writeLog(QStringLiteral("INFO"),
                 QStringLiteral("%1 ms 后重连 Broker").arg(delay));
        QTimer::singleShot(static_cast<int>(qMax<qint64>(50, delay)), &app, [&]() {
            reconnectScheduled = false;
            if (quitting || client.state() != QMqttClient::Disconnected) {
                return;
            }
            writeLog(QStringLiteral("INFO"), QStringLiteral("正在连接 Broker %1:%2").arg(host).arg(portValue));
            client.connectToHost();
        });
    };

    QObject::connect(&client, &QMqttClient::connected, [&]() {
        device.setLinkUp(true);
        writeLog(QStringLiteral("INFO"),
                 QStringLiteral("已连接 Broker %1:%2，clientId=%3")
                     .arg(host).arg(portValue).arg(clientId));
        QMqttSubscription *sub = client.subscribe(
            QMqttTopicFilter(MqttProtocol::commandTopic(deviceId)), 1);
        if (sub == nullptr) {
            writeLog(QStringLiteral("ERROR"), QStringLiteral("订阅 command Topic 失败"));
        } else {
            writeLog(QStringLiteral("INFO"),
                     QStringLiteral("已订阅 command Topic：%1（QoS 1）")
                         .arg(MqttProtocol::commandTopic(deviceId)));
        }
        publishStatus(true);
        publishHeartbeat();
        publishTelemetry();
        heartbeatTimer.start();
        if (hasSoil) {
            telemetryTimer.start();
        }
    });
    QObject::connect(&client, &QMqttClient::disconnected, [&]() {
        device.setLinkUp(false);
        heartbeatTimer.stop();
        telemetryTimer.stop();
        if (!quitting) {
            writeLog(QStringLiteral("WARN"), QStringLiteral("与 Broker 连接断开，设备离线"));
            scheduleReconnect();
        }
    });
    QObject::connect(&client, &QMqttClient::errorChanged, [&](QMqttClient::ClientError error) {
        if (error != QMqttClient::NoError) {
            writeLog(QStringLiteral("WARN"),
                     QStringLiteral("MQTT 错误码=%1").arg(static_cast<int>(error)));
        }
    });
    QObject::connect(&client, &QMqttClient::messageReceived,
                     [&](const QByteArray &payload, const QMqttTopicName &topic) {
        const QString topicName = topic.name();
        if (topicName != MqttProtocol::commandTopic(deviceId)) {
            writeLog(QStringLiteral("WARN"),
                     QStringLiteral("忽略非 command Topic 消息：%1").arg(topicName));
            return;
        }
        const CommandParseResult parsed = MqttProtocol::parseCommandMessage(topicName, payload);
        if (!parsed.ok) {
            writeLog(QStringLiteral("WARN"),
                     QStringLiteral("拒绝非法命令 topic=%1 原因=%2 payload=%3")
                         .arg(topicName, parsed.error, QString::fromUtf8(payload)));
            return;
        }
        const IrrigationCommand &command = parsed.command;
        writeLog(QStringLiteral("INFO"),
                 QStringLiteral("收到合法命令 command_id=%1 action=%2 duration=%3s mode=%4 seq=%5 expires_at=%6 source=simulation")
                     .arg(command.commandId, command.action).arg(command.durationSeconds)
                     .arg(command.mode).arg(command.seq).arg(command.expiresAt));
        QString error;
        if (!device.handleCommand(command, &error)) {
            writeLog(QStringLiteral("WARN"),
                     QStringLiteral("命令未执行 command_id=%1：%2")
                         .arg(command.commandId, error));
        }
    });

    QObject::connect(&device, &IrrigationSimulatorDevice::pumpStateChanged,
                     [&](bool running, const QString &commandId, int durationSeconds) {
        if (client.state() != QMqttClient::Connected) {
            return;
        }
        QJsonObject payload;
        payload.insert(QStringLiteral("online"), true);
        payload.insert(QStringLiteral("pump_running"), running);
        payload.insert(QStringLiteral("command_id"), commandId);
        payload.insert(QStringLiteral("duration"), durationSeconds);
        payload.insert(QStringLiteral("simulated"), true);
        const QByteArray bytes = envelopeBytes(deviceId, QStringLiteral("status"),
                                               device.nowSec(), device.nextSeq(), payload);
        client.publish(QMqttTopicName(MqttProtocol::statusTopic(deviceId)), bytes, 1, false);
    });

    QObject::connect(&device, &IrrigationSimulatorDevice::ackReady,
                     [&](const SimulatorAck &ack) {
        if (client.state() != QMqttClient::Connected) {
            writeLog(QStringLiteral("WARN"),
                     QStringLiteral("无法发布 ACK（Broker 未连接）command_id=%1 result=%2")
                         .arg(ack.commandId, ack.result));
            return;
        }
        QJsonObject payload;
        payload.insert(QStringLiteral("command_id"), ack.commandId);
        payload.insert(QStringLiteral("result"), ack.result);
        payload.insert(QStringLiteral("message"), ack.message);
        payload.insert(QStringLiteral("action"), ack.action);
        const QByteArray bytes = envelopeBytes(deviceId, QStringLiteral("ack"),
                                               ack.timestamp, ack.seq, payload);
        const QString topic = MqttProtocol::ackTopic(deviceId);
        const qint32 id = client.publish(QMqttTopicName(topic), bytes, 1, false);
        writeLog(QStringLiteral("INFO"),
                 QStringLiteral("已发布 ACK topic=%1 command_id=%2 result=%3 seq=%4 id=%5")
                     .arg(topic, ack.commandId, ack.result).arg(ack.seq).arg(id));
        if (dropAfterFirstAck) {
            dropAfterFirstAck = false;
            offlineUntilMs = QDateTime::currentMSecsSinceEpoch() + offlineAfterAckMs;
            writeLog(QStringLiteral("WARN"),
                     QStringLiteral("故障注入：ACK 后模拟设备断线 %1 ms（随后自动重连恢复）")
                         .arg(offlineAfterAckMs));
            QTimer::singleShot(300, &app, [&]() {
                if (!quitting) {
                    client.disconnectFromHost();
                }
            });
        }
    });

    QObject::connect(&heartbeatTimer, &QTimer::timeout, [&]() { publishHeartbeat(); });
    QObject::connect(&telemetryTimer, &QTimer::timeout, [&]() { publishTelemetry(); });
    QObject::connect(&tickTimer, &QTimer::timeout, [&]() { device.tick(); });
    tickTimer.start();

    client.setHostname(host);
    client.setPort(static_cast<quint16>(portValue));
    client.setClientId(clientId);

    writeLog(QStringLiteral("INFO"),
             QStringLiteral("启动独立模拟灌溉设备 device=%1 source=simulation clientId=%2 broker=%3:%4（仅模拟泵，不代表真实硬件/水泵）")
                 .arg(deviceId, clientId, host).arg(portValue));
    if (faultText != QLatin1String("none")) {
        writeLog(QStringLiteral("INFO"), QStringLiteral("故障注入模式：%1").arg(faultText));
    }
    if (delayMs > 0) {
        writeLog(QStringLiteral("INFO"), QStringLiteral("ACK 响应延迟：%1 ms").arg(delayMs));
    }
    if (hasSoil) {
        writeLog(QStringLiteral("INFO"),
                 QStringLiteral("模拟遥测已启用：soil_moisture=%1%（每 %2 ms 发布一次）")
                     .arg(soilMoisture, 0, 'f', 1).arg(telemetryMs));
    }

    if (quitAfterMs > 0) {
        QTimer::singleShot(quitAfterMs, &app, [&]() {
            quitting = true;
            writeLog(QStringLiteral("INFO"), QStringLiteral("按 --quit-after-ms 退出模拟设备"));
            client.disconnectFromHost();
            app.quit();
        });
    }
    QTimer::singleShot(0, &app, [&]() {
        writeLog(QStringLiteral("INFO"), QStringLiteral("正在连接 Broker %1:%2").arg(host).arg(portValue));
        client.connectToHost();
    });

    const int rc = app.exec();
    if (g_logFile != nullptr) {
        g_logFile->flush();
        g_logFile->close();
        delete g_logFile;
        g_logFile = nullptr;
    }
    return rc;
}
