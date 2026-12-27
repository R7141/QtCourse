#ifndef PLANCARE_MQTT_MESSAGE_H
#define PLANCARE_MQTT_MESSAGE_H

#include <QJsonObject>
#include <QMetaType>
#include <QString>

namespace PlantCare {

// Message types supported by the P1 MQTT protocol.
enum class MqttMessageType {
    Telemetry,
    Status,
    Heartbeat,
    Ack,
    Alarm
};

// Data provenance. P1 protocol only allows these two values.
enum class MqttSource {
    Hardware,
    Simulation
};

QString messageTypeToString(MqttMessageType type);
bool messageTypeFromString(const QString &text, MqttMessageType *type);

QString sourceToString(MqttSource source);
bool sourceFromString(const QString &text, MqttSource *source);

// Device IDs accepted by the protocol: 1..64 chars of [A-Za-z0-9_.-],
// starting with an alphanumeric character (no '/', '+', '#' or whitespace).
bool isValidDeviceId(const QString &deviceId);

// Parsed PlantCare protocol envelope. Only produced by MqttProtocol after all
// envelope checks (and topic consistency checks) have passed.
struct MqttMessage
{
    QString deviceId;
    MqttMessageType type = MqttMessageType::Telemetry;
    qint64 timestamp = 0;          // Unix epoch seconds (from payload)
    qint64 seq = 0;                // per-device monotonic message sequence
    MqttSource source = MqttSource::Simulation;
    QJsonObject payload;
    QString topic;                 // topic the message was received on
};

} // namespace PlantCare

Q_DECLARE_METATYPE(PlantCare::MqttMessage)

#endif // PLANCARE_MQTT_MESSAGE_H
