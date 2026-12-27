#include <QtTest>

#include "../../models/devicestatusmanager.h"
#include "../../mqtt/mqttclient.h"
#include "../../mqtt/mqttmessage.h"
#include "../../mqtt/mqttprotocol.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSignalSpy>

using namespace PlantCare;

namespace {

QByteArray compact(const QJsonObject &object)
{
    return QJsonDocument(object).toJson(QJsonDocument::Compact);
}

// Simulation telemetry: all four fields, air_humidity and soil_moisture are
// separate fields with different values (60.0 vs 32.5).
QJsonObject telemetryPayload()
{
    QJsonObject payload;
    payload.insert(QStringLiteral("temperature"), 25.0);
    payload.insert(QStringLiteral("air_humidity"), 60.0);
    payload.insert(QStringLiteral("light"), 500);
    payload.insert(QStringLiteral("soil_moisture"), 32.5);
    return payload;
}

// Hardware telemetry: E53-IA1 provides temperature / air_humidity / light only.
// No soil_moisture field is included or required.
QJsonObject hardwareTelemetryPayload()
{
    QJsonObject payload;
    payload.insert(QStringLiteral("temperature"), 26.5);
    payload.insert(QStringLiteral("air_humidity"), 65.2);
    payload.insert(QStringLiteral("light"), 720);
    return payload;
}

QJsonObject baseEnvelope(const QString &deviceId = QStringLiteral("PLANT_SIM_001"),
                         const QString &msgType = QStringLiteral("telemetry"),
                         const QString &source = QStringLiteral("simulation"),
                         qint64 seq = 1)
{
    QJsonObject object;
    object.insert(QStringLiteral("device_id"), deviceId);
    object.insert(QStringLiteral("msg_type"), msgType);
    object.insert(QStringLiteral("timestamp"), static_cast<double>(1798272000));
    object.insert(QStringLiteral("seq"), static_cast<double>(seq));
    object.insert(QStringLiteral("source"), source);
    object.insert(QStringLiteral("payload"), telemetryPayload());
    return object;
}

MqttParseResult parseObject(const QString &topic, const QJsonObject &object)
{
    return MqttProtocol::parseMessage(topic, compact(object));
}

MqttMessage makeMessage(const QString &deviceId, MqttMessageType type, qint64 seq,
                        MqttSource source, qint64 timestamp = 100,
                        const QJsonObject &payload = QJsonObject())
{
    MqttMessage message;
    message.deviceId = deviceId;
    message.type = type;
    message.timestamp = timestamp;
    message.seq = seq;
    message.source = source;
    message.payload = payload;
    return message;
}

QString telemetryTopic(const QString &deviceId = QStringLiteral("PLANT_SIM_001"))
{
    return MqttProtocol::telemetryTopic(deviceId);
}

} // namespace

class TestMqtt : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase();

    // ---- protocol: valid messages ----
    void parsesTelemetrySimulation();
    void parsesTelemetryHardware();
    void acceptsHardwareTelemetryWithoutSoilMoisture();
    void acceptsSimulationTelemetryWithAllFourFields();
    void acceptsSensorBoundaryValues();
    void parsesAllSupportedMessageTypes();
    void acceptsBoundaryValues();

    // ---- protocol: invalid messages ----
    void rejectsMalformedJson_data();
    void rejectsMalformedJson();
    void rejectsMissingFields_data();
    void rejectsMissingFields();
    void rejectsInvalidFields_data();
    void rejectsInvalidFields();
    void rejectsDeprecatedHumidityField_data();
    void rejectsDeprecatedHumidityField();
    void rejectsInvalidSensorField_data();
    void rejectsInvalidSensorField();
    void rejectsHardwareSoilMoisture();

    void defaultSubscriptionFilters();

    // ---- device status manager ----
    void deviceStatusTracksSourceAndOnline();
    void deviceTracksSensorsIndependently();
    void heartbeatTimeoutMarksOfflineAndRecovers();
    void staleSeqIsIgnored();
    void devicesAreIndependent();

    // ---- optional integration against a running broker ----
    void clientBrokerIntegration();
};

void TestMqtt::initTestCase()
{
    qRegisterMetaType<PlantCare::MqttMessage>("PlantCare::MqttMessage");
    qRegisterMetaType<PlantCare::MqttClient::ConnectionState>(
        "PlantCare::MqttClient::ConnectionState");
    qRegisterMetaType<PlantCare::DeviceState>("PlantCare::DeviceState");
}

void TestMqtt::parsesTelemetrySimulation()
{
    const QJsonObject envelope = baseEnvelope();
    const MqttParseResult result = parseObject(telemetryTopic(), envelope);
    QVERIFY2(result.ok, qPrintable(result.error));
    QCOMPARE(result.message.deviceId, QStringLiteral("PLANT_SIM_001"));
    QCOMPARE(result.message.type, MqttMessageType::Telemetry);
    QCOMPARE(messageTypeToString(result.message.type), QStringLiteral("telemetry"));
    QCOMPARE(result.message.source, MqttSource::Simulation);
    QCOMPARE(sourceToString(result.message.source), QStringLiteral("simulation"));
    QCOMPARE(result.message.seq, Q_INT64_C(1));
    QCOMPARE(result.message.timestamp, Q_INT64_C(1798272000));
    QCOMPARE(result.message.topic, telemetryTopic());
    QCOMPARE(result.message.payload.value(QStringLiteral("temperature")).toDouble(), 25.0);
    QCOMPARE(result.message.payload.value(QStringLiteral("air_humidity")).toDouble(), 60.0);
    QCOMPARE(result.message.payload.value(QStringLiteral("light")).toInt(), 500);
    QCOMPARE(result.message.payload.value(QStringLiteral("soil_moisture")).toDouble(), 32.5);
    QVERIFY(!result.message.payload.contains(QStringLiteral("humidity")));
    QCOMPARE(result.message.payload.value(QStringLiteral("temperature")).toDouble()
                 - result.message.payload.value(QStringLiteral("soil_moisture")).toDouble(),
             25.0 - 32.5);
}

void TestMqtt::parsesTelemetryHardware()
{
    QJsonObject envelope = baseEnvelope(QStringLiteral("PLANT_HW_001"), QStringLiteral("telemetry"),
                                        QStringLiteral("hardware"), 101);
    envelope.insert(QStringLiteral("payload"), hardwareTelemetryPayload());
    const MqttParseResult result = parseObject(telemetryTopic(QStringLiteral("PLANT_HW_001")), envelope);
    QVERIFY2(result.ok, qPrintable(result.error));
    QCOMPARE(result.message.deviceId, QStringLiteral("PLANT_HW_001"));
    QCOMPARE(result.message.source, MqttSource::Hardware);
    QCOMPARE(sourceToString(result.message.source), QStringLiteral("hardware"));
    QCOMPARE(result.message.seq, Q_INT64_C(101));
    QCOMPARE(result.message.timestamp, Q_INT64_C(1798272000));
    QCOMPARE(result.message.payload.value(QStringLiteral("temperature")).toDouble(), 26.5);
    QCOMPARE(result.message.payload.value(QStringLiteral("air_humidity")).toDouble(), 65.2);
    QCOMPARE(result.message.payload.value(QStringLiteral("light")).toInt(), 720);
    QVERIFY(!result.message.payload.contains(QStringLiteral("soil_moisture")));
    QVERIFY(!result.message.payload.contains(QStringLiteral("humidity")));
}

void TestMqtt::acceptsHardwareTelemetryWithoutSoilMoisture()
{
    // E53-IA1 has no soil moisture sensor: hardware telemetry without
    // soil_moisture must be valid and must not be filled from air_humidity.
    QJsonObject envelope = baseEnvelope(QStringLiteral("PLANT_HW_001"), QStringLiteral("telemetry"),
                                        QStringLiteral("hardware"), 101);
    envelope.insert(QStringLiteral("payload"), hardwareTelemetryPayload());
    const MqttParseResult result = parseObject(telemetryTopic(QStringLiteral("PLANT_HW_001")), envelope);
    QVERIFY2(result.ok, qPrintable(result.error));
    QCOMPARE(result.message.source, MqttSource::Hardware);
    QVERIFY(!result.message.payload.contains(QStringLiteral("soil_moisture")));
    QCOMPARE(result.message.payload.value(QStringLiteral("air_humidity")).toDouble(), 65.2);

    // Hardware telemetry with only a subset of its sensors is also accepted.
    QJsonObject partial;
    partial.insert(QStringLiteral("temperature"), 26.5);
    QJsonObject partialEnvelope = baseEnvelope(QStringLiteral("PLANT_HW_001"),
                                               QStringLiteral("telemetry"),
                                               QStringLiteral("hardware"), 102);
    partialEnvelope.insert(QStringLiteral("payload"), partial);
    const MqttParseResult partialResult = parseObject(telemetryTopic(QStringLiteral("PLANT_HW_001")),
                                                      partialEnvelope);
    QVERIFY2(partialResult.ok, qPrintable(partialResult.error));
    QVERIFY(!partialResult.message.payload.contains(QStringLiteral("soil_moisture")));
    QVERIFY(!partialResult.message.payload.contains(QStringLiteral("air_humidity")));
}

void TestMqtt::acceptsSimulationTelemetryWithAllFourFields()
{
    // Simulation telemetry with the four fields from the P1-R task example.
    QJsonObject envelope = baseEnvelope(QStringLiteral("PLANT_SIM_001"), QStringLiteral("telemetry"),
                                        QStringLiteral("simulation"), 102);
    envelope.insert(QStringLiteral("payload"), telemetryPayload());
    const MqttParseResult result = parseObject(telemetryTopic(QStringLiteral("PLANT_SIM_001")), envelope);
    QVERIFY2(result.ok, qPrintable(result.error));
    QCOMPARE(result.message.deviceId, QStringLiteral("PLANT_SIM_001"));
    QCOMPARE(result.message.source, MqttSource::Simulation);
    QCOMPARE(result.message.seq, Q_INT64_C(102));
    QCOMPARE(result.message.payload.value(QStringLiteral("temperature")).toDouble(), 25.0);
    QCOMPARE(result.message.payload.value(QStringLiteral("air_humidity")).toDouble(), 60.0);
    QCOMPARE(result.message.payload.value(QStringLiteral("light")).toInt(), 500);
    QCOMPARE(result.message.payload.value(QStringLiteral("soil_moisture")).toDouble(), 32.5);
    QVERIFY(result.message.payload.value(QStringLiteral("air_humidity")).toDouble()
            != result.message.payload.value(QStringLiteral("soil_moisture")).toDouble());

    // Simulation telemetry without soil_moisture is also allowed (field optional);
    // the parser must not invent a soil_moisture value.
    QJsonObject noSoil;
    noSoil.insert(QStringLiteral("temperature"), 25.0);
    noSoil.insert(QStringLiteral("air_humidity"), 60.0);
    noSoil.insert(QStringLiteral("light"), 500);
    QJsonObject envelope2 = baseEnvelope(QStringLiteral("PLANT_SIM_001"), QStringLiteral("telemetry"),
                                         QStringLiteral("simulation"), 103);
    envelope2.insert(QStringLiteral("payload"), noSoil);
    const MqttParseResult result2 = parseObject(telemetryTopic(QStringLiteral("PLANT_SIM_001")), envelope2);
    QVERIFY2(result2.ok, qPrintable(result2.error));
    QVERIFY(!result2.message.payload.contains(QStringLiteral("soil_moisture")));
}

void TestMqtt::acceptsSensorBoundaryValues()
{
    // Inclusive physical bounds for all four optional telemetry fields.
    struct Case {
        const char *field;
        double value;
    };
    const Case cases[] = {
        {"temperature", -40.0}, {"temperature", 125.0},
        {"air_humidity", 0.0}, {"air_humidity", 100.0},
        {"light", 0.0}, {"light", 65535.0},
        {"soil_moisture", 0.0}, {"soil_moisture", 100.0},
    };
    for (const Case &c : cases) {
        QJsonObject payload = telemetryPayload();
        payload.insert(QString::fromLatin1(c.field), c.value);
        QJsonObject envelope = baseEnvelope(QStringLiteral("PLANT_SIM_001"),
                                            QStringLiteral("telemetry"),
                                            QStringLiteral("simulation"), 1);
        envelope.insert(QStringLiteral("payload"), payload);
        const MqttParseResult result = parseObject(telemetryTopic(QStringLiteral("PLANT_SIM_001")), envelope);
        QVERIFY2(result.ok, qPrintable(QStringLiteral("%1=%2: %3")
                                           .arg(QString::fromLatin1(c.field))
                                           .arg(c.value).arg(result.error)));
        QCOMPARE(result.message.payload.value(QString::fromLatin1(c.field)).toDouble(), c.value);
    }
}

void TestMqtt::parsesAllSupportedMessageTypes()
{
    // status
    {
        QJsonObject envelope = baseEnvelope(QStringLiteral("PLANT_SIM_001"), QStringLiteral("status"),
                                            QStringLiteral("simulation"), 2);
        QJsonObject payload;
        payload.insert(QStringLiteral("online"), true);
        envelope.insert(QStringLiteral("payload"), payload);
        const MqttParseResult r = parseObject(MqttProtocol::statusTopic(QStringLiteral("PLANT_SIM_001")), envelope);
        QVERIFY2(r.ok, qPrintable(r.error));
        QCOMPARE(r.message.type, MqttMessageType::Status);
    }
    // heartbeat
    {
        QJsonObject envelope = baseEnvelope(QStringLiteral("PLANT_SIM_001"), QStringLiteral("heartbeat"),
                                            QStringLiteral("simulation"), 3);
        QJsonObject payload;
        payload.insert(QStringLiteral("uptime_s"), 120);
        envelope.insert(QStringLiteral("payload"), payload);
        const MqttParseResult r = parseObject(MqttProtocol::heartbeatTopic(QStringLiteral("PLANT_SIM_001")), envelope);
        QVERIFY2(r.ok, qPrintable(r.error));
        QCOMPARE(r.message.type, MqttMessageType::Heartbeat);
    }
    // ack
    {
        QJsonObject envelope = baseEnvelope(QStringLiteral("PLANT_SIM_001"), QStringLiteral("ack"),
                                            QStringLiteral("simulation"), 4);
        QJsonObject payload;
        payload.insert(QStringLiteral("command_id"), QStringLiteral("cmd-0001"));
        payload.insert(QStringLiteral("result"), QStringLiteral("accepted"));
        envelope.insert(QStringLiteral("payload"), payload);
        const MqttParseResult r = parseObject(MqttProtocol::ackTopic(QStringLiteral("PLANT_SIM_001")), envelope);
        QVERIFY2(r.ok, qPrintable(r.error));
        QCOMPARE(r.message.type, MqttMessageType::Ack);
    }
    // alarm on system topic (no topic device segment to cross-check)
    {
        QJsonObject envelope = baseEnvelope(QStringLiteral("PLANT_SIM_001"), QStringLiteral("alarm"),
                                            QStringLiteral("simulation"), 5);
        QJsonObject payload;
        payload.insert(QStringLiteral("level"), QStringLiteral("warning"));
        payload.insert(QStringLiteral("message"), QStringLiteral("soil moisture low"));
        envelope.insert(QStringLiteral("payload"), payload);
        const MqttParseResult r = parseObject(MqttProtocol::systemAlarmTopic(), envelope);
        QVERIFY2(r.ok, qPrintable(r.error));
        QCOMPARE(r.message.type, MqttMessageType::Alarm);
        QCOMPARE(r.message.topic, QStringLiteral("plantcare/v1/system/alarm"));
    }
}

void TestMqtt::acceptsBoundaryValues()
{
    // seq 0 and timestamp 0 are valid non-negative integers.
    {
        QJsonObject envelope = baseEnvelope(QStringLiteral("PLANT.SIM_001-a"), QStringLiteral("telemetry"),
                                            QStringLiteral("simulation"), 0);
        envelope.insert(QStringLiteral("timestamp"), 0);
        const MqttParseResult r = parseObject(telemetryTopic(QStringLiteral("PLANT.SIM_001-a")), envelope);
        QVERIFY2(r.ok, qPrintable(r.error));
        QCOMPARE(r.message.seq, Q_INT64_C(0));
        QCOMPARE(r.message.timestamp, Q_INT64_C(0));
    }
    // upper timestamp bound and 64-character device ID accepted.
    {
        const QString deviceId = QStringLiteral("D") + QString(63, QLatin1Char('a'));
        QCOMPARE(deviceId.size(), 64);
        QJsonObject envelope = baseEnvelope(deviceId, QStringLiteral("telemetry"),
                                            QStringLiteral("hardware"), 1);
        envelope.insert(QStringLiteral("payload"), hardwareTelemetryPayload());
        envelope.insert(QStringLiteral("timestamp"), static_cast<double>(253402300799LL));
        const MqttParseResult r = parseObject(telemetryTopic(deviceId), envelope);
        QVERIFY2(r.ok, qPrintable(r.error));
        QCOMPARE(r.message.timestamp, Q_INT64_C(253402300799));
    }
}

void TestMqtt::rejectsMalformedJson_data()
{
    QTest::addColumn<QByteArray>("payload");
    QTest::addColumn<QString>("expectedError");

    QTest::newRow("empty") << QByteArray("") << QStringLiteral("JSON 格式非法");
    QTest::newRow("garbage") << QByteArray("not-json") << QStringLiteral("JSON 格式非法");
    QTest::newRow("truncated") << QByteArray("{\"device_id\":\"PLANT_SIM_001\",")
                               << QStringLiteral("JSON 格式非法");
    QTest::newRow("trailing") << QByteArray("{\"a\":1} trailing") << QStringLiteral("JSON 格式非法");
    QTest::newRow("array") << QByteArray("[]") << QStringLiteral("JSON 顶层必须为对象");
    // Qt 5.15's JSON parser itself rejects scalar top-level documents as illegal values.
    QTest::newRow("null") << QByteArray("null") << QStringLiteral("JSON 格式非法");
    QTest::newRow("string") << QByteArray("\"hello\"") << QStringLiteral("JSON 格式非法");
    QTest::newRow("number") << QByteArray("123") << QStringLiteral("JSON 格式非法");
}

void TestMqtt::rejectsMalformedJson()
{
    QFETCH(QByteArray, payload);
    QFETCH(QString, expectedError);
    const MqttParseResult result = MqttProtocol::parseMessage(telemetryTopic(), payload);
    QVERIFY(!result.ok);
    QVERIFY2(result.error.contains(expectedError), qPrintable(result.error));
}

void TestMqtt::rejectsMissingFields_data()
{
    QTest::addColumn<QString>("field");
    QTest::newRow("device_id") << QStringLiteral("device_id");
    QTest::newRow("msg_type") << QStringLiteral("msg_type");
    QTest::newRow("timestamp") << QStringLiteral("timestamp");
    QTest::newRow("seq") << QStringLiteral("seq");
    QTest::newRow("source") << QStringLiteral("source");
    QTest::newRow("payload") << QStringLiteral("payload");
}

void TestMqtt::rejectsMissingFields()
{
    QFETCH(QString, field);
    QJsonObject envelope = baseEnvelope();
    QVERIFY(envelope.contains(field));
    envelope.remove(field);
    const MqttParseResult result = parseObject(telemetryTopic(), envelope);
    QVERIFY(!result.ok);
    QVERIFY2(result.error.contains(QStringLiteral("缺少必需字段: %1").arg(field)),
             qPrintable(result.error));
}

void TestMqtt::rejectsInvalidFields_data()
{
    QTest::addColumn<QString>("topic");
    QTest::addColumn<QByteArray>("payload");
    QTest::addColumn<QString>("expectedError");

    const QString topic = telemetryTopic();
    const QString dev = QStringLiteral("PLANT_SIM_001");

    {
        QJsonObject o = baseEnvelope();
        o.insert(QStringLiteral("timestamp"), QStringLiteral("1798272000"));
        QTest::newRow("timestamp_string") << topic << compact(o) << QStringLiteral("timestamp 必须为整数");
    }
    {
        QJsonObject o = baseEnvelope();
        o.insert(QStringLiteral("timestamp"), 1.5);
        QTest::newRow("timestamp_float") << topic << compact(o) << QStringLiteral("timestamp 必须为整数");
    }
    {
        QJsonObject o = baseEnvelope();
        o.insert(QStringLiteral("timestamp"), true);
        QTest::newRow("timestamp_bool") << topic << compact(o) << QStringLiteral("timestamp 必须为整数");
    }
    {
        QJsonObject o = baseEnvelope();
        o.insert(QStringLiteral("timestamp"), -1);
        QTest::newRow("timestamp_negative") << topic << compact(o) << QStringLiteral("timestamp 超出允许范围");
    }
    {
        QJsonObject o = baseEnvelope();
        o.insert(QStringLiteral("timestamp"), 253402300800.0);
        QTest::newRow("timestamp_too_large") << topic << compact(o) << QStringLiteral("timestamp 超出允许范围");
    }
    {
        QJsonObject o = baseEnvelope();
        o.insert(QStringLiteral("seq"), QStringLiteral("1"));
        QTest::newRow("seq_string") << topic << compact(o) << QStringLiteral("seq 必须为整数");
    }
    {
        QJsonObject o = baseEnvelope();
        o.insert(QStringLiteral("seq"), 1.5);
        QTest::newRow("seq_float") << topic << compact(o) << QStringLiteral("seq 必须为整数");
    }
    {
        QJsonObject o = baseEnvelope();
        o.insert(QStringLiteral("seq"), true);
        QTest::newRow("seq_bool") << topic << compact(o) << QStringLiteral("seq 必须为整数");
    }
    {
        QJsonObject o = baseEnvelope();
        o.insert(QStringLiteral("seq"), -1);
        QTest::newRow("seq_negative") << topic << compact(o) << QStringLiteral("seq 超出允许范围");
    }
    {
        QJsonObject o = baseEnvelope();
        QJsonArray arr;
        arr.append(1);
        arr.append(2);
        o.insert(QStringLiteral("payload"), arr);
        QTest::newRow("payload_array") << topic << compact(o) << QStringLiteral("payload 必须为 JSON 对象");
    }
    {
        QJsonObject o = baseEnvelope();
        o.insert(QStringLiteral("payload"), QStringLiteral("not-an-object"));
        QTest::newRow("payload_string") << topic << compact(o) << QStringLiteral("payload 必须为 JSON 对象");
    }
    {
        QJsonObject o = baseEnvelope();
        o.insert(QStringLiteral("source"), QStringLiteral("cloud"));
        QTest::newRow("source_unknown") << topic << compact(o)
                                        << QStringLiteral("source 必须为 hardware 或 simulation");
    }
    {
        QJsonObject o = baseEnvelope();
        o.insert(QStringLiteral("source"), 42);
        QTest::newRow("source_not_string") << topic << compact(o) << QStringLiteral("source 必须为字符串");
    }
    {
        QJsonObject o = baseEnvelope();
        o.insert(QStringLiteral("device_id"), QStringLiteral(""));
        QTest::newRow("device_id_empty") << topic << compact(o) << QStringLiteral("device_id 无效");
    }
    {
        QJsonObject o = baseEnvelope();
        o.insert(QStringLiteral("device_id"), QStringLiteral("A/B"));
        QTest::newRow("device_id_slash") << topic << compact(o) << QStringLiteral("device_id 无效");
    }
    {
        QJsonObject o = baseEnvelope();
        o.insert(QStringLiteral("device_id"), QStringLiteral("A B"));
        QTest::newRow("device_id_space") << topic << compact(o) << QStringLiteral("device_id 无效");
    }
    {
        QJsonObject o = baseEnvelope();
        o.insert(QStringLiteral("device_id"), QStringLiteral("-leading"));
        QTest::newRow("device_id_leading_dash") << topic << compact(o) << QStringLiteral("device_id 无效");
    }
    {
        QJsonObject o = baseEnvelope();
        o.insert(QStringLiteral("device_id"), QStringLiteral("D") + QString(64, QLatin1Char('a')));
        QTest::newRow("device_id_too_long") << topic << compact(o) << QStringLiteral("device_id 无效");
    }
    {
        QJsonObject o = baseEnvelope();
        o.insert(QStringLiteral("device_id"), 123);
        QTest::newRow("device_id_not_string") << topic << compact(o) << QStringLiteral("device_id 必须为字符串");
    }
    {
        QJsonObject o = baseEnvelope();
        o.insert(QStringLiteral("msg_type"), QStringLiteral("bogus"));
        QTest::newRow("msg_type_unknown") << topic << compact(o) << QStringLiteral("不支持的消息类型");
    }
    {
        QJsonObject o = baseEnvelope();
        o.insert(QStringLiteral("msg_type"), QStringLiteral("command"));
        QTest::newRow("msg_type_command") << topic << compact(o) << QStringLiteral("不支持的消息类型");
    }
    {
        QJsonObject o = baseEnvelope();
        o.insert(QStringLiteral("msg_type"), 123);
        QTest::newRow("msg_type_not_string") << topic << compact(o) << QStringLiteral("msg_type 必须为字符串");
    }
    {
        QJsonObject o = baseEnvelope();
        QTest::newRow("topic_device_mismatch")
            << telemetryTopic(QStringLiteral("OTHER_DEV_001")) << compact(o)
            << QStringLiteral("Topic 设备 ID 与消息体 device_id 不一致");
    }
    {
        QJsonObject o = baseEnvelope(dev, QStringLiteral("status"), QStringLiteral("simulation"), 2);
        QJsonObject p;
        p.insert(QStringLiteral("online"), true);
        o.insert(QStringLiteral("payload"), p);
        QTest::newRow("topic_type_mismatch") << topic << compact(o)
                                             << QStringLiteral("Topic 消息类型与 msg_type 不一致");
    }
    {
        QJsonObject o = baseEnvelope(dev, QStringLiteral("status"), QStringLiteral("simulation"), 2);
        o.insert(QStringLiteral("payload"), QJsonObject());
        QTest::newRow("status_online_missing") << MqttProtocol::statusTopic(dev) << compact(o)
                                               << QStringLiteral("status.payload.online 缺失或不是布尔值");
    }
    {
        QJsonObject o = baseEnvelope(dev, QStringLiteral("status"), QStringLiteral("simulation"), 2);
        QJsonObject p;
        p.insert(QStringLiteral("online"), QStringLiteral("true"));
        o.insert(QStringLiteral("payload"), p);
        QTest::newRow("status_online_not_bool") << MqttProtocol::statusTopic(dev) << compact(o)
                                                << QStringLiteral("status.payload.online 缺失或不是布尔值");
    }
    {
        QJsonObject o = baseEnvelope(dev, QStringLiteral("alarm"), QStringLiteral("simulation"), 5);
        QTest::newRow("alarm_on_device_topic") << MqttProtocol::deviceTopic(dev, QStringLiteral("alarm"))
                                               << compact(o) << QStringLiteral("Topic 不在允许的订阅范围");
    }
    {
        QJsonObject o = baseEnvelope(dev, QStringLiteral("telemetry"), QStringLiteral("simulation"), 5);
        QTest::newRow("telemetry_on_system_topic") << MqttProtocol::systemAlarmTopic() << compact(o)
                                                   << QStringLiteral("系统告警 Topic 仅允许 msg_type=alarm");
    }
    {
        QJsonObject o = baseEnvelope(dev, QStringLiteral("alarm"), QStringLiteral("simulation"), 5);
        QTest::newRow("alarm_on_telemetry_topic") << topic << compact(o)
                                                  << QStringLiteral("Topic 消息类型与 msg_type 不一致");
    }
    {
        QJsonObject o = baseEnvelope();
        QTest::newRow("unknown_topic") << QStringLiteral("plantcare/v2/device/PLANT_SIM_001/telemetry")
                                       << compact(o) << QStringLiteral("Topic 不在 PlantCare v1 协议范围");
    }
    {
        QJsonObject o = baseEnvelope();
        QTest::newRow("command_topic_inbound") << MqttProtocol::commandTopic(dev) << compact(o)
                                               << QStringLiteral("command 为下行 Topic");
    }
    {
        QJsonObject o = baseEnvelope();
        QTest::newRow("topic_extra_segment") << QStringLiteral("plantcare/v1/device/PLANT_SIM_001/telemetry/x")
                                             << compact(o) << QStringLiteral("Topic 格式非法");
    }
    {
        QJsonObject o = baseEnvelope();
        QTest::newRow("topic_device_invalid") << QStringLiteral("plantcare/v1/device/BAD ID/telemetry")
                                              << compact(o) << QStringLiteral("Topic 设备 ID 无效");
    }
}

void TestMqtt::rejectsInvalidFields()
{
    QFETCH(QString, topic);
    QFETCH(QByteArray, payload);
    QFETCH(QString, expectedError);
    const MqttParseResult result = MqttProtocol::parseMessage(topic, payload);
    QVERIFY(!result.ok);
    QVERIFY2(result.error.contains(expectedError), qPrintable(result.error));
}

void TestMqtt::rejectsDeprecatedHumidityField_data()
{
    QTest::addColumn<QString>("source");
    QTest::addColumn<QByteArray>("payload");

    {
        // Old field used in place of air humidity, even with soil_moisture present.
        QJsonObject p = telemetryPayload();
        p.remove(QStringLiteral("air_humidity"));
        p.insert(QStringLiteral("humidity"), 60.0);
        QTest::newRow("old_humidity_only_simulation") << QStringLiteral("simulation") << compact(p);
    }
    {
        // Old field alongside the new field is still rejected (no silent mix).
        QJsonObject p = telemetryPayload();
        p.insert(QStringLiteral("humidity"), 60.0);
        QTest::newRow("old_humidity_with_air_humidity") << QStringLiteral("simulation") << compact(p);
    }
    {
        // Hardware telemetry using the deprecated field is rejected too.
        QJsonObject p = hardwareTelemetryPayload();
        p.remove(QStringLiteral("air_humidity"));
        p.insert(QStringLiteral("humidity"), 65.2);
        QTest::newRow("old_humidity_hardware") << QStringLiteral("hardware") << compact(p);
    }
}

void TestMqtt::rejectsDeprecatedHumidityField()
{
    QFETCH(QString, source);
    QFETCH(QByteArray, payload);
    QJsonObject envelope = baseEnvelope(QStringLiteral("PLANT_SIM_001"), QStringLiteral("telemetry"),
                                        source, 1);
    envelope.insert(QStringLiteral("payload"), QJsonDocument::fromJson(payload).object());
    const MqttParseResult result = parseObject(telemetryTopic(QStringLiteral("PLANT_SIM_001")), envelope);
    QVERIFY(!result.ok);
    QVERIFY2(result.error.contains(QStringLiteral("字段 humidity 已弃用")), qPrintable(result.error));
    // Nothing is returned that could be mistaken for soil_moisture or air_humidity.
    QVERIFY(!result.message.payload.contains(QStringLiteral("soil_moisture")));
    QVERIFY(!result.message.payload.contains(QStringLiteral("humidity")));
}

void TestMqtt::rejectsInvalidSensorField_data()
{
    QTest::addColumn<QString>("source");
    QTest::addColumn<QByteArray>("payload");
    QTest::addColumn<QString>("expectedError");

    const QString sim = QStringLiteral("simulation");
    const QString hw = QStringLiteral("hardware");

    auto simWith = [](const QString &key, const QJsonValue &value) {
        QJsonObject p = telemetryPayload();
        p.insert(key, value);
        return compact(p);
    };
    auto hwWith = [](const QString &key, const QJsonValue &value) {
        QJsonObject p = hardwareTelemetryPayload();
        p.insert(key, value);
        return compact(p);
    };

    QTest::newRow("air_humidity_string") << sim << simWith(QStringLiteral("air_humidity"), QStringLiteral("60.0"))
                                         << QStringLiteral("payload.air_humidity 必须为数值");
    QTest::newRow("air_humidity_bool") << sim << simWith(QStringLiteral("air_humidity"), true)
                                       << QStringLiteral("payload.air_humidity 必须为数值");
    QTest::newRow("air_humidity_null") << sim << simWith(QStringLiteral("air_humidity"), QJsonValue(QJsonValue::Null))
                                       << QStringLiteral("payload.air_humidity 必须为数值");
    QTest::newRow("air_humidity_object") << sim << simWith(QStringLiteral("air_humidity"), QJsonObject())
                                         << QStringLiteral("payload.air_humidity 必须为数值");
    QTest::newRow("air_humidity_negative") << sim << simWith(QStringLiteral("air_humidity"), -0.1)
                                           << QStringLiteral("payload.air_humidity 超出允许范围");
    QTest::newRow("air_humidity_above_100") << sim << simWith(QStringLiteral("air_humidity"), 100.1)
                                            << QStringLiteral("payload.air_humidity 超出允许范围");
    QTest::newRow("hardware_air_humidity_string") << hw << hwWith(QStringLiteral("air_humidity"), QStringLiteral("65.2"))
                                                  << QStringLiteral("payload.air_humidity 必须为数值");

    QTest::newRow("soil_moisture_string") << sim << simWith(QStringLiteral("soil_moisture"), QStringLiteral("32.5"))
                                          << QStringLiteral("payload.soil_moisture 必须为数值");
    QTest::newRow("soil_moisture_bool") << sim << simWith(QStringLiteral("soil_moisture"), false)
                                        << QStringLiteral("payload.soil_moisture 必须为数值");
    QTest::newRow("soil_moisture_null") << sim << simWith(QStringLiteral("soil_moisture"), QJsonValue(QJsonValue::Null))
                                        << QStringLiteral("payload.soil_moisture 必须为数值");
    QTest::newRow("soil_moisture_array") << sim << simWith(QStringLiteral("soil_moisture"), QJsonArray())
                                         << QStringLiteral("payload.soil_moisture 必须为数值");
    QTest::newRow("soil_moisture_negative") << sim << simWith(QStringLiteral("soil_moisture"), -1.0)
                                            << QStringLiteral("payload.soil_moisture 超出允许范围");
    QTest::newRow("soil_moisture_above_100") << sim << simWith(QStringLiteral("soil_moisture"), 100.1)
                                             << QStringLiteral("payload.soil_moisture 超出允许范围");

    QTest::newRow("temperature_string") << sim << simWith(QStringLiteral("temperature"), QStringLiteral("25.0"))
                                        << QStringLiteral("payload.temperature 必须为数值");
    QTest::newRow("temperature_bool") << sim << simWith(QStringLiteral("temperature"), true)
                                      << QStringLiteral("payload.temperature 必须为数值");
    QTest::newRow("temperature_too_high") << sim << simWith(QStringLiteral("temperature"), 125.1)
                                          << QStringLiteral("payload.temperature 超出允许范围");
    QTest::newRow("temperature_too_low") << sim << simWith(QStringLiteral("temperature"), -40.1)
                                         << QStringLiteral("payload.temperature 超出允许范围");
    QTest::newRow("light_string") << sim << simWith(QStringLiteral("light"), QStringLiteral("500"))
                                  << QStringLiteral("payload.light 必须为数值");
    QTest::newRow("light_negative") << sim << simWith(QStringLiteral("light"), -1.0)
                                    << QStringLiteral("payload.light 超出允许范围");
    QTest::newRow("light_too_high") << sim << simWith(QStringLiteral("light"), 65536.0)
                                    << QStringLiteral("payload.light 超出允许范围");
}

void TestMqtt::rejectsInvalidSensorField()
{
    QFETCH(QString, source);
    QFETCH(QByteArray, payload);
    QFETCH(QString, expectedError);
    QJsonObject envelope = baseEnvelope(QStringLiteral("PLANT_SIM_001"), QStringLiteral("telemetry"),
                                        source, 1);
    envelope.insert(QStringLiteral("payload"), QJsonDocument::fromJson(payload).object());
    const MqttParseResult result = parseObject(telemetryTopic(QStringLiteral("PLANT_SIM_001")), envelope);
    QVERIFY(!result.ok);
    QVERIFY2(result.error.contains(expectedError), qPrintable(result.error));
}

void TestMqtt::rejectsHardwareSoilMoisture()
{
    // E53-IA1 has no soil moisture sensor: hardware telemetry must not claim
    // soil_moisture even with an otherwise valid numeric value.
    QJsonObject payload = hardwareTelemetryPayload();
    payload.insert(QStringLiteral("soil_moisture"), 32.5);
    QJsonObject envelope = baseEnvelope(QStringLiteral("PLANT_HW_001"), QStringLiteral("telemetry"),
                                        QStringLiteral("hardware"), 101);
    envelope.insert(QStringLiteral("payload"), payload);
    const MqttParseResult result = parseObject(telemetryTopic(QStringLiteral("PLANT_HW_001")), envelope);
    QVERIFY(!result.ok);
    QVERIFY2(result.error.contains(QStringLiteral("source=hardware 的遥测不允许包含 soil_moisture")),
             qPrintable(result.error));
    QVERIFY(!result.message.payload.contains(QStringLiteral("soil_moisture")));

    // A hardware message carrying only soil_moisture is rejected as well.
    QJsonObject onlySoil;
    onlySoil.insert(QStringLiteral("soil_moisture"), 32.5);
    QJsonObject envelope2 = baseEnvelope(QStringLiteral("PLANT_HW_001"), QStringLiteral("telemetry"),
                                         QStringLiteral("hardware"), 102);
    envelope2.insert(QStringLiteral("payload"), onlySoil);
    const MqttParseResult result2 = parseObject(telemetryTopic(QStringLiteral("PLANT_HW_001")), envelope2);
    QVERIFY(!result2.ok);
    QVERIFY2(result2.error.contains(QStringLiteral("source=hardware 的遥测不允许包含 soil_moisture")),
             qPrintable(result2.error));
}

void TestMqtt::defaultSubscriptionFilters()
{
    const QStringList expected = QStringList()
        << QStringLiteral("plantcare/v1/device/+/telemetry")
        << QStringLiteral("plantcare/v1/device/+/status")
        << QStringLiteral("plantcare/v1/device/+/heartbeat")
        << QStringLiteral("plantcare/v1/device/+/ack")
        << QStringLiteral("plantcare/v1/system/alarm");
    QCOMPARE(MqttProtocol::defaultSubscriptionFilters(), expected);
}

void TestMqtt::deviceStatusTracksSourceAndOnline()
{
    DeviceStatusManager manager(30);
    int stateChanges = 0;
    QObject::connect(&manager, &DeviceStatusManager::deviceStateChanged,
                     [&stateChanges](const DeviceState &, const QString &) { ++stateChanges; });

    QJsonObject onlinePayload;
    onlinePayload.insert(QStringLiteral("online"), true);
    QVERIFY(manager.applyMessage(makeMessage(QStringLiteral("PLANT_SIM_001"), MqttMessageType::Status,
                                             1, MqttSource::Hardware, 100, onlinePayload), 1000));
    DeviceState s;
    QVERIFY(manager.deviceState(QStringLiteral("PLANT_SIM_001"), &s));
    QCOMPARE(s.online, true);
    QCOMPARE(s.source, MqttSource::Hardware);
    QCOMPARE(s.hasStatus, true);
    QCOMPARE(s.lastSeq, Q_INT64_C(1));
    QCOMPARE(s.lastMessageTimestamp, Q_INT64_C(100));
    QCOMPARE(s.lastMessageReceivedAt, Q_INT64_C(1000));
    QCOMPARE(s.lastMsgType, QStringLiteral("status"));
    QCOMPARE(s.lastStatusDetail, QStringLiteral("status: online"));
    QCOMPARE(deviceOnlineLabel(s), QStringLiteral("在线"));

    // telemetry: newer seq, source switches to latest message source; online unchanged.
    QVERIFY(manager.applyMessage(makeMessage(QStringLiteral("PLANT_SIM_001"), MqttMessageType::Telemetry,
                                             2, MqttSource::Simulation, 110), 1002));
    QVERIFY(manager.deviceState(QStringLiteral("PLANT_SIM_001"), &s));
    QCOMPARE(s.online, true);
    QCOMPARE(s.source, MqttSource::Simulation);
    QCOMPARE(s.lastSeq, Q_INT64_C(2));
    QCOMPARE(s.lastMsgType, QStringLiteral("telemetry"));
    QCOMPARE(s.lastMessageTimestamp, Q_INT64_C(110));
    QCOMPARE(s.lastMessageReceivedAt, Q_INT64_C(1002));

    // explicit status offline
    QJsonObject offlinePayload;
    offlinePayload.insert(QStringLiteral("online"), false);
    QVERIFY(manager.applyMessage(makeMessage(QStringLiteral("PLANT_SIM_001"), MqttMessageType::Status,
                                             3, MqttSource::Hardware, 120, offlinePayload), 1005));
    QVERIFY(manager.deviceState(QStringLiteral("PLANT_SIM_001"), &s));
    QCOMPARE(s.online, false);
    QCOMPARE(s.source, MqttSource::Hardware);
    QCOMPARE(deviceOnlineLabel(s), QStringLiteral("离线"));
    QCOMPARE(s.lastStatusDetail, QStringLiteral("status: offline"));

    // heartbeat brings it back online and records heartbeat times.
    QVERIFY(manager.applyMessage(makeMessage(QStringLiteral("PLANT_SIM_001"), MqttMessageType::Heartbeat,
                                             4, MqttSource::Simulation, 130), 1010));
    QVERIFY(manager.deviceState(QStringLiteral("PLANT_SIM_001"), &s));
    QCOMPARE(s.online, true);
    QCOMPARE(s.hasHeartbeat, true);
    QCOMPARE(s.lastHeartbeatTimestamp, Q_INT64_C(130));
    QCOMPARE(s.lastHeartbeatReceivedAt, Q_INT64_C(1010));
    QCOMPARE(s.lastMsgType, QStringLiteral("heartbeat"));
    QCOMPARE(stateChanges, 4);

    // Unknown device has no state.
    QVERIFY(!manager.deviceState(QStringLiteral("UNKNOWN_DEVICE"), &s));
    QCOMPARE(manager.deviceCount(), 1);
}

void TestMqtt::deviceTracksSensorsIndependently()
{
    DeviceStatusManager manager(30);
    const QString hwDev = QStringLiteral("PLANT_HW_001");
    const QString simDev = QStringLiteral("PLANT_SIM_001");

    // Hardware telemetry: temperature / air_humidity / light only.
    QJsonObject hwPayload;
    hwPayload.insert(QStringLiteral("temperature"), 26.5);
    hwPayload.insert(QStringLiteral("air_humidity"), 65.2);
    hwPayload.insert(QStringLiteral("light"), 720);
    QVERIFY(manager.applyMessage(makeMessage(hwDev, MqttMessageType::Telemetry, 101,
                                              MqttSource::Hardware, 1798272000, hwPayload), 1000));
    DeviceState hw;
    QVERIFY(manager.deviceState(hwDev, &hw));
    QCOMPARE(hw.source, MqttSource::Hardware);
    QCOMPARE(hw.hasTemperature, true);
    QCOMPARE(hw.temperature, 26.5);
    QCOMPARE(hw.hasAirHumidity, true);
    QCOMPARE(hw.airHumidity, 65.2);
    QCOMPARE(hw.hasLight, true);
    QCOMPARE(hw.light, 720.0);
    QCOMPARE(hw.hasSoilMoisture, false); // hardware has no soil moisture data
    QCOMPARE(hw.soilMoisture, 0.0);      // unused when hasSoilMoisture == false
    QCOMPARE(hw.lastSeq, Q_INT64_C(101));

    // Simulation telemetry: all four fields, values stored separately.
    QJsonObject simPayload;
    simPayload.insert(QStringLiteral("temperature"), 25.0);
    simPayload.insert(QStringLiteral("air_humidity"), 60.0);
    simPayload.insert(QStringLiteral("light"), 500);
    simPayload.insert(QStringLiteral("soil_moisture"), 32.5);
    QVERIFY(manager.applyMessage(makeMessage(simDev, MqttMessageType::Telemetry, 102,
                                              MqttSource::Simulation, 1798272000, simPayload), 1001));
    DeviceState sim;
    QVERIFY(manager.deviceState(simDev, &sim));
    QCOMPARE(sim.source, MqttSource::Simulation);
    QCOMPARE(sim.hasTemperature, true);
    QCOMPARE(sim.temperature, 25.0);
    QCOMPARE(sim.hasAirHumidity, true);
    QCOMPARE(sim.airHumidity, 60.0);
    QCOMPARE(sim.hasLight, true);
    QCOMPARE(sim.light, 500.0);
    QCOMPARE(sim.hasSoilMoisture, true);
    QCOMPARE(sim.soilMoisture, 32.5);
    QVERIFY(sim.airHumidity != sim.soilMoisture);

    // Changing air_humidity must not change soil_moisture.
    simPayload.insert(QStringLiteral("air_humidity"), 70.0);
    QVERIFY(manager.applyMessage(makeMessage(simDev, MqttMessageType::Telemetry, 103,
                                              MqttSource::Simulation, 1798272010, simPayload), 1002));
    QVERIFY(manager.deviceState(simDev, &sim));
    QCOMPARE(sim.airHumidity, 70.0);
    QCOMPARE(sim.soilMoisture, 32.5);
    QCOMPARE(sim.hasSoilMoisture, true);

    // A telemetry message without soil_moisture marks soil data unavailable
    // (never 0% and never copied from air_humidity).
    simPayload.remove(QStringLiteral("soil_moisture"));
    QVERIFY(manager.applyMessage(makeMessage(simDev, MqttMessageType::Telemetry, 104,
                                              MqttSource::Simulation, 1798272020, simPayload), 1003));
    QVERIFY(manager.deviceState(simDev, &sim));
    QCOMPARE(sim.hasSoilMoisture, false);
    QCOMPARE(sim.soilMoisture, 0.0);
    QCOMPARE(sim.airHumidity, 70.0);

    // Hardware heartbeat does not change hardware sensor values; hardware still
    // has no soil moisture after a newer non-telemetry message.
    QVERIFY(manager.applyMessage(makeMessage(hwDev, MqttMessageType::Heartbeat, 102,
                                              MqttSource::Hardware, 1798272030), 1004));
    QVERIFY(manager.deviceState(hwDev, &hw));
    QCOMPARE(hw.hasSoilMoisture, false);
    QCOMPARE(hw.temperature, 26.5);
    QCOMPARE(hw.airHumidity, 65.2);
    QCOMPARE(hw.light, 720.0);
    QCOMPARE(hw.online, true);

    // An older telemetry message cannot overwrite the hardware sensor state.
    QJsonObject staleHw;
    staleHw.insert(QStringLiteral("temperature"), 99.9);
    staleHw.insert(QStringLiteral("air_humidity"), 99.9);
    QVERIFY(!manager.applyMessage(makeMessage(hwDev, MqttMessageType::Telemetry, 101,
                                              MqttSource::Hardware, 1798272001, staleHw), 1005));
    QVERIFY(manager.deviceState(hwDev, &hw));
    QCOMPARE(hw.temperature, 26.5);
    QCOMPARE(hw.airHumidity, 65.2);
    QCOMPARE(hw.hasSoilMoisture, false);
}

void TestMqtt::heartbeatTimeoutMarksOfflineAndRecovers()
{
    DeviceStatusManager manager(5);
    QSignalSpy timeoutSpy(&manager, &DeviceStatusManager::heartbeatTimedOut);
    int changes = 0;
    QObject::connect(&manager, &DeviceStatusManager::deviceStateChanged,
                     [&changes](const DeviceState &, const QString &) { ++changes; });

    const QString dev = QStringLiteral("NANO2_001");
    QVERIFY(manager.applyMessage(makeMessage(dev, MqttMessageType::Heartbeat, 1,
                                             MqttSource::Hardware, 1000), 1000));
    DeviceState s;
    QVERIFY(manager.deviceState(dev, &s));
    QCOMPARE(deviceOnlineLabel(s), QStringLiteral("在线"));

    manager.checkHeartbeatTimeouts(1004);
    QVERIFY(manager.deviceState(dev, &s));
    QCOMPARE(s.heartbeatTimedOut, false);
    QCOMPARE(s.online, true);
    QCOMPARE(timeoutSpy.count(), 0);

    manager.checkHeartbeatTimeouts(1005);
    QVERIFY(manager.deviceState(dev, &s));
    QCOMPARE(s.heartbeatTimedOut, true);
    QCOMPARE(s.online, false);
    QCOMPARE(s.lastStatusDetail, QStringLiteral("heartbeat timeout"));
    QCOMPARE(deviceOnlineLabel(s), QStringLiteral("超时"));
    QCOMPARE(timeoutSpy.count(), 1);
    QCOMPARE(timeoutSpy.at(0).at(0).toString(), dev);
    QCOMPARE(changes, 2);

    // A second check must not emit duplicate timeout signals.
    manager.checkHeartbeatTimeouts(1010);
    QCOMPARE(timeoutSpy.count(), 1);
    QCOMPARE(changes, 2);

    // New heartbeat recovers the device.
    QVERIFY(manager.applyMessage(makeMessage(dev, MqttMessageType::Heartbeat, 2,
                                             MqttSource::Hardware, 1011), 1011));
    QVERIFY(manager.deviceState(dev, &s));
    QCOMPARE(s.heartbeatTimedOut, false);
    QCOMPARE(s.online, true);
    QCOMPARE(s.lastHeartbeatReceivedAt, Q_INT64_C(1011));
    QCOMPARE(deviceOnlineLabel(s), QStringLiteral("在线"));
    QCOMPARE(changes, 3);

    manager.checkHeartbeatTimeouts(1015);
    QCOMPARE(timeoutSpy.count(), 1);
    manager.checkHeartbeatTimeouts(1016);
    QCOMPARE(timeoutSpy.count(), 2);

    // Explicit status offline stays offline and is not re-reported as timeout.
    QJsonObject offline;
    offline.insert(QStringLiteral("online"), false);
    QVERIFY(manager.applyMessage(makeMessage(dev, MqttMessageType::Status, 3,
                                             MqttSource::Hardware, 1020, offline), 1020));
    manager.checkHeartbeatTimeouts(1060);
    QCOMPARE(timeoutSpy.count(), 2);
    QVERIFY(manager.deviceState(dev, &s));
    QCOMPARE(s.online, false);
    QCOMPARE(s.heartbeatTimedOut, false);
}

void TestMqtt::staleSeqIsIgnored()
{
    DeviceStatusManager manager(30);
    QSignalSpy staleSpy(&manager, &DeviceStatusManager::staleMessageIgnored);
    int changes = 0;
    QObject::connect(&manager, &DeviceStatusManager::deviceStateChanged,
                     [&changes](const DeviceState &, const QString &) { ++changes; });

    const QString dev = QStringLiteral("PLANT_SIM_001");
    QVERIFY(manager.applyMessage(makeMessage(dev, MqttMessageType::Heartbeat, 5,
                                             MqttSource::Hardware, 500), 100));
    QCOMPARE(changes, 1);

    // Older seq from a different source must not overwrite anything.
    QJsonObject offline;
    offline.insert(QStringLiteral("online"), false);
    QVERIFY(!manager.applyMessage(makeMessage(dev, MqttMessageType::Status, 4,
                                              MqttSource::Simulation, 400, offline), 101));
    QCOMPARE(staleSpy.count(), 1);
    QCOMPARE(staleSpy.at(0).at(0).toString(), dev);
    QCOMPARE(staleSpy.at(0).at(1).toLongLong(), Q_INT64_C(4));
    QCOMPARE(staleSpy.at(0).at(2).toLongLong(), Q_INT64_C(5));
    QCOMPARE(changes, 1);

    DeviceState s;
    QVERIFY(manager.deviceState(dev, &s));
    QCOMPARE(s.lastSeq, Q_INT64_C(5));
    QCOMPARE(s.source, MqttSource::Hardware);
    QCOMPARE(s.lastMsgType, QStringLiteral("heartbeat"));
    QCOMPARE(s.online, true);
    QCOMPARE(s.lastMessageTimestamp, Q_INT64_C(500));
    QCOMPARE(s.lastMessageReceivedAt, Q_INT64_C(100));

    // Duplicate seq (equal) is also ignored.
    QVERIFY(!manager.applyMessage(makeMessage(dev, MqttMessageType::Status, 5,
                                              MqttSource::Hardware, 501, offline), 102));
    QCOMPARE(staleSpy.count(), 2);
    QCOMPARE(changes, 1);

    // Newer seq is accepted and updates state.
    QVERIFY(manager.applyMessage(makeMessage(dev, MqttMessageType::Status, 6,
                                             MqttSource::Hardware, 600, offline), 103));
    QCOMPARE(staleSpy.count(), 2);
    QCOMPARE(changes, 2);
    QVERIFY(manager.deviceState(dev, &s));
    QCOMPARE(s.lastSeq, Q_INT64_C(6));
    QCOMPARE(s.online, false);
    QCOMPARE(s.lastMessageTimestamp, Q_INT64_C(600));
    QCOMPARE(s.lastMessageReceivedAt, Q_INT64_C(103));
}

void TestMqtt::devicesAreIndependent()
{
    DeviceStatusManager manager(5);
    QVERIFY(manager.applyMessage(makeMessage(QStringLiteral("B_DEV"), MqttMessageType::Heartbeat, 3,
                                             MqttSource::Simulation, 100), 100));
    QVERIFY(manager.applyMessage(makeMessage(QStringLiteral("A_DEV"), MqttMessageType::Heartbeat, 0,
                                             MqttSource::Hardware, 100), 102));
    QCOMPARE(manager.deviceCount(), 2);

    const QList<DeviceState> list = manager.devices();
    QCOMPARE(list.size(), 2);
    QCOMPARE(list.at(0).deviceId, QStringLiteral("A_DEV"));
    QCOMPARE(list.at(1).deviceId, QStringLiteral("B_DEV"));

    // seq 0 accepted for A_DEV; stale seq for B_DEV does not affect A_DEV.
    QVERIFY(!manager.applyMessage(makeMessage(QStringLiteral("B_DEV"), MqttMessageType::Heartbeat, 2,
                                              MqttSource::Simulation, 90), 103));
    DeviceState a;
    DeviceState b;
    QVERIFY(manager.deviceState(QStringLiteral("A_DEV"), &a));
    QVERIFY(manager.deviceState(QStringLiteral("B_DEV"), &b));
    QCOMPARE(a.lastSeq, Q_INT64_C(0));
    QCOMPARE(a.source, MqttSource::Hardware);
    QCOMPARE(b.lastSeq, Q_INT64_C(3));
    QCOMPARE(a.lastMessageReceivedAt, Q_INT64_C(102));

    // A_DEV timed out at 102 + 5 = 107; B_DEV at 100 + 5 = 105.
    manager.checkHeartbeatTimeouts(105);
    QVERIFY(manager.deviceState(QStringLiteral("A_DEV"), &a));
    QVERIFY(manager.deviceState(QStringLiteral("B_DEV"), &b));
    QCOMPARE(a.heartbeatTimedOut, false);
    QCOMPARE(b.heartbeatTimedOut, true);
    manager.checkHeartbeatTimeouts(107);
    QVERIFY(manager.deviceState(QStringLiteral("A_DEV"), &a));
    QCOMPARE(a.heartbeatTimedOut, true);
}

void TestMqtt::clientBrokerIntegration()
{
    const QString host = QString::fromLocal8Bit(qgetenv("PLANTCARE_TEST_HOST"));
    const QString portText = QString::fromLocal8Bit(qgetenv("PLANTCARE_TEST_PORT"));
    if (host.isEmpty() || portText.isEmpty()) {
        QSKIP("PLANTCARE_TEST_HOST / PLANTCARE_TEST_PORT not set; broker integration test skipped");
    }
    bool portOk = false;
    const uint port = portText.toUInt(&portOk);
    QVERIFY2(portOk && port > 0 && port <= 65535, "invalid PLANTCARE_TEST_PORT");

    MqttClient client;
    client.setReconnectDelays(300, 1000);
    QSignalSpy stateSpy(&client, &MqttClient::connectionStateChanged);
    QSignalSpy subscribedSpy(&client, &MqttClient::subscribed);
    QSignalSpy messageSpy(&client, &MqttClient::messageParsed);
    QSignalSpy rejectedSpy(&client, &MqttClient::messageRejected);
    QSignalSpy errorSpy(&client, &MqttClient::errorOccurred);

    const QStringList filters = MqttProtocol::defaultSubscriptionFilters();
    for (const QString &filter : filters) {
        client.subscribeTopic(filter, 1);
    }
    QCOMPARE(client.desiredSubscriptions().size(), 5);
    QCOMPARE(client.state(), MqttClient::ConnectionState::Disconnected);

    const QString clientId = QStringLiteral("plantcare-unit-client-%1")
                                 .arg(QCoreApplication::applicationPid());
    client.connectToBroker(host, static_cast<quint16>(port), clientId);
    QTRY_VERIFY_WITH_TIMEOUT(client.isConnected(), 6000);
    QTRY_COMPARE_WITH_TIMEOUT(subscribedSpy.count(), 5, 6000);

    QStringList confirmed;
    for (int i = 0; i < subscribedSpy.count(); ++i) {
        confirmed << subscribedSpy.at(i).at(0).toString();
        QCOMPARE(subscribedSpy.at(i).at(1).toUInt(), 1u);
    }
    confirmed.sort();
    QStringList expected = filters;
    expected.sort();
    QCOMPARE(confirmed, expected);

    // Publish a valid hardware telemetry message through our MqttClient and
    // receive it through the same subscription (loopback via broker).
    // Hardware telemetry has temperature / air_humidity / light only and no soil_moisture.
    const QString dev = QStringLiteral("PLANT_HW_001");
    QJsonObject payload = hardwareTelemetryPayload();
    QJsonObject envelope = baseEnvelope(dev, QStringLiteral("telemetry"),
                                        QStringLiteral("hardware"), 101);
    envelope.insert(QStringLiteral("payload"), payload);
    const QByteArray bytes = compact(envelope);
    const qint32 pubId = client.publish(MqttProtocol::telemetryTopic(dev), bytes, 1, false);
    QVERIFY(pubId >= 0);
    QTRY_COMPARE_WITH_TIMEOUT(messageSpy.count(), 1, 5000);
    const MqttMessage received = messageSpy.at(0).at(0).value<MqttMessage>();
    QCOMPARE(received.deviceId, dev);
    QCOMPARE(received.type, MqttMessageType::Telemetry);
    QCOMPARE(received.source, MqttSource::Hardware);
    QCOMPARE(received.seq, Q_INT64_C(101));
    QCOMPARE(received.payload.value(QStringLiteral("temperature")).toDouble(), 26.5);
    QCOMPARE(received.payload.value(QStringLiteral("air_humidity")).toDouble(), 65.2);
    QCOMPARE(received.payload.value(QStringLiteral("light")).toInt(), 720);
    QVERIFY(!received.payload.contains(QStringLiteral("soil_moisture")));

    // Malformed JSON and topic/device mismatch must be rejected by the client.
    const qint32 badId = client.publish(MqttProtocol::telemetryTopic(dev),
                                        QByteArrayLiteral("{not-json"), 1, false);
    QVERIFY(badId >= 0);
    QTRY_COMPARE_WITH_TIMEOUT(rejectedSpy.count(), 1, 5000);
    QVERIFY(rejectedSpy.at(0).at(2).toString().contains(QStringLiteral("JSON 格式非法")));

    QJsonObject mismatch = baseEnvelope(dev, QStringLiteral("telemetry"),
                                        QStringLiteral("simulation"), 102);
    const qint32 mismatchId = client.publish(telemetryTopic(QStringLiteral("OTHER_DEV_002")),
                                             compact(mismatch), 1, false);
    QVERIFY(mismatchId >= 0);
    QTRY_COMPARE_WITH_TIMEOUT(rejectedSpy.count(), 2, 5000);
    QVERIFY(rejectedSpy.at(1).at(2).toString().contains(QStringLiteral("Topic 设备 ID 与消息体 device_id 不一致")));

    // P1-R: old "humidity" field must be rejected through the live client too.
    QJsonObject oldField = baseEnvelope(QStringLiteral("PLANT_SIM_001"), QStringLiteral("telemetry"),
                                        QStringLiteral("simulation"), 102);
    QJsonObject oldPayload;
    oldPayload.insert(QStringLiteral("temperature"), 25.0);
    oldPayload.insert(QStringLiteral("humidity"), 60.0);
    oldPayload.insert(QStringLiteral("soil_moisture"), 32.5);
    oldField.insert(QStringLiteral("payload"), oldPayload);
    const qint32 oldFieldId = client.publish(telemetryTopic(QStringLiteral("PLANT_SIM_001")),
                                             compact(oldField), 1, false);
    QVERIFY(oldFieldId >= 0);
    QTRY_COMPARE_WITH_TIMEOUT(rejectedSpy.count(), 3, 5000);
    QVERIFY(rejectedSpy.at(2).at(2).toString().contains(QStringLiteral("字段 humidity 已弃用")));
    QCOMPARE(messageSpy.count(), 1);

    // Unsubscribe removes one desired subscription.
    client.unsubscribeTopic(QStringLiteral("plantcare/v1/device/+/ack"));
    QCOMPARE(client.desiredSubscriptions().size(), 4);

    client.disconnectFromBroker();
    QTRY_COMPARE_WITH_TIMEOUT(client.state(), MqttClient::ConnectionState::Disconnected, 3000);
    QVERIFY(!client.isConnected());
    QVERIFY(stateSpy.count() >= 3);
}

QTEST_GUILESS_MAIN(TestMqtt)
#include "tst_mqtt.moc"
