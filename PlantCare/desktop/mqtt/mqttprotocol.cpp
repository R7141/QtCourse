#include "mqttprotocol.h"

#include <QJsonDocument>
#include <QJsonParseError>
#include <QJsonValue>
#include <QRegularExpression>

#include <cmath>

namespace PlantCare {

namespace {

const qint64 kMaxTimestampSec = Q_INT64_C(253402300799); // 9999-12-31T23:59:59Z
const double kMaxSeq = 9007199254740991.0;               // 2^53 - 1, exact in JSON

// Telemetry payload ranges (P1-R). Fields are optional; when present they
// must be finite JSON numbers inside these ranges.
const double kTemperatureMinC = -40.0; // SHT30 operating range
const double kTemperatureMaxC = 125.0;
const double kHumidityMinPct = 0.0;
const double kHumidityMaxPct = 100.0;
const double kLightMinLux = 0.0;
const double kLightMaxLux = 65535.0;   // BH1750 full-scale range
const double kSoilMoistureMinPct = 0.0;
const double kSoilMoistureMaxPct = 100.0;

// Irrigation command / ACK protocol limits.
const double kIrrigationDurationMaxSec = 3600.0;
const int kIrrigationMessageMaxChars = 240;

bool isOneOf(const QString &value, const QStringList &allowed)
{
    return allowed.contains(value);
}

bool readInteger(const QJsonValue &value, double minValue, double maxValue,
                 qint64 *out, QString *error, const QString &fieldName)
{
    if (!value.isDouble()) {
        *error = QStringLiteral("%1 必须为整数").arg(fieldName);
        return false;
    }
    const double number = value.toDouble();
    if (!std::isfinite(number) || std::floor(number) != number) {
        *error = QStringLiteral("%1 必须为整数").arg(fieldName);
        return false;
    }
    if (number < minValue || number > maxValue) {
        *error = QStringLiteral("%1 超出允许范围").arg(fieldName);
        return false;
    }
    *out = static_cast<qint64>(number);
    return true;
}

bool validateOptionalSensorNumber(const QJsonObject &payload, const QString &field,
                                  double minValue, double maxValue, QString *error)
{
    if (!payload.contains(field)) {
        return true; // absent means "no data"; never filled from another field
    }
    const QJsonValue value = payload.value(field);
    if (!value.isDouble()) {
        *error = QStringLiteral("payload.%1 必须为数值").arg(field);
        return false;
    }
    const double number = value.toDouble();
    if (!std::isfinite(number)) {
        *error = QStringLiteral("payload.%1 必须为有限数值").arg(field);
        return false;
    }
    if (number < minValue || number > maxValue) {
        *error = QStringLiteral("payload.%1 超出允许范围 [%2, %3]")
                     .arg(field).arg(minValue).arg(maxValue);
        return false;
    }
    return true;
}

bool validateTelemetryPayload(const QJsonObject &payload, MqttSource source, QString *error)
{
    // P1-R: "humidity" was ambiguous and is no longer accepted. Air humidity
    // must be sent as "air_humidity"; "soil_moisture" only means soil moisture.
    if (payload.contains(QStringLiteral("humidity"))) {
        *error = QStringLiteral("字段 humidity 已弃用，请使用 air_humidity（空气湿度）；soil_moisture 仅表示土壤湿度");
        return false;
    }

    // E53-IA1 has no soil moisture sensor: hardware telemetry must not claim it.
    if (source == MqttSource::Hardware && payload.contains(QStringLiteral("soil_moisture"))) {
        *error = QStringLiteral("source=hardware 的遥测不允许包含 soil_moisture（当前硬件无土壤湿度传感器）");
        return false;
    }

    if (!validateOptionalSensorNumber(payload, QStringLiteral("temperature"),
                                      kTemperatureMinC, kTemperatureMaxC, error)) {
        return false;
    }
    if (!validateOptionalSensorNumber(payload, QStringLiteral("air_humidity"),
                                      kHumidityMinPct, kHumidityMaxPct, error)) {
        return false;
    }
    if (!validateOptionalSensorNumber(payload, QStringLiteral("light"),
                                      kLightMinLux, kLightMaxLux, error)) {
        return false;
    }
    if (!validateOptionalSensorNumber(payload, QStringLiteral("soil_moisture"),
                                      kSoilMoistureMinPct, kSoilMoistureMaxPct, error)) {
        return false;
    }
    return true;
}

bool isDeviceTopicSuffixSupported(const QString &suffix)
{
    return suffix == QLatin1String("telemetry")
        || suffix == QLatin1String("status")
        || suffix == QLatin1String("heartbeat")
        || suffix == QLatin1String("ack");
}

} // namespace

const char *MqttProtocol::topicRoot()
{
    return "plantcare/v1/";
}

const char *MqttProtocol::topicPrefix()
{
    return "plantcare/v1";
}

QString MqttProtocol::deviceTopic(const QString &deviceId, const QString &suffix)
{
    return QStringLiteral("%1/device/%2/%3")
        .arg(QString::fromLatin1(topicPrefix()), deviceId, suffix);
}

QString MqttProtocol::telemetryTopic(const QString &deviceId)
{
    return deviceTopic(deviceId, QStringLiteral("telemetry"));
}

QString MqttProtocol::statusTopic(const QString &deviceId)
{
    return deviceTopic(deviceId, QStringLiteral("status"));
}

QString MqttProtocol::heartbeatTopic(const QString &deviceId)
{
    return deviceTopic(deviceId, QStringLiteral("heartbeat"));
}

QString MqttProtocol::commandTopic(const QString &deviceId)
{
    return deviceTopic(deviceId, QStringLiteral("command"));
}

QString MqttProtocol::ackTopic(const QString &deviceId)
{
    return deviceTopic(deviceId, QStringLiteral("ack"));
}

QString MqttProtocol::systemAlarmTopic()
{
    return QStringLiteral("%1/system/alarm").arg(QString::fromLatin1(topicPrefix()));
}

QStringList MqttProtocol::defaultSubscriptionFilters()
{
    const QString prefix = QStringLiteral("%1/device/+/").arg(QString::fromLatin1(topicPrefix()));
    return QStringList()
        << prefix + QStringLiteral("telemetry")
        << prefix + QStringLiteral("status")
        << prefix + QStringLiteral("heartbeat")
        << prefix + QStringLiteral("ack")
        << systemAlarmTopic();
}

MqttParseResult MqttProtocol::parseMessage(const QString &topic, const QByteArray &payload)
{
    MqttParseResult result;

    // 1) JSON syntax and top-level object.
    QJsonParseError parseError;
    const QJsonDocument document = QJsonDocument::fromJson(payload, &parseError);
    if (parseError.error != QJsonParseError::NoError) {
        result.error = QStringLiteral("JSON 格式非法: %1").arg(parseError.errorString());
        return result;
    }
    if (!document.isObject()) {
        result.error = QStringLiteral("JSON 顶层必须为对象");
        return result;
    }
    const QJsonObject object = document.object();

    // 2) Required envelope fields.
    const QStringList requiredFields = {
        QStringLiteral("device_id"), QStringLiteral("msg_type"),
        QStringLiteral("timestamp"), QStringLiteral("seq"),
        QStringLiteral("source"), QStringLiteral("payload")
    };
    for (const QString &field : requiredFields) {
        if (!object.contains(field)) {
            result.error = QStringLiteral("缺少必需字段: %1").arg(field);
            return result;
        }
    }

    // 3) device_id.
    const QJsonValue deviceValue = object.value(QStringLiteral("device_id"));
    if (!deviceValue.isString()) {
        result.error = QStringLiteral("device_id 必须为字符串");
        return result;
    }
    const QString deviceId = deviceValue.toString();
    if (!isValidDeviceId(deviceId)) {
        result.error = QStringLiteral("device_id 无效: \"%1\"").arg(deviceId);
        return result;
    }

    // 4) msg_type (must be one of the supported types).
    const QJsonValue typeValue = object.value(QStringLiteral("msg_type"));
    if (!typeValue.isString()) {
        result.error = QStringLiteral("msg_type 必须为字符串");
        return result;
    }
    const QString msgTypeText = typeValue.toString();
    MqttMessageType messageType = MqttMessageType::Telemetry;
    if (!messageTypeFromString(msgTypeText, &messageType)) {
        result.error = QStringLiteral("不支持的消息类型: \"%1\"").arg(msgTypeText);
        return result;
    }

    // 5) timestamp and seq (integer JSON numbers, never booleans/strings/floats).
    qint64 timestamp = 0;
    if (!readInteger(object.value(QStringLiteral("timestamp")), 0.0,
                     static_cast<double>(kMaxTimestampSec), &timestamp, &result.error,
                     QStringLiteral("timestamp"))) {
        return result;
    }
    qint64 seq = 0;
    if (!readInteger(object.value(QStringLiteral("seq")), 0.0, kMaxSeq, &seq,
                     &result.error, QStringLiteral("seq"))) {
        return result;
    }

    // 6) source.
    const QJsonValue sourceValue = object.value(QStringLiteral("source"));
    if (!sourceValue.isString()) {
        result.error = QStringLiteral("source 必须为字符串");
        return result;
    }
    MqttSource source = MqttSource::Simulation;
    if (!sourceFromString(sourceValue.toString(), &source)) {
        result.error = QStringLiteral("source 必须为 hardware 或 simulation，当前为 \"%1\"")
                           .arg(sourceValue.toString());
        return result;
    }

    // 7) payload object.
    const QJsonValue payloadValue = object.value(QStringLiteral("payload"));
    if (!payloadValue.isObject()) {
        result.error = QStringLiteral("payload 必须为 JSON 对象");
        return result;
    }
    const QJsonObject payloadObject = payloadValue.toObject();

    // 8) Topic format and topic <-> message consistency.
    const QString alarmTopic = systemAlarmTopic();
    if (topic == alarmTopic) {
        if (messageType != MqttMessageType::Alarm) {
            result.error = QStringLiteral("系统告警 Topic 仅允许 msg_type=alarm，当前为 \"%1\"")
                               .arg(msgTypeText);
            return result;
        }
    } else if (topic.startsWith(QStringLiteral("%1/device/").arg(QString::fromLatin1(topicPrefix())))) {
        const QString remainder = topic.mid(
            QStringLiteral("%1/device/").arg(QString::fromLatin1(topicPrefix())).size());
        const QStringList parts = remainder.split(QLatin1Char('/'));
        if (parts.size() != 2) {
            result.error = QStringLiteral("Topic 格式非法: \"%1\"").arg(topic);
            return result;
        }
        const QString topicDeviceId = parts.at(0);
        const QString topicSuffix = parts.at(1);
        if (!isValidDeviceId(topicDeviceId)) {
            result.error = QStringLiteral("Topic 设备 ID 无效: \"%1\"").arg(topicDeviceId);
            return result;
        }
        if (topicSuffix == QLatin1String("command")) {
            result.error = QStringLiteral("command 为下行 Topic，P1 客户端不接受入站命令");
            return result;
        }
        if (!isDeviceTopicSuffixSupported(topicSuffix)) {
            result.error = QStringLiteral("Topic 不在允许的订阅范围: \"%1\"").arg(topic);
            return result;
        }
        if (topicSuffix != msgTypeText) {
            result.error = QStringLiteral("Topic 消息类型与 msg_type 不一致（Topic: %1，msg_type: %2）")
                               .arg(topicSuffix, msgTypeText);
            return result;
        }
        if (topicDeviceId != deviceId) {
            result.error = QStringLiteral("Topic 设备 ID 与消息体 device_id 不一致（Topic: %1，消息体: %2）")
                               .arg(topicDeviceId, deviceId);
            return result;
        }
    } else {
        result.error = QStringLiteral("Topic 不在 PlantCare v1 协议范围: \"%1\"").arg(topic);
        return result;
    }

    // 9) Type specific payload validation required for P1/P1-R handling.
    if (messageType == MqttMessageType::Status) {
        const QJsonValue onlineValue = payloadObject.value(QStringLiteral("online"));
        if (!onlineValue.isBool()) {
            result.error = QStringLiteral("status.payload.online 缺失或不是布尔值");
            return result;
        }
    } else if (messageType == MqttMessageType::Telemetry) {
        if (!validateTelemetryPayload(payloadObject, source, &result.error)) {
            return result;
        }
    }

    result.message.deviceId = deviceId;
    result.message.type = messageType;
    result.message.timestamp = timestamp;
    result.message.seq = seq;
    result.message.source = source;
    result.message.payload = payloadObject;
    result.message.topic = topic;
    result.ok = true;
    return result;
}

bool MqttProtocol::isValidCommandId(const QString &commandId)
{
    static const QRegularExpression re(
        QStringLiteral("^[A-Za-z0-9][A-Za-z0-9_.:-]{0,63}$"));
    return re.match(commandId).hasMatch();
}

bool MqttProtocol::isValidIrrigationAction(const QString &action)
{
    return action == QLatin1String("start") || action == QLatin1String("stop");
}

bool MqttProtocol::isValidIrrigationMode(const QString &mode)
{
    return mode == QLatin1String("manual") || mode == QLatin1String("automatic");
}

CommandParseResult MqttProtocol::parseCommandMessage(const QString &topic,
                                                      const QByteArray &payload)
{
    CommandParseResult result;

    QJsonParseError parseError;
    const QJsonDocument document = QJsonDocument::fromJson(payload, &parseError);
    if (parseError.error != QJsonParseError::NoError) {
        result.error = QStringLiteral("JSON 格式非法: %1").arg(parseError.errorString());
        return result;
    }
    if (!document.isObject()) {
        result.error = QStringLiteral("JSON 顶层必须为对象");
        return result;
    }
    const QJsonObject object = document.object();

    const QStringList requiredFields = {
        QStringLiteral("device_id"), QStringLiteral("msg_type"),
        QStringLiteral("timestamp"), QStringLiteral("seq"),
        QStringLiteral("source"), QStringLiteral("payload")
    };
    for (const QString &field : requiredFields) {
        if (!object.contains(field)) {
            result.error = QStringLiteral("缺少必需字段: %1").arg(field);
            return result;
        }
    }

    const QJsonValue deviceValue = object.value(QStringLiteral("device_id"));
    if (!deviceValue.isString()) {
        result.error = QStringLiteral("device_id 必须为字符串");
        return result;
    }
    const QString deviceId = deviceValue.toString();
    if (!isValidDeviceId(deviceId)) {
        result.error = QStringLiteral("device_id 无效: \"%1\"").arg(deviceId);
        return result;
    }

    const QJsonValue typeValue = object.value(QStringLiteral("msg_type"));
    if (!typeValue.isString()) {
        result.error = QStringLiteral("msg_type 必须为字符串");
        return result;
    }
    if (typeValue.toString() != QLatin1String("command")) {
        result.error = QStringLiteral("msg_type 必须为 command，当前为 \"%1\"")
                           .arg(typeValue.toString());
        return result;
    }

    qint64 timestamp = 0;
    if (!readInteger(object.value(QStringLiteral("timestamp")), 0.0,
                     static_cast<double>(kMaxTimestampSec), &timestamp, &result.error,
                     QStringLiteral("timestamp"))) {
        return result;
    }
    qint64 seq = 0;
    if (!readInteger(object.value(QStringLiteral("seq")), 0.0, kMaxSeq, &seq,
                     &result.error, QStringLiteral("seq"))) {
        return result;
    }

    const QJsonValue sourceValue = object.value(QStringLiteral("source"));
    if (!sourceValue.isString()) {
        result.error = QStringLiteral("source 必须为字符串");
        return result;
    }
    MqttSource source = MqttSource::Simulation;
    if (!sourceFromString(sourceValue.toString(), &source)) {
        result.error = QStringLiteral("source 必须为 hardware 或 simulation，当前为 \"%1\"")
                           .arg(sourceValue.toString());
        return result;
    }
    if (source != MqttSource::Simulation) {
        result.error = QStringLiteral("模拟灌溉命令 source 必须为 simulation（当前为 hardware，仅允许模拟设备执行）");
        return result;
    }

    const QJsonValue payloadValue = object.value(QStringLiteral("payload"));
    if (!payloadValue.isObject()) {
        result.error = QStringLiteral("payload 必须为 JSON 对象");
        return result;
    }
    const QJsonObject payloadObject = payloadValue.toObject();

    // Topic must be exactly the downlink command topic for this device.
    const QString prefix = QStringLiteral("%1/device/").arg(QString::fromLatin1(topicPrefix()));
    if (!topic.startsWith(prefix)) {
        result.error = QStringLiteral("命令 Topic 不在 PlantCare v1 设备范围: \"%1\"").arg(topic);
        return result;
    }
    const QStringList parts = topic.mid(prefix.size()).split(QLatin1Char('/'));
    if (parts.size() != 2 || parts.at(1) != QLatin1String("command")) {
        result.error = QStringLiteral("命令 Topic 格式非法（需为 plantcare/v1/device/{device_id}/command）: \"%1\"")
                           .arg(topic);
        return result;
    }
    if (!isValidDeviceId(parts.at(0))) {
        result.error = QStringLiteral("命令 Topic 设备 ID 无效: \"%1\"").arg(parts.at(0));
        return result;
    }
    if (parts.at(0) != deviceId) {
        result.error = QStringLiteral("Topic 设备 ID 与消息体 device_id 不一致（Topic: %1，消息体: %2）")
                           .arg(parts.at(0), deviceId);
        return result;
    }

    const QJsonValue commandIdValue = payloadObject.value(QStringLiteral("command_id"));
    if (!commandIdValue.isString()) {
        result.error = QStringLiteral("payload.command_id 缺失或不是字符串");
        return result;
    }
    const QString commandId = commandIdValue.toString();
    if (!isValidCommandId(commandId)) {
        result.error = QStringLiteral("payload.command_id 格式无效: \"%1\"").arg(commandId);
        return result;
    }

    const QJsonValue actionValue = payloadObject.value(QStringLiteral("action"));
    if (!actionValue.isString()) {
        result.error = QStringLiteral("payload.action 缺失或不是字符串");
        return result;
    }
    const QString action = actionValue.toString();
    if (!isValidIrrigationAction(action)) {
        result.error = QStringLiteral("payload.action 必须为 start 或 stop，当前为 \"%1\"")
                           .arg(action);
        return result;
    }

    qint64 duration = 0;
    if (!readInteger(payloadObject.value(QStringLiteral("duration")), 0.0,
                     kIrrigationDurationMaxSec, &duration, &result.error,
                     QStringLiteral("payload.duration"))) {
        return result;
    }
    if (action == QLatin1String("start") && duration < 1) {
        result.error = QStringLiteral("start 命令 payload.duration 必须为 1~3600 秒");
        return result;
    }

    const QJsonValue modeValue = payloadObject.value(QStringLiteral("mode"));
    if (!modeValue.isString()) {
        result.error = QStringLiteral("payload.mode 缺失或不是字符串");
        return result;
    }
    const QString mode = modeValue.toString();
    if (!isValidIrrigationMode(mode)) {
        result.error = QStringLiteral("payload.mode 必须为 manual 或 automatic，当前为 \"%1\"")
                           .arg(mode);
        return result;
    }

    qint64 expiresAt = 0;
    if (!readInteger(payloadObject.value(QStringLiteral("expires_at")), 1.0,
                     static_cast<double>(kMaxTimestampSec), &expiresAt, &result.error,
                     QStringLiteral("payload.expires_at"))) {
        return result;
    }

    result.command.deviceId = deviceId;
    result.command.commandId = commandId;
    result.command.action = action;
    result.command.durationSeconds = static_cast<int>(duration);
    result.command.mode = mode;
    result.command.expiresAt = expiresAt;
    result.command.timestamp = timestamp;
    result.command.seq = seq;
    result.command.source = source;
    result.command.topic = topic;
    result.command.payload = payloadObject;
    result.ok = true;
    return result;
}

bool MqttProtocol::validateIrrigationAckPayload(const QJsonObject &payload,
                                                IrrigationAckPayload *out,
                                                QString *error)
{
    const QJsonValue commandIdValue = payload.value(QStringLiteral("command_id"));
    if (!commandIdValue.isString() || !isValidCommandId(commandIdValue.toString())) {
        if (error != nullptr) {
            *error = QStringLiteral("ACK payload.command_id 缺失或格式非法");
        }
        return false;
    }
    const QJsonValue resultValue = payload.value(QStringLiteral("result"));
    if (!resultValue.isString()) {
        if (error != nullptr) {
            *error = QStringLiteral("ACK payload.result 缺失或不是字符串");
        }
        return false;
    }
    const QString ackResult = resultValue.toString();
    if (!isOneOf(ackResult, QStringList() << QStringLiteral("success")
                                         << QStringLiteral("failed")
                                         << QStringLiteral("rejected"))) {
        if (error != nullptr) {
            *error = QStringLiteral("ACK payload.result 必须为 success、failed 或 rejected，当前为 \"%1\"")
                         .arg(ackResult);
        }
        return false;
    }
    const QJsonValue messageValue = payload.value(QStringLiteral("message"));
    if (!messageValue.isString()) {
        if (error != nullptr) {
            *error = QStringLiteral("ACK payload.message 缺失或不是字符串");
        }
        return false;
    }
    const QString message = messageValue.toString();
    if (message.size() > kIrrigationMessageMaxChars) {
        if (error != nullptr) {
            *error = QStringLiteral("ACK payload.message 超过 %1 个字符").arg(kIrrigationMessageMaxChars);
        }
        return false;
    }
    if (out != nullptr) {
        out->commandId = commandIdValue.toString();
        out->result = ackResult;
        out->message = message;
    }
    if (error != nullptr) {
        error->clear();
    }
    return true;
}

} // namespace PlantCare
