#include "mqttmessage.h"

#include <QRegularExpression>

namespace PlantCare {

QString messageTypeToString(MqttMessageType type)
{
    switch (type) {
    case MqttMessageType::Telemetry: return QStringLiteral("telemetry");
    case MqttMessageType::Status: return QStringLiteral("status");
    case MqttMessageType::Heartbeat: return QStringLiteral("heartbeat");
    case MqttMessageType::Ack: return QStringLiteral("ack");
    case MqttMessageType::Alarm: return QStringLiteral("alarm");
    }
    return QStringLiteral("unknown");
}

bool messageTypeFromString(const QString &text, MqttMessageType *type)
{
    if (type == nullptr) {
        return false;
    }
    if (text == QLatin1String("telemetry")) {
        *type = MqttMessageType::Telemetry;
    } else if (text == QLatin1String("status")) {
        *type = MqttMessageType::Status;
    } else if (text == QLatin1String("heartbeat")) {
        *type = MqttMessageType::Heartbeat;
    } else if (text == QLatin1String("ack")) {
        *type = MqttMessageType::Ack;
    } else if (text == QLatin1String("alarm")) {
        *type = MqttMessageType::Alarm;
    } else {
        return false;
    }
    return true;
}

QString sourceToString(MqttSource source)
{
    return source == MqttSource::Hardware ? QStringLiteral("hardware")
                                          : QStringLiteral("simulation");
}

bool sourceFromString(const QString &text, MqttSource *source)
{
    if (source == nullptr) {
        return false;
    }
    if (text == QLatin1String("hardware")) {
        *source = MqttSource::Hardware;
        return true;
    }
    if (text == QLatin1String("simulation")) {
        *source = MqttSource::Simulation;
        return true;
    }
    return false;
}

bool isValidDeviceId(const QString &deviceId)
{
    static const QRegularExpression re(
        QStringLiteral("^[A-Za-z0-9][A-Za-z0-9_.-]{0,63}$"));
    return re.match(deviceId).hasMatch();
}

} // namespace PlantCare
