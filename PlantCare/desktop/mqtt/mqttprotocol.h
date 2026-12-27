#ifndef PLANCARE_MQTT_PROTOCOL_H
#define PLANCARE_MQTT_PROTOCOL_H

#include "mqttmessage.h"

#include <QByteArray>
#include <QString>
#include <QStringList>

namespace PlantCare {

struct MqttParseResult
{
    bool ok = false;
    MqttMessage message;
    QString error; // human readable reason when ok == false
};

// PlantCare MQTT v1 topic construction and JSON envelope validation.
// All methods are pure/static and never touch the network or UI.
class MqttProtocol
{
public:
    static const char *topicRoot();
    static const char *topicPrefix(); // "plantcare/v1"

    static QString deviceTopic(const QString &deviceId, const QString &suffix);
    static QString telemetryTopic(const QString &deviceId);
    static QString statusTopic(const QString &deviceId);
    static QString heartbeatTopic(const QString &deviceId);
    static QString commandTopic(const QString &deviceId);
    static QString ackTopic(const QString &deviceId);
    static QString systemAlarmTopic();

    // Wildcard filters the desktop client subscribes to in P1.
    static QStringList defaultSubscriptionFilters();

    // Parse and validate one incoming MQTT message.
    // Checks: JSON syntax, required envelope fields, field types, supported
    // msg_type, device_id format, topic format, topic/device_id consistency and
    // topic/msg_type consistency. For status messages payload.online must be a
    // JSON boolean. For telemetry (P1-R): deprecated "humidity" is rejected;
    // optional sensor fields temperature / air_humidity / light / soil_moisture
    // must be finite numbers in range; source=hardware must not contain
    // soil_moisture; missing soil_moisture is valid. Never logs or throws; on
    // failure ok == false and error is set.
    static MqttParseResult parseMessage(const QString &topic, const QByteArray &payload);
};

} // namespace PlantCare

#endif // PLANCARE_MQTT_PROTOCOL_H
