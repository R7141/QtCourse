#include <QtTest>

#include "../../database/databasemanager.h"
#include "../../database/irrigationrepository.h"
#include "../../models/devicestatusmanager.h"
#include "../../models/irrigationrecord.h"
#include "../../models/thresholdconfig.h"
#include "../../mqtt/mqttprotocol.h"
#include "../../services/autoirrigationpolicy.h"
#include "../../services/irrigationcontrolservice.h"
#include "../../services/irrigationpublisher.h"
#include "../../services/watershortagealarmmonitor.h"
#include "../../../simulator/irrigation_device/irrigationsimulatordevice.h"

#include <QDateTime>
#include <QElapsedTimer>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSignalSpy>
#include <QTemporaryDir>

using namespace PlantCare;

namespace {

QByteArray compact(const QJsonObject &object)
{
    return QJsonDocument(object).toJson(QJsonDocument::Compact);
}

QJsonObject commandEnvelope(const QString &deviceId, const QString &commandId,
                            const QString &action, int duration, const QString &mode,
                            qint64 expiresAt, qint64 seq = 1, qint64 timestamp = 1798272000,
                            const QString &source = QStringLiteral("simulation"),
                            const QString &msgType = QStringLiteral("command"))
{
    QJsonObject payload;
    payload.insert(QStringLiteral("command_id"), commandId);
    payload.insert(QStringLiteral("action"), action);
    payload.insert(QStringLiteral("duration"), duration);
    payload.insert(QStringLiteral("mode"), mode);
    payload.insert(QStringLiteral("expires_at"), static_cast<double>(expiresAt));
    QJsonObject envelope;
    envelope.insert(QStringLiteral("device_id"), deviceId);
    envelope.insert(QStringLiteral("msg_type"), msgType);
    envelope.insert(QStringLiteral("timestamp"), static_cast<double>(timestamp));
    envelope.insert(QStringLiteral("seq"), static_cast<double>(seq));
    envelope.insert(QStringLiteral("source"), source);
    envelope.insert(QStringLiteral("payload"), payload);
    return envelope;
}

IrrigationCommand commandObject(const QString &commandId, const QString &action, int duration,
                                const QString &mode, qint64 expiresAt,
                                const QString &deviceId = QStringLiteral("PLANT_SIM_IRR_001"))
{
    IrrigationCommand cmd;
    cmd.deviceId = deviceId;
    cmd.commandId = commandId;
    cmd.action = action;
    cmd.durationSeconds = duration;
    cmd.mode = mode;
    cmd.expiresAt = expiresAt;
    cmd.source = MqttSource::Simulation;
    cmd.timestamp = 1000;
    cmd.seq = 1;
    return cmd;
}

MqttMessage makeAck(const QString &deviceId, const QString &commandId, const QString &result,
                    const QString &message, qint64 seq = 100, qint64 timestamp = 1798272100,
                    MqttSource source = MqttSource::Simulation)
{
    MqttMessage messageObj;
    messageObj.deviceId = deviceId;
    messageObj.type = MqttMessageType::Ack;
    messageObj.seq = seq;
    messageObj.timestamp = timestamp;
    messageObj.source = source;
    messageObj.topic = MqttProtocol::ackTopic(deviceId);
    messageObj.payload.insert(QStringLiteral("command_id"), commandId);
    messageObj.payload.insert(QStringLiteral("result"), result);
    messageObj.payload.insert(QStringLiteral("message"), message);
    return messageObj;
}

MqttMessage makeStatus(const QString &deviceId, MqttSource source, bool online, qint64 seq,
                       qint64 timestamp)
{
    MqttMessage message;
    message.deviceId = deviceId;
    message.type = MqttMessageType::Status;
    message.seq = seq;
    message.timestamp = timestamp;
    message.source = source;
    message.payload.insert(QStringLiteral("online"), online);
    return message;
}

MqttMessage makeHeartbeat(const QString &deviceId, MqttSource source, qint64 seq,
                          qint64 timestamp)
{
    MqttMessage message;
    message.deviceId = deviceId;
    message.type = MqttMessageType::Heartbeat;
    message.seq = seq;
    message.timestamp = timestamp;
    message.source = source;
    message.payload.insert(QStringLiteral("uptime_s"), 60);
    return message;
}

MqttMessage makeTelemetry(const QString &deviceId, MqttSource source, qint64 seq,
                          qint64 timestamp, bool hasSoil, double soil,
                          double airHumidity = 60.0, double temperature = 25.0,
                          double light = 500.0)
{
    MqttMessage message;
    message.deviceId = deviceId;
    message.type = MqttMessageType::Telemetry;
    message.seq = seq;
    message.timestamp = timestamp;
    message.source = source;
    message.payload.insert(QStringLiteral("temperature"), temperature);
    message.payload.insert(QStringLiteral("air_humidity"), airHumidity);
    message.payload.insert(QStringLiteral("light"), light);
    if (hasSoil) {
        message.payload.insert(QStringLiteral("soil_moisture"), soil);
    }
    return message;
}

// Brings a device online in DeviceStatusManager and returns the next unused seq.
qint64 bringOnline(DeviceStatusManager *manager, const QString &deviceId,
                   MqttSource source = MqttSource::Simulation, qint64 receivedAtSec = -1)
{
    manager->applyMessage(makeStatus(deviceId, source, true, 1, 1798272000), receivedAtSec);
    manager->applyMessage(makeHeartbeat(deviceId, source, 2, 1798272001), receivedAtSec);
    return 3;
}

AlarmRecord waterShortageAlarm(const QString &deviceId, const QString &event,
                               double soilMoisture, double threshold, const QString &timestamp)
{
    AlarmRecord record;
    record.timestamp = timestamp;
    record.deviceId = deviceId;
    record.alarmType = QStringLiteral("water_shortage");
    record.event = event;
    record.level = event == QLatin1String("recovered") ? QStringLiteral("info")
                                                        : QStringLiteral("warning");
    record.source = QStringLiteral("simulation");
    record.hasSoilMoisture = true;
    record.soilMoisture = soilMoisture;
    record.hasThreshold = true;
    record.threshold = threshold;
    record.message = QStringLiteral("缺水告警（仅模拟土壤湿度，测试夹具）");
    record.createdAt = QStringLiteral("2026-12-28T12:00:00.000");
    return record;
}

struct PublishedCommand
{
    QString topic;
    QByteArray payload;
    quint8 qos = 0;
    qint32 id = -1;
};

class FakePublisher : public IrrigationCommandPublisher
{
public:
    explicit FakePublisher(QObject *parent = nullptr)
        : IrrigationCommandPublisher(parent) {}

    bool connected = true;
    bool acceptPublish = true;
    qint32 nextId = 1;
    QVector<PublishedCommand> published;

    bool isConnected() const override { return connected; }
    qint32 publishCommand(const QString &topic, const QByteArray &payload,
                          quint8 qos) override
    {
        if (!connected || !acceptPublish) {
            return -1;
        }
        PublishedCommand command;
        command.topic = topic;
        command.payload = payload;
        command.qos = qos;
        command.id = nextId++;
        published.append(command);
        return command.id;
    }
};

class ControlHarness
{
public:
    explicit ControlHarness(const QString &dbName = QStringLiteral("control.db"))
        : db(dir.filePath(dbName))
        , repo(&db)
        , service(&publisher, &devices, &repo)
    {
        ok = dir.isValid();
        if (ok) {
            ok = db.open(&error);
        }
        QObject::connect(&service, &IrrigationControlService::recordCreated, &service,
                         [this](const IrrigationRecord &record) { records.append(record); });
        QObject::connect(&service, &IrrigationControlService::recordPersisted, &service,
                         [this](const IrrigationRecord &, bool persisted, const QString &err) {
                             persistResults.append(qMakePair(persisted, err));
                         });
    }

    bool parseLast(CommandParseResult *result) const
    {
        if (publishedEmpty()) {
            return false;
        }
        const PublishedCommand &last = publisher.published.last();
        *result = MqttProtocol::parseCommandMessage(last.topic, last.payload);
        return result->ok;
    }

    bool publishedEmpty() const { return publisher.published.isEmpty(); }

    QTemporaryDir dir;
    DatabaseManager db;
    IrrigationRepository repo;
    DeviceStatusManager devices;
    FakePublisher publisher;
    QVector<IrrigationRecord> records;
    QVector<QPair<bool, QString>> persistResults;
    IrrigationControlService service;
    bool ok = false;
    QString error;
};

bool waitForState(IrrigationControlService *service, const QString &deviceId,
                  IrrigationCommandState state, int timeoutMs = 4000)
{
    QElapsedTimer timer;
    timer.start();
    while (timer.elapsed() < timeoutMs) {
        IrrigationSession session;
        if (service->sessionForDevice(deviceId, &session) && session.state == state) {
            return true;
        }
        QTest::qWait(10);
    }
    return false;
}

QString stateName(IrrigationCommandState state)
{
    return irrigationCommandStateLabel(state);
}

} // namespace

class TestIrrigation : public QObject
{
    Q_OBJECT

private slots:
    void commandProtocolValidAndInvalid();
    void ackProtocolValidationAndLegacyCompatibility();
    void simulatorNormalStartStopAutoEnd();
    void simulatorExpiredDelayFaultAndOffline();

    void controlServiceClosedLoopAndPersistence();
    void controlServicePublishFailureOfflineHardwareDuration();
    void controlServiceAckTimeoutAndLateAck();
    void controlServiceWrongDuplicateInvalidAck();
    void controlServiceStopFailureRejectedAndCancel();
    void controlServiceRecordDatabaseFailure();

    void autoPolicyDefaultOffAndSafetyGating();
    void autoPolicyHysteresisMaxDurationStopAndLockout();
    void autoPolicyHysteresisAfterNaturalCompletion();
    void autoPolicyCooldown();
    void autoPolicyTimeoutLockout();
    void autoPolicyBrokerDisconnectedWaits();
    void waterShortageAlarmTriggerRecoverAndHysteresis();
    void waterShortageAlarmSafetyGating();
};

void TestIrrigation::commandProtocolValidAndInvalid()
{
    const QString device = QStringLiteral("PLANT_SIM_IRR_001");
    const QByteArray valid = compact(commandEnvelope(
        device, QStringLiteral("irr-1000-1"), QStringLiteral("start"), 15,
        QStringLiteral("manual"), 1010, 7));
    const CommandParseResult parsed =
        MqttProtocol::parseCommandMessage(MqttProtocol::commandTopic(device), valid);
    QVERIFY2(parsed.ok, qPrintable(parsed.error));
    QCOMPARE(parsed.command.deviceId, device);
    QCOMPARE(parsed.command.commandId, QStringLiteral("irr-1000-1"));
    QCOMPARE(parsed.command.action, QStringLiteral("start"));
    QCOMPARE(parsed.command.durationSeconds, 15);
    QCOMPARE(parsed.command.mode, QStringLiteral("manual"));
    QCOMPARE(parsed.command.expiresAt, qint64(1010));
    QCOMPARE(parsed.command.seq, qint64(7));
    QCOMPARE(parsed.command.timestamp, qint64(1798272000));
    QVERIFY(parsed.command.source == MqttSource::Simulation);

    // stop command: duration 0 allowed, automatic mode allowed.
    const CommandParseResult stopParsed = MqttProtocol::parseCommandMessage(
        MqttProtocol::commandTopic(device),
        compact(commandEnvelope(device, QStringLiteral("irr-1000-2"), QStringLiteral("stop"),
                                0, QStringLiteral("automatic"), 1011)));
    QVERIFY2(stopParsed.ok, qPrintable(stopParsed.error));
    QCOMPARE(stopParsed.command.action, QStringLiteral("stop"));
    QCOMPARE(stopParsed.command.durationSeconds, 0);
    QCOMPARE(stopParsed.command.mode, QStringLiteral("automatic"));

    auto expectInvalid = [&](const QString &topic, const QByteArray &payload,
                             const QString &expected) {
        const CommandParseResult result = MqttProtocol::parseCommandMessage(topic, payload);
        QVERIFY2(!result.ok, qPrintable(QStringLiteral("expected rejection: ") + expected));
        QVERIFY2(!result.error.isEmpty(), "error must not be empty");
        if (!expected.isEmpty()) {
            QVERIFY2(result.error.contains(expected),
                     qPrintable(result.error + QStringLiteral(" expected=") + expected));
        }
    };
    const QString commandTopic = MqttProtocol::commandTopic(device);

    expectInvalid(commandTopic, QByteArray("{bad json"), QStringLiteral("JSON 格式非法"));
    expectInvalid(commandTopic, QByteArray("[]"), QStringLiteral("JSON 顶层必须为对象"));

    QJsonObject missing = commandEnvelope(device, QStringLiteral("irr-1"), QStringLiteral("start"),
                                          5, QStringLiteral("manual"), 1010);
    missing.remove(QStringLiteral("payload"));
    expectInvalid(commandTopic, compact(missing), QStringLiteral("缺少必需字段: payload"));

    expectInvalid(commandTopic,
                  compact(commandEnvelope(device, QStringLiteral("irr-1"), QStringLiteral("start"),
                                          5, QStringLiteral("manual"), 1010, 1, 1798272000,
                                          QStringLiteral("simulation"), QStringLiteral("telemetry"))),
                  QStringLiteral("msg_type 必须为 command"));

    expectInvalid(commandTopic,
                  compact(commandEnvelope(device, QStringLiteral("irr-1"), QStringLiteral("start"),
                                          5, QStringLiteral("manual"), 1010, 1, 1798272000,
                                          QStringLiteral("hardware"))),
                  QStringLiteral("source 必须为 simulation"));

    // wrong topic suffix / wrong device in topic.
    expectInvalid(MqttProtocol::ackTopic(device), valid, QStringLiteral("命令 Topic 格式非法"));
    expectInvalid(MqttProtocol::telemetryTopic(device), valid, QStringLiteral("命令 Topic 格式非法"));
    expectInvalid(MqttProtocol::commandTopic(QStringLiteral("PLANT_SIM_IRR_002")), valid,
                  QStringLiteral("Topic 设备 ID 与消息体 device_id 不一致"));

    auto expectPayloadError = [&](const QString &field, const QJsonValue &value,
                                  const QString &expected) {
        QJsonObject env = commandEnvelope(device, QStringLiteral("irr-1"), QStringLiteral("start"),
                                          5, QStringLiteral("manual"), 1010);
        QJsonObject payload = env.value(QStringLiteral("payload")).toObject();
        if (value.isUndefined()) {
            payload.remove(field);
        } else {
            payload.insert(field, value);
        }
        env.insert(QStringLiteral("payload"), payload);
        expectInvalid(commandTopic, compact(env), expected);
    };
    expectPayloadError(QStringLiteral("command_id"), QJsonValue(QJsonValue::Undefined),
                       QStringLiteral("payload.command_id"));
    expectPayloadError(QStringLiteral("command_id"), QStringLiteral("bad id!"),
                       QStringLiteral("command_id 格式无效"));
    expectPayloadError(QStringLiteral("action"), QJsonValue(QJsonValue::Undefined),
                       QStringLiteral("payload.action"));
    expectPayloadError(QStringLiteral("action"), QStringLiteral("pause"),
                       QStringLiteral("必须为 start 或 stop"));
    expectPayloadError(QStringLiteral("duration"), QJsonValue(QJsonValue::Undefined),
                       QStringLiteral("payload.duration"));
    expectPayloadError(QStringLiteral("duration"), 1.5, QStringLiteral("必须为整数"));
    expectPayloadError(QStringLiteral("duration"), 0, QStringLiteral("1~3600"));
    expectPayloadError(QStringLiteral("duration"), 3601, QStringLiteral("超出允许范围"));
    expectPayloadError(QStringLiteral("mode"), QJsonValue(QJsonValue::Undefined),
                       QStringLiteral("payload.mode"));
    expectPayloadError(QStringLiteral("mode"), QStringLiteral("auto"),
                       QStringLiteral("必须为 manual 或 automatic"));
    expectPayloadError(QStringLiteral("expires_at"), QJsonValue(QJsonValue::Undefined),
                       QStringLiteral("payload.expires_at"));
    expectPayloadError(QStringLiteral("expires_at"), 0, QStringLiteral("超出允许范围"));

    QVERIFY(MqttProtocol::isValidCommandId(QStringLiteral("irr-123-4")));
    QVERIFY(!MqttProtocol::isValidCommandId(QString()));
    QVERIFY(!MqttProtocol::isValidCommandId(QStringLiteral("bad id")));

    // P1 regression: the generic inbound parser still rejects command msg_type
    // and inbound command topics exactly as before (desktop does not accept
    // downlink commands from the broker).
    const MqttParseResult generic = MqttProtocol::parseMessage(commandTopic, valid);
    QVERIFY(!generic.ok);
    QVERIFY2(generic.error.contains(QStringLiteral("不支持的消息类型")), qPrintable(generic.error));
    QJsonObject telemetryOnCommand = commandEnvelope(
        device, QStringLiteral("irr-1"), QStringLiteral("start"), 5,
        QStringLiteral("manual"), 1010, 1, 1798272000, QStringLiteral("simulation"),
        QStringLiteral("telemetry"));
    const MqttParseResult inboundCommandTopic =
        MqttProtocol::parseMessage(commandTopic, compact(telemetryOnCommand));
    QVERIFY(!inboundCommandTopic.ok);
    QVERIFY2(inboundCommandTopic.error.contains(QStringLiteral("command 为下行 Topic")),
             qPrintable(inboundCommandTopic.error));
}

void TestIrrigation::ackProtocolValidationAndLegacyCompatibility()
{
    IrrigationAckPayload ack;
    QString error;
    QJsonObject payload;
    payload.insert(QStringLiteral("command_id"), QStringLiteral("irr-1000-1"));
    payload.insert(QStringLiteral("result"), QStringLiteral("success"));
    payload.insert(QStringLiteral("message"), QStringLiteral("模拟水泵已启动"));
    QVERIFY2(MqttProtocol::validateIrrigationAckPayload(payload, &ack, &error),
             qPrintable(error));
    QCOMPARE(ack.commandId, QStringLiteral("irr-1000-1"));
    QCOMPARE(ack.result, QStringLiteral("success"));
    QCOMPARE(ack.message, QStringLiteral("模拟水泵已启动"));

    payload.insert(QStringLiteral("result"), QStringLiteral("failed"));
    QVERIFY(MqttProtocol::validateIrrigationAckPayload(payload, &ack, &error));
    QCOMPARE(ack.result, QStringLiteral("failed"));
    payload.insert(QStringLiteral("result"), QStringLiteral("rejected"));
    QVERIFY(MqttProtocol::validateIrrigationAckPayload(payload, &ack, &error));
    QCOMPARE(ack.result, QStringLiteral("rejected"));

    auto expectInvalid = [&](const QJsonObject &bad, const QString &expected) {
        QString rejectError;
        QVERIFY(!MqttProtocol::validateIrrigationAckPayload(bad, nullptr, &rejectError));
        QVERIFY2(rejectError.contains(expected), qPrintable(rejectError));
    };
    QJsonObject bad = payload;
    bad.insert(QStringLiteral("result"), QStringLiteral("accepted"));
    expectInvalid(bad, QStringLiteral("success、failed 或 rejected"));
    bad = payload;
    bad.remove(QStringLiteral("message"));
    expectInvalid(bad, QStringLiteral("payload.message"));
    bad = payload;
    bad.insert(QStringLiteral("message"), 123);
    expectInvalid(bad, QStringLiteral("payload.message"));
    bad = payload;
    bad.insert(QStringLiteral("command_id"), QStringLiteral("bad id!"));
    expectInvalid(bad, QStringLiteral("command_id"));
    bad = payload;
    bad.remove(QStringLiteral("command_id"));
    expectInvalid(bad, QStringLiteral("command_id"));
    bad = payload;
    bad.insert(QStringLiteral("message"), QString(300, QLatin1Char('x')));
    expectInvalid(bad, QStringLiteral("超过 240"));

    // Legacy P1 ACK (accepted, no message) is still accepted by the generic
    // envelope parser so P1/P1-R traffic keeps working; the control service
    // rejects it as an irrigation ACK (tested separately).
    QJsonObject legacyPayload;
    legacyPayload.insert(QStringLiteral("command_id"), QStringLiteral("cmd-0001"));
    legacyPayload.insert(QStringLiteral("result"), QStringLiteral("accepted"));
    QJsonObject legacy = commandEnvelope(QStringLiteral("PLANT_SIM_001"), QStringLiteral("cmd-0001"),
                                         QStringLiteral("start"), 5, QStringLiteral("manual"),
                                         1010);
    legacy.insert(QStringLiteral("msg_type"), QStringLiteral("ack"));
    legacy.insert(QStringLiteral("payload"), legacyPayload);
    const MqttParseResult parsed = MqttProtocol::parseMessage(
        MqttProtocol::ackTopic(QStringLiteral("PLANT_SIM_001")), compact(legacy));
    QVERIFY2(parsed.ok, qPrintable(parsed.error));
    QVERIFY(parsed.message.type == MqttMessageType::Ack);
}

void TestIrrigation::simulatorNormalStartStopAutoEnd()
{
    qint64 now = 1000;
    IrrigationSimulatorDevice device(QStringLiteral("PLANT_SIM_IRR_001"));
    device.setClock([&now]() { return now; });
    QVector<SimulatorAck> acks;
    connect(&device, &IrrigationSimulatorDevice::ackReady, this,
            [&acks](const SimulatorAck &ack) { acks.append(ack); });
    int pumpEvents = 0;
    connect(&device, &IrrigationSimulatorDevice::pumpStateChanged, this,
            [&pumpEvents](bool, const QString &, int) { ++pumpEvents; });
    QVERIFY(!device.pumpRunning());

    // Normal start: ACK success, simulated pump running, remaining time.
    QVERIFY2(device.handleCommand(commandObject(QStringLiteral("irr-1000-1"),
                                                 QStringLiteral("start"), 5,
                                                 QStringLiteral("manual"), 1010)),
             "valid start must be handled");
    QVERIFY(device.pumpRunning());
    QCOMPARE(device.activeCommandId(), QStringLiteral("irr-1000-1"));
    QCOMPARE(device.remainingSeconds(), 5);
    QCOMPARE(acks.size(), 1);
    QCOMPARE(acks.at(0).result, QStringLiteral("success"));
    QVERIFY(acks.at(0).message.contains(QStringLiteral("模拟水泵已启动")));
    QVERIFY(acks.at(0).message.contains(QStringLiteral("仅模拟")));
    QCOMPARE(acks.at(0).seq, qint64(1));
    QCOMPARE(acks.at(0).timestamp, qint64(1000));
    QCOMPARE(pumpEvents, 1);

    // Still running before the duration; auto-end exactly at duration.
    now = 1004;
    device.tick(now);
    QVERIFY(device.pumpRunning());
    QCOMPARE(device.remainingSeconds(), 1);
    now = 1005;
    device.tick(now);
    QVERIFY(!device.pumpRunning());
    QCOMPARE(pumpEvents, 2);
    QCOMPARE(device.remainingSeconds(), 0);

    // Stop when nothing runs -> rejected with explicit ACK.
    QVERIFY(device.handleCommand(commandObject(QStringLiteral("irr-1005-2"),
                                               QStringLiteral("stop"), 0, QStringLiteral("manual"),
                                               1015)));
    QCOMPARE(acks.size(), 2);
    QCOMPARE(acks.last().result, QStringLiteral("rejected"));
    QVERIFY(acks.last().message.contains(QStringLiteral("没有正在执行")));

    // Start again, then stop via command; pump stops, ACK success.
    QVERIFY(device.handleCommand(commandObject(QStringLiteral("irr-1005-3"),
                                               QStringLiteral("start"), 10,
                                               QStringLiteral("manual"), 1020)));
    QVERIFY(device.pumpRunning());
    QVERIFY(device.handleCommand(commandObject(QStringLiteral("irr-1006-4"),
                                               QStringLiteral("stop"), 0,
                                               QStringLiteral("manual"), 1020)));
    QVERIFY(!device.pumpRunning());
    QCOMPARE(acks.size(), 4);
    QCOMPARE(acks.at(2).result, QStringLiteral("success"));
    QCOMPARE(acks.at(3).action, QStringLiteral("stop"));
    QCOMPARE(acks.at(3).result, QStringLiteral("success"));
    QVERIFY(acks.at(3).message.contains(QStringLiteral("模拟水泵已停止")));

    // Duplicate command_id is ignored and never re-executed or re-ACKed.
    const int ackCount = acks.size();
    QString error;
    QVERIFY(!device.handleCommand(commandObject(QStringLiteral("irr-1005-3"),
                                                QStringLiteral("start"), 10,
                                                QStringLiteral("manual"), 1020), &error));
    QVERIFY2(error.contains(QStringLiteral("重复命令")), qPrintable(error));
    QCOMPARE(acks.size(), ackCount);
    QVERIFY(!device.pumpRunning());

    // Defensive core checks (normally rejected earlier by the protocol parser).
    QVERIFY(!device.handleCommand(commandObject(QStringLiteral("irr-1"), QStringLiteral("start"),
                                                5, QStringLiteral("manual"), 1030,
                                                QStringLiteral("OTHER_DEV"))));
    IrrigationCommand hardware = commandObject(QStringLiteral("irr-2"), QStringLiteral("start"),
                                               5, QStringLiteral("manual"), 1030);
    hardware.source = MqttSource::Hardware;
    QVERIFY(!device.handleCommand(hardware));
    QVERIFY(!device.handleCommand(commandObject(QStringLiteral("irr-3"), QStringLiteral("start"),
                                                0, QStringLiteral("manual"), 1030)));
    QVERIFY(!device.handleCommand(commandObject(QStringLiteral("irr-4"), QStringLiteral("start"),
                                                5, QStringLiteral("manual"), 0)));
    QCOMPARE(acks.size(), ackCount);
}

void TestIrrigation::simulatorExpiredDelayFaultAndOffline()
{
    qint64 now = 1000;
    IrrigationSimulatorDevice device(QStringLiteral("PLANT_SIM_IRR_001"));
    device.setClock([&now]() { return now; });
    QVector<SimulatorAck> acks;
    connect(&device, &IrrigationSimulatorDevice::ackReady, this,
            [&acks](const SimulatorAck &ack) { acks.append(ack); });

    // Expired command: rejected, never executed.
    QVERIFY(device.handleCommand(commandObject(QStringLiteral("irr-0999-1"),
                                               QStringLiteral("start"), 5,
                                               QStringLiteral("manual"), 999)));
    QCOMPARE(acks.size(), 1);
    QCOMPARE(acks.at(0).result, QStringLiteral("rejected"));
    QVERIFY(acks.at(0).message.contains(QStringLiteral("命令已过期")));
    QVERIFY(!device.pumpRunning());

    // Fault injection: reject.
    device.setFaultMode(IrrigationSimulatorDevice::FaultMode::Reject);
    QVERIFY(device.handleCommand(commandObject(QStringLiteral("irr-1000-2"),
                                               QStringLiteral("start"), 5,
                                               QStringLiteral("manual"), 1010)));
    QCOMPARE(acks.size(), 2);
    QCOMPARE(acks.at(1).result, QStringLiteral("rejected"));
    QVERIFY(acks.at(1).message.contains(QStringLiteral("故障注入")));
    QVERIFY(!device.pumpRunning());

    // Fault injection: execution failure.
    device.setFaultMode(IrrigationSimulatorDevice::FaultMode::Fail);
    QVERIFY(device.handleCommand(commandObject(QStringLiteral("irr-1000-3"),
                                               QStringLiteral("start"), 5,
                                               QStringLiteral("manual"), 1010)));
    QCOMPARE(acks.size(), 3);
    QCOMPARE(acks.at(2).result, QStringLiteral("failed"));
    QVERIFY(acks.at(2).message.contains(QStringLiteral("模拟执行失败")));
    QVERIFY(!device.pumpRunning());

    // Delayed response: ACK is emitted only after the configured delay.
    device.setFaultMode(IrrigationSimulatorDevice::FaultMode::None);
    device.setResponseDelayMs(150);
    QElapsedTimer elapsed;
    elapsed.start();
    QVERIFY(device.handleCommand(commandObject(QStringLiteral("irr-1000-4"),
                                               QStringLiteral("start"), 5,
                                               QStringLiteral("manual"), 1010)));
    QCOMPARE(acks.size(), 3); // not yet emitted
    QVERIFY(device.pumpRunning());
    QTRY_COMPARE_WITH_TIMEOUT(acks.size(), 4, 1000);
    QVERIFY2(elapsed.elapsed() >= 120, "ACK must be delayed by about response-delay-ms");
    QCOMPARE(acks.at(3).result, QStringLiteral("success"));
    QCOMPARE(acks.at(3).commandId, QStringLiteral("irr-1000-4"));
    device.setResponseDelayMs(0);

    // Offline: commands are ignored (no ACK, no execution change).
    now = 1001;
    device.tick(now); // still running (duration 5 started at 1000)
    device.setLinkUp(false);
    QString error;
    QVERIFY(!device.handleCommand(commandObject(QStringLiteral("irr-1001-5"),
                                                QStringLiteral("stop"), 0,
                                                QStringLiteral("manual"), 1011), &error));
    QVERIFY2(error.contains(QStringLiteral("设备离线")), qPrintable(error));
    QCOMPARE(acks.size(), 4);
    QVERIFY(device.pumpRunning());

    // Link recovery: valid commands are accepted again (existing pump finishes
    // at its duration first).
    device.setLinkUp(true);
    now = 1005;
    device.tick(now);
    QVERIFY(!device.pumpRunning());
    QVERIFY(device.handleCommand(commandObject(QStringLiteral("irr-1005-6"),
                                               QStringLiteral("start"), 3,
                                               QStringLiteral("automatic"), 1015)));
    QVERIFY(device.pumpRunning());
    QCOMPARE(acks.size(), 5);
    QCOMPARE(acks.at(4).result, QStringLiteral("success"));
    QCOMPARE(acks.at(4).action, QStringLiteral("start"));
}

void TestIrrigation::controlServiceClosedLoopAndPersistence()
{
    ControlHarness h;
    QVERIFY2(h.ok, qPrintable(h.error));
    const QString device = QStringLiteral("PLANT_SIM_IRR_001");
    bringOnline(&h.devices, device);

    QString error;
    QVERIFY2(h.service.requestStart(device, 1, IrrigationMode::Manual, &error), qPrintable(error));

    // Published command protocol details (service builds the envelope; UI never does).
    QCOMPARE(h.publisher.published.size(), 1);
    QCOMPARE(h.publisher.published.at(0).topic, MqttProtocol::commandTopic(device));
    QCOMPARE(h.publisher.published.at(0).qos, quint8(1));
    CommandParseResult parsed;
    QVERIFY(h.parseLast(&parsed));
    IrrigationSession session;
    QVERIFY(h.service.sessionForDevice(device, &session));
    QCOMPARE(session.state, IrrigationCommandState::WaitingAck);
    QCOMPARE(session.mode, IrrigationMode::Manual);
    QCOMPARE(parsed.command.deviceId, device);
    QCOMPARE(parsed.command.commandId, session.startCommandId);
    QCOMPARE(parsed.command.action, QStringLiteral("start"));
    QCOMPARE(parsed.command.durationSeconds, 1);
    QCOMPARE(parsed.command.mode, QStringLiteral("manual"));
    QCOMPARE(parsed.command.seq, qint64(1));
    QCOMPARE(session.seq, qint64(1));
    QVERIFY(parsed.command.source == MqttSource::Simulation);
    const qint64 now = QDateTime::currentSecsSinceEpoch();
    QVERIFY(parsed.command.expiresAt >= now + 5);
    QVERIFY(parsed.command.expiresAt <= now + 15);

    // Publish success is NOT execution success: waiting ACK, no record yet.
    QCOMPARE(h.records.size(), 0);
    QVector<IrrigationRecord> stored;
    QVERIFY2(h.repo.loadRecent(10, &stored, &error), qPrintable(error));
    QCOMPARE(stored.size(), 0);
    QCOMPARE(stateName(session.state), QStringLiteral("等待应答"));

    // Matching ACK success -> Executing; still not recorded until completion.
    h.service.handleParsedMessage(makeAck(device, session.startCommandId,
                                          QStringLiteral("success"),
                                          QStringLiteral("模拟水泵已启动（仅模拟）"), 10));
    QVERIFY(h.service.sessionForDevice(device, &session));
    QCOMPARE(session.state, IrrigationCommandState::Executing);
    QCOMPARE(session.ackResult, QStringLiteral("success"));
    QCOMPARE(h.records.size(), 0);
    QCOMPARE(stateName(session.state), QStringLiteral("执行中"));

    // Duration (1 s) completes -> Succeeded and record persisted.
    QVERIFY2(waitForState(&h.service, device, IrrigationCommandState::Succeeded, 3000),
             qPrintable(h.service.sessionForDevice(device, &session)
                            ? irrigationCommandStateLabel(session.state) : QStringLiteral("no session")));
    QVERIFY(h.service.sessionForDevice(device, &session));
    QCOMPARE(session.state, IrrigationCommandState::Succeeded);
    QCOMPARE(session.startCommandId, parsed.command.commandId);
    QCOMPARE(h.records.size(), 1);
    QVERIFY2(h.repo.loadRecent(10, &stored, &error), qPrintable(error));
    QCOMPARE(stored.size(), 1);
    const IrrigationRecord record = stored.at(0);
    QVERIFY(record.id > 0);
    QCOMPARE(record.deviceId, device);
    QCOMPARE(record.commandId, session.startCommandId);
    QCOMPARE(record.mode, QStringLiteral("manual"));
    QVERIFY(record.source == QStringLiteral("simulation"));
    QCOMPARE(record.ackResult, QStringLiteral("success"));
    QVERIFY(record.hasDuration);
    QCOMPARE(record.durationSeconds, 1);
    QVERIFY(record.triggerType.contains(QStringLiteral("手动")));
    QVERIFY(record.triggerType.contains(QStringLiteral("模拟")));
    QVERIFY(record.result.contains(QStringLiteral("模拟")));
    QVERIFY(record.result.contains(QStringLiteral("执行成功")));
    QVERIFY(record.failureReason.isEmpty());
    QVERIFY(record.timestamp.contains(QLatin1Char(' ')));

    // Second start: seq increments; stop goes through MQTT command + ACK too.
    QVERIFY2(h.service.requestStart(device, 5, IrrigationMode::Manual, &error), qPrintable(error));
    QCOMPARE(h.publisher.published.size(), 2);
    QVERIFY(h.parseLast(&parsed));
    QCOMPARE(parsed.command.seq, qint64(2));
    QVERIFY(h.service.sessionForDevice(device, &session));
    const QString secondStartId = session.startCommandId;
    QVERIFY(secondStartId != record.commandId);
    h.service.handleParsedMessage(makeAck(device, secondStartId, QStringLiteral("success"),
                                          QStringLiteral("模拟水泵已启动（仅模拟）"), 11));
    QVERIFY(h.service.sessionForDevice(device, &session));
    QCOMPARE(session.state, IrrigationCommandState::Executing);

    // Stop before start ACK is rejected (covered below); here start is
    // executing so stop publishes a stop command.
    QVERIFY2(h.service.requestStop(device, IrrigationMode::Manual, &error), qPrintable(error));
    QCOMPARE(h.publisher.published.size(), 3);
    QVERIFY(h.parseLast(&parsed));
    QCOMPARE(parsed.command.action, QStringLiteral("stop"));
    QCOMPARE(parsed.command.durationSeconds, 0);
    QCOMPARE(parsed.command.seq, qint64(3));
    QVERIFY(h.service.sessionForDevice(device, &session));
    QCOMPARE(session.state, IrrigationCommandState::WaitingAck);
    QVERIFY(session.activeAction == IrrigationAction::Stop);
    const QString stopId = session.activeCommandId;
    QCOMPARE(parsed.command.commandId, stopId);
    h.service.handleParsedMessage(makeAck(device, stopId, QStringLiteral("success"),
                                          QStringLiteral("模拟水泵已停止（仅模拟）"), 12));
    QVERIFY(h.service.sessionForDevice(device, &session));
    QCOMPARE(session.state, IrrigationCommandState::Succeeded);
    QCOMPARE(h.records.size(), 2);
    QVERIFY2(h.repo.loadRecent(10, &stored, &error), qPrintable(error));
    QCOMPARE(stored.size(), 2);
    QCOMPARE(stored.at(0).commandId, stopId);
    QCOMPARE(stored.at(0).ackResult, QStringLiteral("success"));
    QVERIFY(stored.at(0).result.contains(QStringLiteral("已停止")));
    QVERIFY(stored.at(0).result.contains(QStringLiteral("模拟")));
    QVERIFY(stored.at(0).remark.contains(secondStartId));

    // Stop while start ACK is pending is rejected; cancel produces Cancelled.
    QVERIFY2(h.service.requestStart(device, 5, IrrigationMode::Manual, &error), qPrintable(error));
    QVERIFY(h.service.sessionForDevice(device, &session));
    QVERIFY(!h.service.requestStop(device, IrrigationMode::Manual, &error));
    QVERIFY2(error.contains(QStringLiteral("尚未收到 ACK")), qPrintable(error));
    QCOMPARE(h.publisher.published.size(), 4);
    QVERIFY2(h.service.cancelActive(device, QStringLiteral("用户取消待处理命令"), &error),
             qPrintable(error));
    QVERIFY(h.service.sessionForDevice(device, &session));
    QCOMPARE(session.state, IrrigationCommandState::Cancelled);
    QCOMPARE(session.ackResult, QStringLiteral("cancelled"));
    QCOMPARE(stateName(session.state), QStringLiteral("已取消"));
    QCOMPARE(h.records.size(), 3);
    QCOMPARE(h.records.last().ackResult, QStringLiteral("cancelled"));
    QVERIFY(h.records.last().result.contains(QStringLiteral("已取消（仅模拟")));
    QVERIFY(!h.service.cancelActive(device, QString(), &error));
    QVERIFY(!h.service.requestStop(device, IrrigationMode::Manual, &error));
    QVERIFY2(error.contains(QStringLiteral("当前没有正在执行")), qPrintable(error));

    // Concurrent command conflict: second start while waiting ACK / executing.
    QVERIFY2(h.service.requestStart(device, 5, IrrigationMode::Manual, &error), qPrintable(error));
    QVERIFY(h.service.sessionForDevice(device, &session));
    const QString fourthId = session.startCommandId;
    QVERIFY(!h.service.requestStart(device, 5, IrrigationMode::Manual, &error));
    QVERIFY2(error.contains(QStringLiteral("禁止重复启动")), qPrintable(error));
    QVERIFY(error.contains(fourthId));
    h.service.handleParsedMessage(makeAck(device, fourthId, QStringLiteral("success"),
                                          QStringLiteral("已启动（仅模拟）"), 13));
    QVERIFY(h.service.sessionForDevice(device, &session));
    QCOMPARE(session.state, IrrigationCommandState::Executing);
    QVERIFY(!h.service.requestStart(device, 5, IrrigationMode::Manual, &error));
    QVERIFY2(error.contains(QStringLiteral("禁止重复启动")), qPrintable(error));
    QVERIFY(h.service.isDeviceBusy(device));
    QVERIFY(h.service.cancelActive(device, QStringLiteral("x"), &error) == false);
    QVERIFY2(error.contains(QStringLiteral("必须通过 MQTT 停止命令")), qPrintable(error));

    // Validation rejections do not publish and do not create records.
    const int publishedBefore = h.publisher.published.size();
    const int recordsBefore = h.records.size();
    QVERIFY(!h.service.requestStart(QStringLiteral("bad id!"), 1, IrrigationMode::Manual, &error));
    QVERIFY2(error.contains(QStringLiteral("设备 ID 无效")), qPrintable(error));
    QVERIFY(!h.service.requestStart(device, 0, IrrigationMode::Manual, &error));
    QVERIFY(!h.service.requestStart(device, 1, IrrigationMode::Manual, &error));
    QVERIFY2(error.contains(QStringLiteral("禁止重复启动")), qPrintable(error));
    QVERIFY(!h.service.requestStart(QStringLiteral("PLANT_UNKNOWN"), 1, IrrigationMode::Manual,
                                    &error));
    QVERIFY2(error.contains(QStringLiteral("未上报状态")), qPrintable(error));
    QCOMPARE(h.publisher.published.size(), publishedBefore);
    QCOMPARE(h.records.size(), recordsBefore);
}

void TestIrrigation::controlServicePublishFailureOfflineHardwareDuration()
{
    {
        ControlHarness h;
        QVERIFY2(h.ok, qPrintable(h.error));
        const QString device = QStringLiteral("PLANT_SIM_IRR_001");
        bringOnline(&h.devices, device);
        QString error;

        // Disconnected publisher: explicit publish failure, failed session and
        // persisted failure record; no success is claimed.
        h.publisher.connected = false;
        QVERIFY(!h.service.requestStart(device, 5, IrrigationMode::Manual, &error));
        QVERIFY2(error.contains(QStringLiteral("命令发布失败")), qPrintable(error));
        QVERIFY2(error.contains(QStringLiteral("未连接到 Broker")), qPrintable(error));
        IrrigationSession session;
        QVERIFY(h.service.sessionForDevice(device, &session));
        QCOMPARE(session.state, IrrigationCommandState::Failed);
        QCOMPARE(session.ackResult, QStringLiteral("publish_failed"));
        QCOMPARE(h.publisher.published.size(), 0);
        QCOMPARE(h.records.size(), 1);
        QCOMPARE(h.records.at(0).ackResult, QStringLiteral("publish_failed"));
        QVERIFY(h.records.at(0).result.contains(QStringLiteral("命令发布失败（仅模拟")));
        QVERIFY(h.records.at(0).failureReason.contains(QStringLiteral("未连接到 Broker")));
        QVERIFY(!h.service.isDeviceBusy(device));

        // Connected but MQTT client rejects the publish request.
        h.publisher.connected = true;
        h.publisher.acceptPublish = false;
        QVERIFY(!h.service.requestStart(device, 5, IrrigationMode::Manual, &error));
        QVERIFY2(error.contains(QStringLiteral("MQTT 发布未被接受")), qPrintable(error));
        QVERIFY(h.records.at(1).result.contains(QStringLiteral("命令发布失败（仅模拟")));
        QVERIFY(h.records.at(1).ackResult == QStringLiteral("publish_failed"));
        h.publisher.acceptPublish = true;

        // Offline device (status online=false) is rejected before publishing.
        const int publishedBefore = h.publisher.published.size();
        const int recordsBefore = h.records.size();
        h.devices.applyMessage(makeStatus(device, MqttSource::Simulation, false, 10, 1798272100));
        QVERIFY(!h.service.requestStart(device, 5, IrrigationMode::Manual, &error));
        QVERIFY2(error.contains(QStringLiteral("设备离线")), qPrintable(error));
        QCOMPARE(h.publisher.published.size(), publishedBefore);
        QCOMPARE(h.records.size(), recordsBefore);

        // Unknown device.
        QVERIFY(!h.service.requestStart(QStringLiteral("PLANT_UNKNOWN"), 5,
                                        IrrigationMode::Manual, &error));
        QVERIFY2(error.contains(QStringLiteral("未上报状态")), qPrintable(error));

        // Hardware devices are never eligible (only simulated devices).
        const QString hardware = QStringLiteral("PLANT_HW_001");
        bringOnline(&h.devices, hardware, MqttSource::Hardware);
        QVERIFY(!h.service.requestStart(hardware, 5, IrrigationMode::Manual, &error));
        QVERIFY2(error.contains(QStringLiteral("仅支持对模拟设备")), qPrintable(error));
        QVERIFY2(error.contains(QStringLiteral("hardware")), qPrintable(error));

        // Duration / max duration / invalid ID validation.
        h.devices.applyMessage(makeStatus(device, MqttSource::Simulation, true, 11, 1798272200));
        h.service.setMaxDurationSec(30);
        QVERIFY(!h.service.requestStart(device, 0, IrrigationMode::Manual, &error));
        QVERIFY2(error.contains(QStringLiteral("1~30 秒")), qPrintable(error));
        QVERIFY(!h.service.requestStart(device, 31, IrrigationMode::Manual, &error));
        QVERIFY2(error.contains(QStringLiteral("1~30 秒")), qPrintable(error));
        QVERIFY(!h.service.requestStart(QStringLiteral("bad id!"), 5,
                                        IrrigationMode::Manual, &error));
        QVERIFY2(error.contains(QStringLiteral("设备 ID 无效")), qPrintable(error));
        QCOMPARE(h.publisher.published.size(), publishedBefore);
        QCOMPARE(h.records.size(), recordsBefore);

        // Valid duration boundary (max) is accepted.
        QVERIFY2(h.service.requestStart(device, 30, IrrigationMode::Manual, &error),
                 qPrintable(error));
        QCOMPARE(h.publisher.published.size(), publishedBefore + 1);
        CommandParseResult parsed;
        QVERIFY(h.parseLast(&parsed));
        QCOMPARE(parsed.command.durationSeconds, 30);
    }
}

void TestIrrigation::controlServiceAckTimeoutAndLateAck()
{
    ControlHarness h;
    QVERIFY2(h.ok, qPrintable(h.error));
    const QString device = QStringLiteral("PLANT_SIM_IRR_001");
    bringOnline(&h.devices, device);
    h.service.setAckTimeoutMs(120);

    QVector<QString> ignoredReasons;
    connect(&h.service, &IrrigationControlService::ackIgnored, this,
            [&ignoredReasons](const QString &, const QString &, const QString &reason) {
                ignoredReasons.append(reason);
            });

    QString error;
    QVERIFY2(h.service.requestStart(device, 5, IrrigationMode::Manual, &error), qPrintable(error));
    IrrigationSession session;
    QVERIFY(h.service.sessionForDevice(device, &session));
    const QString commandId = session.startCommandId;

    // No ACK: explicit timeout, never success, never "device stopped".
    QVERIFY2(waitForState(&h.service, device, IrrigationCommandState::TimedOut, 2000),
             "start command must time out without ACK");
    QVERIFY(h.service.sessionForDevice(device, &session));
    QCOMPARE(session.state, IrrigationCommandState::TimedOut);
    QCOMPARE(session.ackResult, QStringLiteral("timeout"));
    QCOMPARE(stateName(session.state), QStringLiteral("超时"));
    QVERIFY(session.message.contains(QStringLiteral("不视为执行成功")));
    QVERIFY(session.message.contains(QStringLiteral("不认定设备已停止")));
    QCOMPARE(h.records.size(), 1);
    QCOMPARE(h.records.at(0).commandId, commandId);
    QCOMPARE(h.records.at(0).ackResult, QStringLiteral("timeout"));
    QVERIFY(h.records.at(0).result.contains(QStringLiteral("ACK 超时（仅模拟")));
    QVERIFY(h.records.at(0).result.contains(QStringLiteral("不视为执行成功")));
    QVERIFY(h.records.at(0).failureReason.contains(QStringLiteral("ACK 超时")));

    // Late ACK after timeout is ignored: cannot turn timeout into success and
    // does not add a record.
    const int ignoredBefore = ignoredReasons.size();
    h.service.handleParsedMessage(makeAck(device, commandId, QStringLiteral("success"),
                                          QStringLiteral("迟到 ACK"), 20));
    QVERIFY(h.service.sessionForDevice(device, &session));
    QCOMPARE(session.state, IrrigationCommandState::TimedOut);
    QCOMPARE(session.ackResult, QStringLiteral("timeout"));
    QCOMPARE(h.records.size(), 1);
    QCOMPARE(ignoredReasons.size(), ignoredBefore + 1);
    QVERIFY(ignoredReasons.last().contains(QStringLiteral("忽略迟到/重复 ACK")));
    // Repeated late ACK is treated as duplicate and still ignored.
    h.service.handleParsedMessage(makeAck(device, commandId, QStringLiteral("success"),
                                          QStringLiteral("迟到 ACK"), 21));
    QCOMPARE(h.records.size(), 1);
    QVERIFY(ignoredReasons.last().contains(QStringLiteral("重复 ACK")));

    // Stop command ACK timeout: device state unknown, not treated as stopped.
    QVERIFY2(h.service.requestStart(device, 5, IrrigationMode::Manual, &error), qPrintable(error));
    QVERIFY(h.service.sessionForDevice(device, &session));
    const QString secondId = session.startCommandId;
    h.service.handleParsedMessage(makeAck(device, secondId, QStringLiteral("success"),
                                          QStringLiteral("已启动（仅模拟）"), 22));
    QVERIFY(h.service.sessionForDevice(device, &session));
    QCOMPARE(session.state, IrrigationCommandState::Executing);
    QVERIFY2(h.service.requestStop(device, IrrigationMode::Manual, &error), qPrintable(error));
    QVERIFY(h.service.sessionForDevice(device, &session));
    const QString stopId = session.activeCommandId;
    QVERIFY(waitForState(&h.service, device, IrrigationCommandState::TimedOut, 2000));
    QVERIFY(h.service.sessionForDevice(device, &session));
    QCOMPARE(session.state, IrrigationCommandState::TimedOut);
    QVERIFY(session.message.contains(QStringLiteral("未确认设备已停止")));
    QVERIFY(session.message.contains(QStringLiteral("不视为已停止")));
    QCOMPARE(h.records.size(), 2);
    QCOMPARE(h.records.at(1).commandId, stopId);
    QCOMPARE(h.records.at(1).ackResult, QStringLiteral("timeout"));
    QVERIFY(h.records.at(1).result.contains(QStringLiteral("不视为已停止")));
    QVERIFY(h.records.at(1).result.contains(QStringLiteral("设备状态未知")));
    // The stopped completion timer must not later overwrite the timeout.
    QTest::qWait(150);
    QVERIFY(h.service.sessionForDevice(device, &session));
    QCOMPARE(session.state, IrrigationCommandState::TimedOut);
    QCOMPARE(h.records.size(), 2);
}

void TestIrrigation::controlServiceWrongDuplicateInvalidAck()
{
    ControlHarness h;
    QVERIFY2(h.ok, qPrintable(h.error));
    const QString deviceA = QStringLiteral("PLANT_SIM_IRR_001");
    const QString deviceB = QStringLiteral("PLANT_SIM_IRR_002");
    bringOnline(&h.devices, deviceA);
    bringOnline(&h.devices, deviceB);

    QVector<QString> ignoredReasons;
    connect(&h.service, &IrrigationControlService::ackIgnored, this,
            [&ignoredReasons](const QString &, const QString &, const QString &reason) {
                ignoredReasons.append(reason);
            });
    QVector<QString> acceptedIds;
    connect(&h.service, &IrrigationControlService::ackAccepted, this,
            [&acceptedIds](const QString &, const QString &commandId, const QString &,
                           const QString &) {
                acceptedIds.append(commandId);
            });

    QString error;
    QVERIFY2(h.service.requestStart(deviceA, 2, IrrigationMode::Manual, &error), qPrintable(error));
    IrrigationSession session;
    QVERIFY(h.service.sessionForDevice(deviceA, &session));
    const QString commandId = session.startCommandId;

    auto sessionStillWaiting = [&]() {
        IrrigationSession current;
        return h.service.sessionForDevice(deviceA, &current)
            && current.state == IrrigationCommandState::WaitingAck
            && current.activeCommandId == commandId
            && h.records.isEmpty();
    };

    // Wrong device ACK (device B carries command_id of device A's pending command).
    h.service.handleParsedMessage(makeAck(deviceB, commandId, QStringLiteral("success"),
                                          QStringLiteral("错误设备 ACK"), 30));
    QVERIFY(sessionStillWaiting());
    QVERIFY(ignoredReasons.last().contains(QStringLiteral("无匹配的待处理灌溉命令")));

    // Wrong command_id on the right device.
    h.service.handleParsedMessage(makeAck(deviceA, QStringLiteral("irr-wrong-1"),
                                          QStringLiteral("success"),
                                          QStringLiteral("错误命令 ACK"), 31));
    QVERIFY(sessionStillWaiting());
    QVERIFY(ignoredReasons.last().contains(QStringLiteral("不匹配")));
    QVERIFY(ignoredReasons.last().contains(commandId));

    // Legacy/invalid result value: never confirms success.
    h.service.handleParsedMessage(makeAck(deviceA, commandId, QStringLiteral("accepted"),
                                          QStringLiteral("旧式 ACK"), 32));
    QVERIFY(sessionStillWaiting());
    QVERIFY(ignoredReasons.last().contains(QStringLiteral("ACK 非法")));

    // Missing message field: invalid ACK, ignored.
    MqttMessage missingMessage = makeAck(deviceA, commandId, QStringLiteral("success"),
                                         QString(), 33);
    missingMessage.payload.remove(QStringLiteral("message"));
    h.service.handleParsedMessage(missingMessage);
    QVERIFY(sessionStillWaiting());
    QVERIFY(ignoredReasons.last().contains(QStringLiteral("ACK 非法")));

    // Completely unrelated ACK for a device with no session.
    h.service.handleParsedMessage(makeAck(QStringLiteral("PLANT_OTHER_001"),
                                          QStringLiteral("irr-other-1"),
                                          QStringLiteral("success"),
                                          QStringLiteral("无关 ACK"), 34));
    QVERIFY(sessionStillWaiting());
    QVERIFY(ignoredReasons.last().contains(QStringLiteral("无匹配")));

    // Correct ACK is accepted exactly once; duplicate ACK is ignored.
    h.service.handleParsedMessage(makeAck(deviceA, commandId, QStringLiteral("success"),
                                          QStringLiteral("已启动（仅模拟）"), 35));
    QCOMPARE(acceptedIds.size(), 1);
    QCOMPARE(acceptedIds.at(0), commandId);
    QVERIFY(h.service.sessionForDevice(deviceA, &session));
    QCOMPARE(session.state, IrrigationCommandState::Executing);
    const int acceptedBeforeDuplicate = acceptedIds.size();
    const int ignoredBeforeDuplicate = ignoredReasons.size();
    h.service.handleParsedMessage(makeAck(deviceA, commandId, QStringLiteral("success"),
                                          QStringLiteral("重复 ACK"), 36));
    QCOMPARE(acceptedIds.size(), acceptedBeforeDuplicate);
    QCOMPARE(ignoredReasons.size(), ignoredBeforeDuplicate + 1);
    QVERIFY(ignoredReasons.last().contains(QStringLiteral("重复 ACK")));
    QVERIFY(h.service.sessionForDevice(deviceA, &session));
    QCOMPARE(session.state, IrrigationCommandState::Executing);

    // Finish via stop command + ACK; duplicate stop ACK also ignored.
    QVERIFY2(h.service.requestStop(deviceA, IrrigationMode::Manual, &error), qPrintable(error));
    QVERIFY(h.service.sessionForDevice(deviceA, &session));
    const QString stopId = session.activeCommandId;
    h.service.handleParsedMessage(makeAck(deviceA, stopId, QStringLiteral("success"),
                                          QStringLiteral("已停止（仅模拟）"), 37));
    QVERIFY(h.service.sessionForDevice(deviceA, &session));
    QCOMPARE(session.state, IrrigationCommandState::Succeeded);
    QCOMPARE(h.records.size(), 1);
    QCOMPARE(acceptedIds.size(), 2);
    h.service.handleParsedMessage(makeAck(deviceA, stopId, QStringLiteral("success"),
                                          QStringLiteral("重复停止 ACK"), 38));
    QVERIFY(h.service.sessionForDevice(deviceA, &session));
    QCOMPARE(session.state, IrrigationCommandState::Succeeded);
    QCOMPARE(h.records.size(), 1);
    QCOMPARE(acceptedIds.size(), 2);
    QVERIFY(ignoredReasons.last().contains(QStringLiteral("重复 ACK")));
}

void TestIrrigation::controlServiceStopFailureRejectedAndCancel()
{
    ControlHarness h;
    QVERIFY2(h.ok, qPrintable(h.error));
    const QString device = QStringLiteral("PLANT_SIM_IRR_001");
    bringOnline(&h.devices, device);
    QString error;

    // 1) Start rejected by device -> Failed (ackResult rejected) + record.
    QVERIFY2(h.service.requestStart(device, 5, IrrigationMode::Manual, &error), qPrintable(error));
    IrrigationSession session;
    QVERIFY(h.service.sessionForDevice(device, &session));
    const QString rejectedId = session.startCommandId;
    h.service.handleParsedMessage(makeAck(device, rejectedId, QStringLiteral("rejected"),
                                          QStringLiteral("设备拒绝执行（模拟）"), 40));
    QVERIFY(h.service.sessionForDevice(device, &session));
    QCOMPARE(session.state, IrrigationCommandState::Failed);
    QCOMPARE(session.ackResult, QStringLiteral("rejected"));
    QCOMPARE(h.records.size(), 1);
    QCOMPARE(h.records.at(0).ackResult, QStringLiteral("rejected"));
    QVERIFY(h.records.at(0).result.contains(QStringLiteral("拒绝执行（仅模拟）")));
    QVERIFY(h.records.at(0).failureReason.contains(QStringLiteral("设备拒绝执行")));
    QCOMPARE(stateName(session.state), QStringLiteral("失败"));

    // 2) Start failed by device -> Failed (ackResult failed) + record.
    QVERIFY2(h.service.requestStart(device, 5, IrrigationMode::Manual, &error), qPrintable(error));
    QVERIFY(h.service.sessionForDevice(device, &session));
    h.service.handleParsedMessage(makeAck(device, session.startCommandId, QStringLiteral("failed"),
                                          QStringLiteral("模拟执行失败（故障注入）"), 41));
    QVERIFY(h.service.sessionForDevice(device, &session));
    QCOMPARE(session.state, IrrigationCommandState::Failed);
    QCOMPARE(session.ackResult, QStringLiteral("failed"));
    QCOMPARE(h.records.size(), 2);
    QVERIFY(h.records.at(1).result.contains(QStringLiteral("执行失败（仅模拟）")));
    QVERIFY(h.records.at(1).failureReason.contains(QStringLiteral("故障注入")));

    // 3) Stop failed: failure record persisted, irrigation resumes executing
    //    and later completes with a second success record.
    QVERIFY2(h.service.requestStart(device, 1, IrrigationMode::Manual, &error), qPrintable(error));
    QVERIFY(h.service.sessionForDevice(device, &session));
    const QString startId = session.startCommandId;
    h.service.handleParsedMessage(makeAck(device, startId, QStringLiteral("success"),
                                          QStringLiteral("已启动（仅模拟）"), 42));
    QVERIFY(h.service.sessionForDevice(device, &session));
    QCOMPARE(session.state, IrrigationCommandState::Executing);
    QVERIFY2(h.service.requestStop(device, IrrigationMode::Manual, &error), qPrintable(error));
    QVERIFY(h.service.sessionForDevice(device, &session));
    const QString stopId = session.activeCommandId;
    h.service.handleParsedMessage(makeAck(device, stopId, QStringLiteral("failed"),
                                          QStringLiteral("停止阀故障（模拟）"), 43));
    QVERIFY(h.service.sessionForDevice(device, &session));
    QCOMPARE(session.state, IrrigationCommandState::Executing);
    QVERIFY(session.activeAction == IrrigationAction::Start);
    QCOMPARE(session.activeCommandId, startId);
    QVERIFY(session.message.contains(QStringLiteral("模拟灌溉仍在执行")));
    QCOMPARE(h.records.size(), 3);
    QCOMPARE(h.records.at(2).commandId, stopId);
    QCOMPARE(h.records.at(2).ackResult, QStringLiteral("failed"));
    QVERIFY(h.records.at(2).triggerType.contains(QStringLiteral("停止")));
    QVERIFY(h.records.at(2).result.contains(QStringLiteral("停止失败（仅模拟）")));
    QVERIFY2(waitForState(&h.service, device, IrrigationCommandState::Succeeded, 3000),
             "irrigation must still complete after a failed stop");
    QCOMPARE(h.records.size(), 4);
    QCOMPARE(h.records.at(3).commandId, startId);
    QCOMPARE(h.records.at(3).ackResult, QStringLiteral("success"));

    // 4) Stop rejected: rejected stop record persisted, resumes executing.
    QVERIFY2(h.service.requestStart(device, 1, IrrigationMode::Manual, &error), qPrintable(error));
    QVERIFY(h.service.sessionForDevice(device, &session));
    const QString startId2 = session.startCommandId;
    h.service.handleParsedMessage(makeAck(device, startId2, QStringLiteral("success"),
                                          QStringLiteral("已启动（仅模拟）"), 44));
    QVERIFY2(h.service.requestStop(device, IrrigationMode::Manual, &error), qPrintable(error));
    QVERIFY(h.service.sessionForDevice(device, &session));
    const QString stopId2 = session.activeCommandId;
    h.service.handleParsedMessage(makeAck(device, stopId2, QStringLiteral("rejected"),
                                          QStringLiteral("拒绝停止（模拟）"), 45));
    QVERIFY(h.service.sessionForDevice(device, &session));
    QCOMPARE(session.state, IrrigationCommandState::Executing);
    QCOMPARE(session.activeCommandId, startId2);
    QCOMPARE(h.records.size(), 5);
    QCOMPARE(h.records.at(4).commandId, stopId2);
    QCOMPARE(h.records.at(4).ackResult, QStringLiteral("rejected"));
    QVERIFY(h.records.at(4).result.contains(QStringLiteral("停止被拒绝（仅模拟）")));
    QVERIFY2(waitForState(&h.service, device, IrrigationCommandState::Succeeded, 3000),
             "irrigation must still complete after a rejected stop");
    QCOMPARE(h.records.size(), 6);

    // 5) Stop publish failure while executing: failure record, resumes, cancel
    //    is refused while executing (only MQTT stop may end it).
    QVERIFY2(h.service.requestStart(device, 1, IrrigationMode::Manual, &error), qPrintable(error));
    QVERIFY(h.service.sessionForDevice(device, &session));
    const QString startId3 = session.startCommandId;
    h.service.handleParsedMessage(makeAck(device, startId3, QStringLiteral("success"),
                                          QStringLiteral("已启动（仅模拟）"), 46));
    h.publisher.connected = false;
    QVERIFY(!h.service.requestStop(device, IrrigationMode::Manual, &error));
    QVERIFY2(error.contains(QStringLiteral("未连接到 Broker")), qPrintable(error));
    QVERIFY(h.service.sessionForDevice(device, &session));
    QCOMPARE(session.state, IrrigationCommandState::Executing);
    QCOMPARE(session.activeAction, IrrigationAction::Start);
    QCOMPARE(h.records.size(), 7);
    QCOMPARE(h.records.at(6).ackResult, QStringLiteral("publish_failed"));
    QVERIFY(h.records.at(6).result.contains(QStringLiteral("停止命令发布失败（仅模拟")));
    QVERIFY2(h.service.cancelActive(device, QStringLiteral("尝试取消执行中命令"), &error) == false,
             "executing irrigation cannot be cancelled locally");
    QVERIFY2(error.contains(QStringLiteral("必须通过 MQTT 停止命令")), qPrintable(error));
    h.publisher.connected = true;
    QVERIFY2(waitForState(&h.service, device, IrrigationCommandState::Succeeded, 3000),
             "irrigation completes after stop publish failure");
    QCOMPARE(h.records.size(), 8);
}

void TestIrrigation::controlServiceRecordDatabaseFailure()
{
    ControlHarness h;
    QVERIFY2(h.ok, qPrintable(h.error));
    const QString device = QStringLiteral("PLANT_SIM_IRR_001");
    bringOnline(&h.devices, device);
    QStringList dbErrors;
    connect(&h.service, &IrrigationControlService::databaseError, this,
            [&dbErrors](const QString &message) { dbErrors.append(message); });
    QStringList logs;
    connect(&h.service, &IrrigationControlService::logMessage, this,
            [&logs](const QString &, const QString &text) { logs.append(text); });

    QString error;
    QVERIFY2(h.service.requestStart(device, 1, IrrigationMode::Manual, &error), qPrintable(error));
    IrrigationSession session;
    QVERIFY(h.service.sessionForDevice(device, &session));
    h.service.handleParsedMessage(makeAck(device, session.startCommandId,
                                          QStringLiteral("success"),
                                          QStringLiteral("已启动（仅模拟）"), 50));
    // Close the database while the simulated irrigation is executing.
    h.db.close();
    QVERIFY2(waitForState(&h.service, device, IrrigationCommandState::Succeeded, 3000),
             "session must still reach Succeeded in memory");
    QCOMPARE(h.records.size(), 1);
    QCOMPARE(h.persistResults.size(), 1);
    QVERIFY(!h.persistResults.at(0).first);
    QVERIFY2(h.persistResults.at(0).second.contains(QStringLiteral("数据库尚未打开")),
             qPrintable(h.persistResults.at(0).second));
    QVERIFY(!dbErrors.isEmpty());
    QVERIFY2(dbErrors.last().contains(QStringLiteral("灌溉记录写入数据库失败")),
             qPrintable(dbErrors.last()));
    QVERIFY(dbErrors.last().contains(QStringLiteral("数据库尚未打开")));
    bool sawLog = false;
    for (const QString &line : logs) {
        if (line.contains(QStringLiteral("灌溉记录写入数据库失败"))) {
            sawLog = true;
        }
    }
    QVERIFY(sawLog);
    // The UI still gets the in-memory record event for display, but nothing was
    // persisted to the database.
    QVector<IrrigationRecord> stored;
    QVERIFY(!h.repo.loadRecent(10, &stored, &error));
    QVERIFY2(error.contains(QStringLiteral("数据库尚未打开")), qPrintable(error));
}

void TestIrrigation::autoPolicyDefaultOffAndSafetyGating()
{
    // a) Default disabled: no automatic request even with low fresh soil moisture.
    {
        ControlHarness h;
        QVERIFY2(h.ok, qPrintable(h.error));
        const QString device = QStringLiteral("PLANT_SIM_IRR_001");
        const qint64 base = QDateTime::currentSecsSinceEpoch();
        qint64 now = base;
        AutoIrrigationPolicy policy(&h.service, &h.devices);
        policy.setEvaluationTimerEnabled(false);
        policy.setClock([&now]() { return now; });
        policy.setTargetDeviceId(device);
        qint64 seq = bringOnline(&h.devices, device, MqttSource::Simulation, now);
        h.devices.applyMessage(makeTelemetry(device, MqttSource::Simulation, seq++, now, true,
                                             20.0), now);
        QVERIFY(!policy.isEnabled());
        policy.evaluate(now);
        QVERIFY(policy.stateText().contains(QStringLiteral("已停用")));
        QVERIFY(policy.stateText().contains(QStringLiteral("默认关闭")));
        QVERIFY(h.publisher.published.isEmpty());
        QVERIFY(!h.service.sessionForDevice(device));
    }

    // b) Enabled: triggers once with mode=automatic and duration clamped by max.
    {
        ControlHarness h;
        QVERIFY2(h.ok, qPrintable(h.error));
        const QString device = QStringLiteral("PLANT_SIM_IRR_001");
        const qint64 base = QDateTime::currentSecsSinceEpoch();
        qint64 now = base;
        AutoIrrigationPolicy policy(&h.service, &h.devices);
        policy.setEvaluationTimerEnabled(false);
        policy.setClock([&now]() { return now; });
        policy.setTargetDeviceId(device);
        policy.setAutoDurationSec(10);
        policy.setMaxDurationSec(3); // clamps auto duration to 3 seconds
        QCOMPARE(policy.autoDurationSec(), 3);
        qint64 seq = bringOnline(&h.devices, device, MqttSource::Simulation, now);
        h.devices.applyMessage(makeTelemetry(device, MqttSource::Simulation, seq++, now, true,
                                             20.0), now);
        policy.setEnabled(true);
        QCOMPARE(h.publisher.published.size(), 1);
        CommandParseResult parsed;
        QVERIFY(h.parseLast(&parsed));
        QCOMPARE(parsed.command.action, QStringLiteral("start"));
        QCOMPARE(parsed.command.mode, QStringLiteral("automatic"));
        QCOMPARE(parsed.command.durationSeconds, 3);
        QVERIFY(policy.stateText().contains(QStringLiteral("已触发自动灌溉")));
        QVERIFY(!policy.isArmed());
        QVERIFY(!policy.isLockedOut());

        // Evaluation while waiting ACK does not issue a second command.
        policy.evaluate(now);
        QCOMPARE(h.publisher.published.size(), 1);
    }

    // c) Missing soil_moisture (even with very low air_humidity) never triggers.
    {
        ControlHarness h;
        QVERIFY2(h.ok, qPrintable(h.error));
        const QString device = QStringLiteral("PLANT_SIM_IRR_001");
        const qint64 base = QDateTime::currentSecsSinceEpoch();
        qint64 now = base;
        AutoIrrigationPolicy policy(&h.service, &h.devices);
        policy.setEvaluationTimerEnabled(false);
        policy.setClock([&now]() { return now; });
        policy.setTargetDeviceId(device);
        qint64 seq = bringOnline(&h.devices, device, MqttSource::Simulation, now);
        h.devices.applyMessage(makeTelemetry(device, MqttSource::Simulation, seq++, now, false,
                                             0.0, 5.0 /* air_humidity */, 10.0 /* temp */,
                                             100.0 /* light */), now);
        policy.setEnabled(true);
        QVERIFY(policy.stateText().contains(QStringLiteral("缺少 soil_moisture")));
        QVERIFY(h.publisher.published.isEmpty());
        QVERIFY(!h.service.sessionForDevice(device));
    }

    // d) Stale soil_moisture is rejected; a reading at the age limit is fresh.
    {
        ControlHarness h;
        QVERIFY2(h.ok, qPrintable(h.error));
        const QString device = QStringLiteral("PLANT_SIM_IRR_001");
        const qint64 base = QDateTime::currentSecsSinceEpoch();
        qint64 now = base;
        AutoIrrigationPolicy policy(&h.service, &h.devices);
        policy.setEvaluationTimerEnabled(false);
        policy.setClock([&now]() { return now; });
        policy.setTargetDeviceId(device);
        policy.setSoilMaxAgeSec(15);
        qint64 seq = bringOnline(&h.devices, device, MqttSource::Simulation, base);
        h.devices.applyMessage(makeTelemetry(device, MqttSource::Simulation, seq++, base, true,
                                             20.0), base);
        now = base + 16; // age 16 > 15 -> stale, must not trigger
        policy.setEnabled(true);
        QVERIFY2(policy.stateText().contains(QStringLiteral("已过期")),
                 qPrintable(policy.stateText()));
        QVERIFY(h.publisher.published.isEmpty());
        QVERIFY(!h.service.sessionForDevice(device));

        // Age exactly equal to the limit is still accepted and triggers once.
        const QString device2 = QStringLiteral("PLANT_SIM_IRR_002");
        qint64 seq2 = bringOnline(&h.devices, device2, MqttSource::Simulation, base);
        h.devices.applyMessage(makeTelemetry(device2, MqttSource::Simulation, seq2++, base, true,
                                             20.0), base);
        policy.setTargetDeviceId(device2);
        now = base + 15; // age 15 <= 15 -> fresh -> triggers
        policy.evaluate(now);
        QVERIFY2(policy.stateText().contains(QStringLiteral("已触发自动灌溉")),
                 qPrintable(policy.stateText()));
        QCOMPARE(h.publisher.published.size(), 1);
    }

    // e) Hardware source is never auto-irrigated even if a soil value is present.
    {
        ControlHarness h;
        QVERIFY2(h.ok, qPrintable(h.error));
        const QString hardware = QStringLiteral("PLANT_HW_001");
        const qint64 base = QDateTime::currentSecsSinceEpoch();
        qint64 now = base;
        AutoIrrigationPolicy policy(&h.service, &h.devices);
        policy.setEvaluationTimerEnabled(false);
        policy.setClock([&now]() { return now; });
        policy.setTargetDeviceId(hardware);
        qint64 seq = bringOnline(&h.devices, hardware, MqttSource::Hardware, now);
        // DeviceStatusManager accepts this constructed message; the policy's
        // source gate must still refuse hardware devices.
        h.devices.applyMessage(makeTelemetry(hardware, MqttSource::Hardware, seq++, now, true,
                                             10.0), now);
        policy.setEnabled(true);
        QVERIFY2(policy.stateText().contains(QStringLiteral("仅允许模拟设备")),
                 qPrintable(policy.stateText()));
        QVERIFY2(policy.stateText().contains(QStringLiteral("hardware")),
                 qPrintable(policy.stateText()));
        QVERIFY(h.publisher.published.isEmpty());
    }

    // f) Offline device and above-limit soil moisture never trigger.
    {
        ControlHarness h;
        QVERIFY2(h.ok, qPrintable(h.error));
        const QString device = QStringLiteral("PLANT_SIM_IRR_001");
        const qint64 base = QDateTime::currentSecsSinceEpoch();
        qint64 now = base;
        AutoIrrigationPolicy policy(&h.service, &h.devices);
        policy.setEvaluationTimerEnabled(false);
        policy.setClock([&now]() { return now; });
        policy.setTargetDeviceId(device);
        qint64 seq = bringOnline(&h.devices, device, MqttSource::Simulation, now);
        h.devices.applyMessage(makeTelemetry(device, MqttSource::Simulation, seq++, now, true,
                                             50.0), now);
        policy.setEnabled(true);
        QVERIFY2(policy.stateText().contains(QStringLiteral("高于下限")),
                 qPrintable(policy.stateText()));
        QVERIFY(h.publisher.published.isEmpty());
        // Reaches upper limit -> still no trigger (re-arms).
        h.devices.applyMessage(makeTelemetry(device, MqttSource::Simulation, seq++, now, true,
                                             75.0), now);
        policy.evaluate(now);
        QVERIFY2(policy.stateText().contains(QStringLiteral("已达到上限")),
                 qPrintable(policy.stateText()));
        QVERIFY(policy.isArmed());
        // Offline with low soil -> no trigger.
        h.devices.applyMessage(makeTelemetry(device, MqttSource::Simulation, seq++, now, true,
                                             20.0), now);
        h.devices.applyMessage(makeStatus(device, MqttSource::Simulation, false, seq++, now), now);
        policy.evaluate(now);
        QVERIFY2(policy.stateText().contains(QStringLiteral("设备离线")),
                 qPrintable(policy.stateText()));
        QVERIFY(h.publisher.published.isEmpty());
    }
}

void TestIrrigation::autoPolicyHysteresisMaxDurationStopAndLockout()
{
    QString error;
    ControlHarness h;
    QVERIFY2(h.ok, qPrintable(h.error));
    const QString device = QStringLiteral("PLANT_SIM_IRR_001");
    const qint64 base = QDateTime::currentSecsSinceEpoch();
    qint64 now = base;
    AutoIrrigationPolicy policy(&h.service, &h.devices);
    policy.setEvaluationTimerEnabled(false);
    policy.setClock([&now]() { return now; });
    policy.setTargetDeviceId(device);
    policy.setAutoDurationSec(10);
    policy.setMaxDurationSec(3);
    policy.setCooldownSec(0);
    policy.setSoilMaxAgeSec(60);
    qint64 seq = bringOnline(&h.devices, device, MqttSource::Simulation, now);
    h.devices.applyMessage(makeTelemetry(device, MqttSource::Simulation, seq++, now, true,
                                         20.0), now);

    // First automatic trigger: clamped to max 3 seconds, mode automatic.
    policy.setEnabled(true);
    QCOMPARE(h.publisher.published.size(), 1);
    CommandParseResult parsed;
    QVERIFY(h.parseLast(&parsed));
    QCOMPARE(parsed.command.action, QStringLiteral("start"));
    QCOMPARE(parsed.command.mode, QStringLiteral("automatic"));
    QCOMPARE(parsed.command.durationSeconds, 3);
    IrrigationSession session;
    QVERIFY(h.service.sessionForDevice(device, &session));
    const QString startId1 = session.startCommandId;
    h.service.handleParsedMessage(makeAck(device, startId1, QStringLiteral("success"),
                                          QStringLiteral("已启动（仅模拟）"), 60));
    QVERIFY(h.service.sessionForDevice(device, &session));
    QCOMPARE(session.state, IrrigationCommandState::Executing);
    policy.evaluate(now);
    QVERIFY(policy.stateText().contains(QStringLiteral("自动灌溉执行中")));
    QCOMPARE(h.publisher.published.size(), 1);

    // Reaching the upper threshold while executing triggers an automatic stop
    // command (same MQTT command + ACK flow).
    h.devices.applyMessage(makeTelemetry(device, MqttSource::Simulation, seq++, now, true,
                                         75.0), now);
    policy.evaluate(now);
    QCOMPARE(h.publisher.published.size(), 2);
    QVERIFY(h.parseLast(&parsed));
    QCOMPARE(parsed.command.action, QStringLiteral("stop"));
    QCOMPARE(parsed.command.mode, QStringLiteral("automatic"));
    QVERIFY(h.service.sessionForDevice(device, &session));
    QCOMPARE(session.state, IrrigationCommandState::WaitingAck);
    QVERIFY(session.activeAction == IrrigationAction::Stop);
    const QString stopId1 = session.activeCommandId;
    h.service.handleParsedMessage(makeAck(device, stopId1, QStringLiteral("success"),
                                          QStringLiteral("已停止（仅模拟）"), 61));
    QVERIFY(h.service.sessionForDevice(device, &session));
    QCOMPARE(session.state, IrrigationCommandState::Succeeded);
    QCOMPARE(h.publisher.published.size(), 2); // ACK does not cause another command
    // The stop was triggered because soil_moisture reached the upper limit;
    // that reading re-arms the hysteresis policy immediately.
    QVERIFY(policy.isArmed());
    QVERIFY(!policy.isLockedOut());
    QVERIFY(h.records.last().mode == QStringLiteral("automatic"));
    QCOMPARE(h.records.last().ackResult, QStringLiteral("success"));

    // Drop below the lower threshold again -> armed + no cooldown -> triggers.
    h.devices.applyMessage(makeTelemetry(device, MqttSource::Simulation, seq++, now, true,
                                         20.0), now);
    policy.evaluate(now);
    QCOMPARE(h.publisher.published.size(), 3);
    QVERIFY(h.parseLast(&parsed));
    QCOMPARE(parsed.command.action, QStringLiteral("start"));
    QCOMPARE(parsed.command.mode, QStringLiteral("automatic"));
    QCOMPARE(parsed.command.durationSeconds, 3); // clamped to maxDurationSec
    QVERIFY(h.service.sessionForDevice(device, &session));
    const QString startId2 = session.startCommandId;

    // Execution failure -> lockout; no automatic repeat even with fresh low
    // soil data and a later clock, until the user disables and re-enables.
    h.service.handleParsedMessage(makeAck(device, startId2, QStringLiteral("failed"),
                                          QStringLiteral("模拟执行失败（故障注入）"), 62));
    QVERIFY(h.service.sessionForDevice(device, &session));
    QCOMPARE(session.state, IrrigationCommandState::Failed);
    QVERIFY(policy.isLockedOut());
    QVERIFY(!policy.isArmed());
    QVERIFY2(policy.stateText().contains(QStringLiteral("已锁定")),
             qPrintable(policy.stateText()));
    QCOMPARE(h.publisher.published.size(), 3);
    now += 100;
    h.devices.applyMessage(makeTelemetry(device, MqttSource::Simulation, seq++, now, true,
                                         20.0), now);
    policy.evaluate(now);
    QVERIFY(policy.isLockedOut());
    QCOMPARE(h.publisher.published.size(), 3);
    QVERIFY2(policy.stateText().contains(QStringLiteral("已停止自动重复下发")),
             qPrintable(policy.stateText()));

    // User re-enables -> lockout cleared and a new automatic command is issued.
    policy.setEnabled(false);
    QVERIFY2(policy.stateText().contains(QStringLiteral("已停用")),
             qPrintable(policy.stateText()));
    QCOMPARE(h.publisher.published.size(), 3);
    policy.setEnabled(true);
    QVERIFY(!policy.isLockedOut());
    QCOMPARE(h.publisher.published.size(), 4);
    QVERIFY(h.parseLast(&parsed));
    QCOMPARE(parsed.command.mode, QStringLiteral("automatic"));
    QVERIFY(h.service.sessionForDevice(device, &session));
    const QString startId3 = session.startCommandId;

    // Disabling automatic irrigation is always possible and prevents further
    // triggers even while a command is waiting ACK.
    policy.setEnabled(false);
    QVERIFY(!policy.isEnabled());
    QVERIFY2(policy.stateText().contains(QStringLiteral("已停用")),
             qPrintable(policy.stateText()));
    h.service.handleParsedMessage(makeAck(device, startId3, QStringLiteral("success"),
                                          QStringLiteral("已启动（仅模拟）"), 63));
    QVERIFY(h.service.sessionForDevice(device, &session));
    // Manual ACK processing still completes the session even with policy off.
    QCOMPARE(session.state, IrrigationCommandState::Executing);
    QVERIFY2(h.service.requestStop(device, IrrigationMode::Manual, &error), qPrintable(error));
    QVERIFY(h.service.sessionForDevice(device, &session));
    h.service.handleParsedMessage(makeAck(device, session.activeCommandId,
                                          QStringLiteral("success"),
                                          QStringLiteral("已停止（仅模拟）"), 64));
    QVERIFY(h.service.sessionForDevice(device, &session));
    QCOMPARE(session.state, IrrigationCommandState::Succeeded);
}

void TestIrrigation::autoPolicyHysteresisAfterNaturalCompletion()
{
    ControlHarness h;
    QVERIFY2(h.ok, qPrintable(h.error));
    const QString device = QStringLiteral("PLANT_SIM_IRR_001");
    const qint64 base = QDateTime::currentSecsSinceEpoch();
    qint64 now = base;
    AutoIrrigationPolicy policy(&h.service, &h.devices);
    policy.setEvaluationTimerEnabled(false);
    policy.setClock([&now]() { return now; });
    policy.setTargetDeviceId(device);
    policy.setAutoDurationSec(1);
    policy.setMaxDurationSec(30);
    policy.setCooldownSec(0);
    policy.setSoilMaxAgeSec(60);
    qint64 seq = bringOnline(&h.devices, device, MqttSource::Simulation, now);
    h.devices.applyMessage(makeTelemetry(device, MqttSource::Simulation, seq++, now, true,
                                         20.0), now);

    policy.setEnabled(true);
    QCOMPARE(h.publisher.published.size(), 1);
    IrrigationSession session;
    QVERIFY(h.service.sessionForDevice(device, &session));
    const QString firstId = session.startCommandId;
    h.service.handleParsedMessage(makeAck(device, firstId, QStringLiteral("success"),
                                          QStringLiteral("已启动（仅模拟）"), 80));
    QVERIFY2(waitForState(&h.service, device, IrrigationCommandState::Succeeded, 3000),
             "1 second automatic irrigation must complete");

    // Soil remained below the upper limit during/after the cycle: the policy
    // is disarmed and a new low reading must NOT immediately retrigger.
    QVERIFY(!policy.isArmed());
    QVERIFY(!policy.isLockedOut());
    h.devices.applyMessage(makeTelemetry(device, MqttSource::Simulation, seq++, now, true,
                                         18.0), now);
    policy.evaluate(now);
    QVERIFY2(policy.stateText().contains(QStringLiteral("迟滞控制")),
             qPrintable(policy.stateText()));
    QCOMPARE(h.publisher.published.size(), 1);

    // A fresh reading at/above the upper limit re-arms; then a low reading
    // triggers the next automatic irrigation.
    h.devices.applyMessage(makeTelemetry(device, MqttSource::Simulation, seq++, now, true,
                                         72.0), now);
    policy.evaluate(now);
    QVERIFY(policy.isArmed());
    QVERIFY2(policy.stateText().contains(QStringLiteral("已达到上限")),
             qPrintable(policy.stateText()));
    QCOMPARE(h.publisher.published.size(), 1);
    h.devices.applyMessage(makeTelemetry(device, MqttSource::Simulation, seq++, now, true,
                                         19.0), now);
    policy.evaluate(now);
    QCOMPARE(h.publisher.published.size(), 2);
    CommandParseResult parsed;
    QVERIFY(h.parseLast(&parsed));
    QCOMPARE(parsed.command.mode, QStringLiteral("automatic"));
    QCOMPARE(parsed.command.action, QStringLiteral("start"));
}

void TestIrrigation::autoPolicyCooldown()
{
    ControlHarness h;
    QVERIFY2(h.ok, qPrintable(h.error));
    const QString device = QStringLiteral("PLANT_SIM_IRR_001");
    const qint64 base = QDateTime::currentSecsSinceEpoch();
    qint64 now = base;
    AutoIrrigationPolicy policy(&h.service, &h.devices);
    policy.setEvaluationTimerEnabled(false);
    policy.setClock([&now]() { return now; });
    policy.setTargetDeviceId(device);
    policy.setAutoDurationSec(1);
    policy.setMaxDurationSec(30);
    policy.setCooldownSec(5);
    policy.setSoilMaxAgeSec(60);
    qint64 seq = bringOnline(&h.devices, device, MqttSource::Simulation, now);
    h.devices.applyMessage(makeTelemetry(device, MqttSource::Simulation, seq++, now, true,
                                         20.0), now);

    policy.setEnabled(true);
    QCOMPARE(h.publisher.published.size(), 1);
    IrrigationSession session;
    QVERIFY(h.service.sessionForDevice(device, &session));
    const QString startId = session.startCommandId;
    h.service.handleParsedMessage(makeAck(device, startId, QStringLiteral("success"),
                                          QStringLiteral("已启动（仅模拟）"), 70));
    QVERIFY(h.service.sessionForDevice(device, &session));
    QCOMPARE(session.state, IrrigationCommandState::Executing);
    // Natural completion after 1 second -> cooldown until base + 5.
    QVERIFY2(waitForState(&h.service, device, IrrigationCommandState::Succeeded, 3000),
             "1 second automatic irrigation must complete");
    QVERIFY(policy.cooldownUntilSec() >= base + 5);
    QVERIFY(!policy.isArmed());

    // Re-arm with high soil, then drop below lower while cooldown is active.
    h.devices.applyMessage(makeTelemetry(device, MqttSource::Simulation, seq++, now, true,
                                         75.0), now);
    policy.evaluate(now);
    QVERIFY(policy.isArmed());
    h.devices.applyMessage(makeTelemetry(device, MqttSource::Simulation, seq++, now, true,
                                         20.0), now);
    policy.evaluate(now);
    QVERIFY2(policy.stateText().contains(QStringLiteral("冷却中")),
             qPrintable(policy.stateText()));
    QCOMPARE(h.publisher.published.size(), 1); // blocked by cooldown

    // After cooldown expires the fresh low reading triggers again.
    now = policy.cooldownUntilSec();
    policy.evaluate(now);
    QCOMPARE(h.publisher.published.size(), 2);
    CommandParseResult parsed;
    QVERIFY(h.parseLast(&parsed));
    QCOMPARE(parsed.command.mode, QStringLiteral("automatic"));
    QCOMPARE(parsed.command.action, QStringLiteral("start"));
}

void TestIrrigation::autoPolicyTimeoutLockout()
{
    ControlHarness h;
    QVERIFY2(h.ok, qPrintable(h.error));
    const QString device = QStringLiteral("PLANT_SIM_IRR_001");
    const qint64 base = QDateTime::currentSecsSinceEpoch();
    qint64 now = base;
    h.service.setAckTimeoutMs(120);
    AutoIrrigationPolicy policy(&h.service, &h.devices);
    policy.setEvaluationTimerEnabled(false);
    policy.setClock([&now]() { return now; });
    policy.setTargetDeviceId(device);
    policy.setAutoDurationSec(3);
    policy.setMaxDurationSec(30);
    policy.setCooldownSec(0);
    policy.setSoilMaxAgeSec(60);
    qint64 seq = bringOnline(&h.devices, device, MqttSource::Simulation, now);
    h.devices.applyMessage(makeTelemetry(device, MqttSource::Simulation, seq++, now, true,
                                         20.0), now);

    policy.setEnabled(true);
    QCOMPARE(h.publisher.published.size(), 1);
    IrrigationSession session;
    QVERIFY(h.service.sessionForDevice(device, &session));
    QCOMPARE(session.state, IrrigationCommandState::WaitingAck);
    QCOMPARE(session.mode, IrrigationMode::Automatic);

    // No ACK -> timeout; the policy must lock out and stop automatic re-issue.
    QVERIFY2(waitForState(&h.service, device, IrrigationCommandState::TimedOut, 2000),
             "automatic command must time out without ACK");
    QVERIFY(policy.isLockedOut());
    QVERIFY(!policy.isArmed());
    QVERIFY2(policy.stateText().contains(QStringLiteral("已锁定")),
             qPrintable(policy.stateText()));
    QCOMPARE(h.records.size(), 1);
    QCOMPARE(h.records.at(0).ackResult, QStringLiteral("timeout"));
    QVERIFY(h.records.at(0).mode == QStringLiteral("automatic"));
    QVERIFY(h.records.at(0).result.contains(QStringLiteral("ACK 超时（仅模拟")));

    now += 200;
    h.devices.applyMessage(makeTelemetry(device, MqttSource::Simulation, seq++, now, true,
                                         20.0), now);
    policy.evaluate(now);
    QVERIFY(policy.isLockedOut());
    QCOMPARE(h.publisher.published.size(), 1);
    QVERIFY2(policy.stateText().contains(QStringLiteral("已停止自动重复下发")),
             qPrintable(policy.stateText()));

    // Only an explicit user disable + re-enable clears the timeout lockout.
    policy.setEnabled(false);
    QCOMPARE(h.publisher.published.size(), 1);
    policy.setEnabled(true);
    QVERIFY(!policy.isLockedOut());
    QCOMPARE(h.publisher.published.size(), 2);
    CommandParseResult parsed;
    QVERIFY(h.parseLast(&parsed));
    QCOMPARE(parsed.command.mode, QStringLiteral("automatic"));
    QCOMPARE(parsed.command.action, QStringLiteral("start"));
}


void TestIrrigation::autoPolicyBrokerDisconnectedWaits()
{
    ControlHarness h;
    QVERIFY2(h.ok, qPrintable(h.error));
    const QString device = QStringLiteral("PLANT_SIM_IRR_001");
    const qint64 base = QDateTime::currentSecsSinceEpoch();
    qint64 now = base;
    AutoIrrigationPolicy policy(&h.service, &h.devices);
    policy.setEvaluationTimerEnabled(false);
    policy.setClock([&now]() { return now; });
    policy.setTargetDeviceId(device);
    policy.setAutoDurationSec(3);
    policy.setCooldownSec(0);
    policy.setSoilMaxAgeSec(60);
    qint64 seq = bringOnline(&h.devices, device, MqttSource::Simulation, now);
    h.devices.applyMessage(makeTelemetry(device, MqttSource::Simulation, seq++, now, true,
                                         20.0), now);

    // MQTT disconnected: automatic policy must wait and not publish anything.
    policy.setBrokerConnected(false);
    policy.setEnabled(true);
    QVERIFY2(policy.stateText().contains(QStringLiteral("MQTT 未连接")),
             qPrintable(policy.stateText()));
    QVERIFY(h.publisher.published.isEmpty());
    QVERIFY(!h.service.sessionForDevice(device));

    // Reconnect: evaluation runs again and triggers normally.
    policy.setBrokerConnected(true);
    QCOMPARE(h.publisher.published.size(), 1);
    CommandParseResult parsed;
    QVERIFY(h.parseLast(&parsed));
    QCOMPARE(parsed.command.mode, QStringLiteral("automatic"));
    IrrigationSession session;
    QVERIFY(h.service.sessionForDevice(device, &session));
    QCOMPARE(session.state, IrrigationCommandState::WaitingAck);
    h.service.handleParsedMessage(makeAck(device, session.startCommandId,
                                          QStringLiteral("success"),
                                          QStringLiteral("已启动（仅模拟）"), 91));
    QVERIFY(h.service.sessionForDevice(device, &session));
    QCOMPARE(session.state, IrrigationCommandState::Executing);

    // Disconnect while executing: automatic stop is paused (not published and
    // does not create a failed publish record).
    policy.setBrokerConnected(false);
    now += 1;
    h.devices.applyMessage(makeTelemetry(device, MqttSource::Simulation, seq++, now, true,
                                         75.0), now);
    policy.evaluate(now);
    QVERIFY2(policy.stateText().contains(QStringLiteral("MQTT 未连接")),
             qPrintable(policy.stateText()));
    QVERIFY2(policy.stateText().contains(QStringLiteral("自动灌溉执行中")),
             qPrintable(policy.stateText()));
    QCOMPARE(h.publisher.published.size(), 1);
    QVERIFY(h.service.sessionForDevice(device, &session));
    QCOMPARE(session.state, IrrigationCommandState::Executing);
    QCOMPARE(h.records.size(), 0);

    // Reconnect: the automatic stop command is now issued through MQTT.
    policy.setBrokerConnected(true);
    QCOMPARE(h.publisher.published.size(), 2);
    QVERIFY(h.parseLast(&parsed));
    QCOMPARE(parsed.command.action, QStringLiteral("stop"));
    QCOMPARE(parsed.command.mode, QStringLiteral("automatic"));
    QVERIFY(h.service.sessionForDevice(device, &session));
    QCOMPARE(session.state, IrrigationCommandState::WaitingAck);
    QVERIFY(session.activeAction == IrrigationAction::Stop);
}

void TestIrrigation::waterShortageAlarmTriggerRecoverAndHysteresis()
{
    ControlHarness h;
    QVERIFY2(h.ok, qPrintable(h.error));
    const QString device = QStringLiteral("PLANT_SIM_IRR_001");
    const qint64 base = QDateTime::currentSecsSinceEpoch();
    qint64 now = base;
    WaterShortageAlarmMonitor monitor(&h.devices);
    monitor.setEvaluationTimerEnabled(false);
    monitor.setClock([&now]() { return now; });
    monitor.setTargetDeviceId(device);
    monitor.setThresholds(CareThresholds::defaults()); // soil 25 / 70
    monitor.setSoilMaxAgeSec(15);
    monitor.setBrokerConnected(true);
    QVector<AlarmRecord> records;
    connect(&monitor, &WaterShortageAlarmMonitor::alarmRecordCreated, this,
            [&records](const AlarmRecord &record) { records.append(record); });
    QStringList logs;
    connect(&monitor, &WaterShortageAlarmMonitor::logMessage, this,
            [&logs](const QString &, const QString &text) { logs.append(text); });
    QVERIFY(!monitor.isAlarmActive());

    qint64 seq = bringOnline(&h.devices, device, MqttSource::Simulation, now);
    // Normal soil moisture -> no alarm.
    h.devices.applyMessage(makeTelemetry(device, MqttSource::Simulation, seq++, now, true,
                                         32.5), now);
    monitor.evaluate(now);
    QVERIFY(!monitor.isAlarmActive());
    QVERIFY2(monitor.statusText().startsWith(QStringLiteral("正常")),
             qPrintable(monitor.statusText()));
    QVERIFY(records.isEmpty());

    // Below lower threshold -> trigger once (warning, simulation source).
    h.devices.applyMessage(makeTelemetry(device, MqttSource::Simulation, seq++, now, true,
                                         20.0), now);
    monitor.evaluate(now);
    QVERIFY(monitor.isAlarmActive());
    QCOMPARE(monitor.activeAlarmDeviceId(), device);
    QCOMPARE(records.size(), 1);
    const AlarmRecord triggered = records.at(0);
    QVERIFY2(validateAlarmRecord(triggered).isEmpty(),
             qPrintable(validateAlarmRecord(triggered)));
    QCOMPARE(triggered.deviceId, device);
    QCOMPARE(triggered.alarmType, QStringLiteral("water_shortage"));
    QCOMPARE(triggered.event, QStringLiteral("triggered"));
    QCOMPARE(triggered.level, QStringLiteral("warning"));
    QCOMPARE(triggered.source, QStringLiteral("simulation"));
    QVERIFY(triggered.hasSoilMoisture);
    QCOMPARE(triggered.soilMoisture, 20.0);
    QVERIFY(triggered.hasThreshold);
    QCOMPARE(triggered.threshold, 25.0);
    QVERIFY(triggered.message.contains(QStringLiteral("缺水告警")));
    QVERIFY(triggered.message.contains(QStringLiteral("低于下限")));
    QVERIFY(triggered.message.contains(QStringLiteral("模拟")));
    QVERIFY(!triggered.timestamp.isEmpty());
    QVERIFY(!triggered.createdAt.isEmpty());
    QVERIFY2(monitor.statusText().contains(QStringLiteral("缺水告警")),
             qPrintable(monitor.statusText()));
    QVERIFY(logs.last().contains(QStringLiteral("缺水告警")));

    // Re-evaluating the same low reading must not duplicate the alarm.
    monitor.evaluate(now);
    monitor.evaluate(now);
    QCOMPARE(records.size(), 1);
    QVERIFY(monitor.isAlarmActive());

    // Between lower and upper threshold: alarm stays active (hysteresis).
    now += 1;
    h.devices.applyMessage(makeTelemetry(device, MqttSource::Simulation, seq++, now, true,
                                         50.0), now);
    monitor.evaluate(now);
    QVERIFY(monitor.isAlarmActive());
    QCOMPARE(records.size(), 1);
    QVERIFY(monitor.statusText().contains(QStringLiteral("待恢复至上限")));

    // At/above upper threshold -> recovery record and inactive state.
    now += 1;
    h.devices.applyMessage(makeTelemetry(device, MqttSource::Simulation, seq++, now, true,
                                         70.0), now);
    monitor.evaluate(now);
    QVERIFY(!monitor.isAlarmActive());
    QCOMPARE(records.size(), 2);
    const AlarmRecord recovered = records.at(1);
    QVERIFY2(validateAlarmRecord(recovered).isEmpty(),
             qPrintable(validateAlarmRecord(recovered)));
    QCOMPARE(recovered.event, QStringLiteral("recovered"));
    QCOMPARE(recovered.level, QStringLiteral("info"));
    QCOMPARE(recovered.source, QStringLiteral("simulation"));
    QCOMPARE(recovered.soilMoisture, 70.0);
    QCOMPARE(recovered.threshold, 70.0);
    QVERIFY(recovered.message.contains(QStringLiteral("缺水告警恢复")));
    QVERIFY(recovered.message.contains(QStringLiteral("模拟")));
    QVERIFY2(monitor.statusText().startsWith(QStringLiteral("正常")),
             qPrintable(monitor.statusText()));
    monitor.evaluate(now);
    QCOMPARE(records.size(), 2);

    // Below lower threshold again -> second trigger (no permanent latch).
    now += 1;
    h.devices.applyMessage(makeTelemetry(device, MqttSource::Simulation, seq++, now, true,
                                         19.5), now);
    monitor.evaluate(now);
    QVERIFY(monitor.isAlarmActive());
    QCOMPARE(records.size(), 3);
    QCOMPARE(records.at(2).event, QStringLiteral("triggered"));
    QCOMPARE(records.at(2).soilMoisture, 19.5);
}

void TestIrrigation::waterShortageAlarmSafetyGating()
{
    // a) Missing / stale / offline never trigger and never falsely clear an
    //    active alarm; air_humidity / temperature / light are never used.
    {
        ControlHarness h;
        QVERIFY2(h.ok, qPrintable(h.error));
        const QString device = QStringLiteral("PLANT_SIM_IRR_001");
        const qint64 base = QDateTime::currentSecsSinceEpoch();
        qint64 now = base;
        WaterShortageAlarmMonitor monitor(&h.devices);
        monitor.setEvaluationTimerEnabled(false);
        monitor.setClock([&now]() { return now; });
        monitor.setTargetDeviceId(device);
        monitor.setSoilMaxAgeSec(15);
        monitor.setBrokerConnected(true);
        QVector<AlarmRecord> records;
        connect(&monitor, &WaterShortageAlarmMonitor::alarmRecordCreated, this,
                [&records](const AlarmRecord &record) { records.append(record); });
        qint64 seq = bringOnline(&h.devices, device, MqttSource::Simulation, now);

        // Missing soil_moisture even with very low air_humidity and high/low
        // temperature/light -> never triggers.
        h.devices.applyMessage(makeTelemetry(device, MqttSource::Simulation, seq++, now, false,
                                             0.0, 5.0 /* air_humidity */, 8.0 /* temp */,
                                             50.0 /* light */), now);
        monitor.evaluate(now);
        QVERIFY(!monitor.isAlarmActive());
        QVERIFY2(monitor.statusText().contains(QStringLiteral("缺少 soil_moisture")),
                 qPrintable(monitor.statusText()));
        QVERIFY(records.isEmpty());

        // Stale soil_moisture (16s > max age 15) -> no trigger; 15s boundary is fresh.
        h.devices.applyMessage(makeTelemetry(device, MqttSource::Simulation, seq++, base, true,
                                             20.0), base);
        now = base + 16;
        monitor.evaluate(now);
        QVERIFY(!monitor.isAlarmActive());
        QVERIFY2(monitor.statusText().contains(QStringLiteral("已过期")),
                 qPrintable(monitor.statusText()));
        QVERIFY(records.isEmpty());
        now = base + 15;
        monitor.evaluate(now);
        QVERIFY(monitor.isAlarmActive());
        QCOMPARE(records.size(), 1);
        QCOMPARE(records.at(0).event, QStringLiteral("triggered"));

        // Active alarm is kept (not cleared, no recovery record) when data is
        // missing, stale or the device goes offline.
        now = base + 16;
        h.devices.applyMessage(makeTelemetry(device, MqttSource::Simulation, seq++, base + 16,
                                             false, 0.0), base + 16);
        monitor.evaluate(now);
        QVERIFY(monitor.isAlarmActive());
        QVERIFY2(monitor.statusText().contains(QStringLiteral("告警保持")),
                 qPrintable(monitor.statusText()));
        QVERIFY(monitor.statusText().contains(QStringLiteral("缺少 soil_moisture")));
        QCOMPARE(records.size(), 1);

        // Fresh low soil arrives again, then goes stale beyond max age.
        h.devices.applyMessage(makeTelemetry(device, MqttSource::Simulation, seq++, base + 20,
                                             true, 20.0), base + 20);
        now = base + 40;
        monitor.evaluate(now); // latest soil reading is 20s old (> 15s)
        QVERIFY(monitor.isAlarmActive());
        QVERIFY(monitor.statusText().contains(QStringLiteral("告警保持")));
        QVERIFY2(monitor.statusText().contains(QStringLiteral("已过期")),
                 qPrintable(monitor.statusText()));
        QCOMPARE(records.size(), 1);

        h.devices.applyMessage(makeStatus(device, MqttSource::Simulation, false, seq++,
                                          base + 40), base + 40);
        monitor.evaluate(now);
        QVERIFY(monitor.isAlarmActive());
        QVERIFY(monitor.statusText().contains(QStringLiteral("告警保持")));
        QVERIFY(monitor.statusText().contains(QStringLiteral("设备离线")));
        QCOMPARE(records.size(), 1);
        QCOMPARE(records.at(0).event, QStringLiteral("triggered"));
    }

    // b) Hardware devices and MQTT-disconnected state never trigger.
    {
        ControlHarness h;
        QVERIFY2(h.ok, qPrintable(h.error));
        const QString hardware = QStringLiteral("PLANT_HW_001");
        const qint64 now = QDateTime::currentSecsSinceEpoch();
        WaterShortageAlarmMonitor monitor(&h.devices);
        monitor.setEvaluationTimerEnabled(false);
        monitor.setTargetDeviceId(hardware);
        QVector<AlarmRecord> records;
        connect(&monitor, &WaterShortageAlarmMonitor::alarmRecordCreated, this,
                [&records](const AlarmRecord &record) { records.append(record); });
        qint64 seq = bringOnline(&h.devices, hardware, MqttSource::Hardware, now);
        h.devices.applyMessage(makeTelemetry(hardware, MqttSource::Hardware, seq++, now, true,
                                             5.0), now);
        monitor.evaluate(now);
        QVERIFY(!monitor.isAlarmActive());
        QVERIFY2(monitor.statusText().contains(QStringLiteral("仅模拟设备")),
                 qPrintable(monitor.statusText()));
        QVERIFY(records.isEmpty());

        // MQTT disconnected: no evaluation / trigger even with fresh low data.
        const QString device = QStringLiteral("PLANT_SIM_IRR_001");
        qint64 simSeq = bringOnline(&h.devices, device, MqttSource::Simulation, now);
        h.devices.applyMessage(makeTelemetry(device, MqttSource::Simulation, simSeq++, now, true,
                                             20.0), now);
        monitor.setBrokerConnected(false);
        monitor.setTargetDeviceId(device);
        monitor.evaluate(now);
        QVERIFY(!monitor.isAlarmActive());
        QVERIFY2(monitor.statusText().contains(QStringLiteral("MQTT 未连接")),
                 qPrintable(monitor.statusText()));
        QVERIFY(records.isEmpty());
        monitor.setBrokerConnected(true);
        QVERIFY(monitor.isAlarmActive());
        QCOMPARE(records.size(), 1);
    }

    // c) Threshold updates re-evaluate: raising the lower threshold triggers,
    //    lowering the upper threshold recovers, using only soil thresholds.
    {
        ControlHarness h;
        QVERIFY2(h.ok, qPrintable(h.error));
        const QString device = QStringLiteral("PLANT_SIM_IRR_001");
        const qint64 now = QDateTime::currentSecsSinceEpoch();
        WaterShortageAlarmMonitor monitor(&h.devices);
        monitor.setEvaluationTimerEnabled(false);
        monitor.setTargetDeviceId(device);
        monitor.setBrokerConnected(true);
        QVector<AlarmRecord> records;
        connect(&monitor, &WaterShortageAlarmMonitor::alarmRecordCreated, this,
                [&records](const AlarmRecord &record) { records.append(record); });
        qint64 seq = bringOnline(&h.devices, device, MqttSource::Simulation, now);
        h.devices.applyMessage(makeTelemetry(device, MqttSource::Simulation, seq++, now, true,
                                             30.0), now);
        monitor.evaluate(now);
        QVERIFY(!monitor.isAlarmActive()); // 30 is normal for 25/70

        CareThresholds thresholds = CareThresholds::defaults();
        thresholds.soilMoistureMin = 35.0;
        thresholds.soilMoistureMax = 80.0;
        monitor.setThresholds(thresholds);
        QVERIFY(monitor.isAlarmActive());
        QCOMPARE(records.size(), 1);
        QCOMPARE(records.at(0).soilMoisture, 30.0);
        QCOMPARE(records.at(0).threshold, 35.0);
        QVERIFY(records.at(0).message.contains(QStringLiteral("35.0%")));

        thresholds.soilMoistureMin = 20.0;
        thresholds.soilMoistureMax = 25.0;
        monitor.setThresholds(thresholds);
        QVERIFY(!monitor.isAlarmActive()); // 30 >= upper 25 -> recovered
        QCOMPARE(records.size(), 2);
        QCOMPARE(records.at(1).event, QStringLiteral("recovered"));
        QCOMPARE(records.at(1).threshold, 25.0);
        // Air humidity/temperature/light threshold fields changed must not
        // matter for water shortage decisions.
        thresholds.airHumidityMin = 99.0;
        thresholds.tempMin = 99.0;
        thresholds.lightMin = 99999.0;
        monitor.setThresholds(thresholds);
        QVERIFY(!monitor.isAlarmActive());
        QCOMPARE(records.size(), 2);
    }

    // d) restoreFromHistory: a persisted active alarm survives restart and
    //    can still recover when fresh soil moisture reaches the upper limit.
    {
        ControlHarness h;
        QVERIFY2(h.ok, qPrintable(h.error));
        const QString device = QStringLiteral("PLANT_SIM_IRR_001");
        const qint64 now = QDateTime::currentSecsSinceEpoch();
        WaterShortageAlarmMonitor monitor(&h.devices);
        monitor.setEvaluationTimerEnabled(false);
        monitor.setBrokerConnected(true);
        QVector<AlarmRecord> records;
        connect(&monitor, &WaterShortageAlarmMonitor::alarmRecordCreated, this,
                [&records](const AlarmRecord &record) { records.append(record); });

        // Newest-first history: an older recovery does not hide a newer trigger.
        QVector<AlarmRecord> history;
        history.append(waterShortageAlarm(device, QStringLiteral("triggered"), 18.0, 25.0,
                                          QStringLiteral("2026-12-28 12:00:00")));
        history.append(waterShortageAlarm(device, QStringLiteral("recovered"), 72.0, 70.0,
                                          QStringLiteral("2026-12-28 11:00:00")));
        monitor.restoreFromHistory(history);
        QVERIFY(monitor.isAlarmActive());
        QCOMPARE(monitor.activeAlarmDeviceId(), device);
        QVERIFY(records.isEmpty());

        qint64 seq = bringOnline(&h.devices, device, MqttSource::Simulation, now);
        h.devices.applyMessage(makeTelemetry(device, MqttSource::Simulation, seq++, now, true,
                                             75.0), now);
        monitor.evaluate(now);
        QVERIFY(!monitor.isAlarmActive());
        QCOMPARE(records.size(), 1);
        QCOMPARE(records.at(0).event, QStringLiteral("recovered"));
        QCOMPARE(records.at(0).soilMoisture, 75.0);

        // History whose newest water_shortage event is recovered restores inactive.
        QVector<AlarmRecord> recoveredHistory;
        recoveredHistory.append(waterShortageAlarm(device, QStringLiteral("recovered"), 75.0, 70.0,
                                                   QStringLiteral("2026-12-28 12:05:00")));
        recoveredHistory.append(waterShortageAlarm(device, QStringLiteral("triggered"), 20.0, 25.0,
                                                   QStringLiteral("2026-12-28 12:00:00")));
        monitor.restoreFromHistory(recoveredHistory);
        QVERIFY(!monitor.isAlarmActive());
    }
}

QTEST_MAIN(TestIrrigation)
#include "tst_irrigation.moc"
