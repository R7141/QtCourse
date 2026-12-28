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

// Downlink irrigation command (msg_type=command, published by the desktop
// control service to plantcare/v1/device/{device_id}/command). It uses the
// same JSON envelope as all other PlantCare v1 messages.
struct IrrigationCommand
{
    QString deviceId;
    QString commandId;        // unique id used to correlate the ACK
    QString action;           // start / stop
    int durationSeconds = 0;  // 1..3600 for start; 0..3600 for stop
    QString mode;             // manual / automatic
    qint64 expiresAt = 0;     // Unix seconds; command must be executed before this
    qint64 timestamp = 0;
    qint64 seq = 0;
    MqttSource source = MqttSource::Simulation;
    QString topic;
    QJsonObject payload;
};

struct CommandParseResult
{
    bool ok = false;
    IrrigationCommand command;
    QString error;
};

// Validated payload of an irrigation control ACK. result is one of
// success / failed / rejected.
struct IrrigationAckPayload
{
    QString commandId;
    QString result;  // success / failed / rejected
    QString message;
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

    // Format rules shared by command/ACK payloads.
    // command_id: 1..64 chars of [A-Za-z0-9_.:-] starting alphanumeric.
    static bool isValidCommandId(const QString &commandId);
    // command action: start or stop; mode: manual or automatic.
    static bool isValidIrrigationAction(const QString &action);
    static bool isValidIrrigationMode(const QString &mode);

    // Parse and validate a downlink irrigation command. Uses the existing
    // envelope and the command topic plantcare/v1/device/{device_id}/command.
    // Only source=simulation is accepted in this stage (simulated devices
    // only). Does not check expiry against a clock; callers compare
    // command.expiresAt with the current time.
    static CommandParseResult parseCommandMessage(const QString &topic,
                                                  const QByteArray &payload);

    // Strict ACK payload validation used by the irrigation control service and
    // the simulator tests: command_id, result in {success, failed, rejected}
    // and a string message are required. (The generic envelope parser keeps
    // accepting legacy P1 ACKs such as result="accepted" so existing
    // P1/P1-R traffic remains parseable; those never confirm an irrigation
    // command.)
    static bool validateIrrigationAckPayload(const QJsonObject &payload,
                                             IrrigationAckPayload *out,
                                             QString *error);
};

} // namespace PlantCare

#endif // PLANCARE_MQTT_PROTOCOL_H
