#ifndef PLANCARE_DEVICE_STATE_H
#define PLANCARE_DEVICE_STATE_H

#include "../mqtt/mqttmessage.h"

#include <QMetaType>
#include <QString>

namespace PlantCare {

// Basic P1 device status, maintained per device_id from accepted MQTT messages.
// Times ending in "Timestamp" come from the message payload (Unix seconds);
// times ending in "ReceivedAt" come from the local clock when the message was
// accepted (also Unix seconds) and are used for heartbeat timeout checks so a
// device clock skew cannot keep a dead device "online".
struct DeviceState
{
    QString deviceId;
    MqttSource source = MqttSource::Simulation;

    bool online = false;            // updated by status / heartbeat / timeout
    bool hasStatus = false;         // at least one status message received
    bool hasHeartbeat = false;      // at least one heartbeat message received
    bool heartbeatTimedOut = false; // last heartbeat exceeded timeout

    qint64 lastSeq = -1;            // -1 means no message accepted yet
    QString lastMsgType;            // telemetry/status/heartbeat/ack/alarm

    qint64 lastMessageTimestamp = 0;    // envelope timestamp of latest accepted message
    qint64 lastMessageReceivedAt = 0;   // local receive time of latest accepted message
    qint64 lastHeartbeatTimestamp = 0;  // envelope timestamp of latest accepted heartbeat
    qint64 lastHeartbeatReceivedAt = 0; // local receive time of latest accepted heartbeat
    // Local receive time of the latest accepted telemetry message. Used by the
    // auto-irrigation policy to reject stale soil_moisture readings (a device
    // clock skew must not make stale data look fresh).
    qint64 lastTelemetryReceivedAt = 0;
    // Local receive time of the telemetry message that carried soil_moisture;
    // 0 when the latest telemetry had no soil_moisture field.
    qint64 lastSoilMoistureReceivedAt = 0;

    // Latest telemetry sensor values (P1-R). Each field has its own presence
    // flag so a missing field is shown as "no data" rather than 0 or another
    // field's value. Sensor values are refreshed from each accepted telemetry
    // message: fields absent from that message become unavailable. Non-telemetry
    // messages (status/heartbeat/ack/alarm) leave these values unchanged.
    //
    // hardware: temperature / air_humidity / light only (E53-IA1 has no soil
    //           moisture sensor; parser rejects soil_moisture for hardware)
    // simulation: may provide temperature / air_humidity / light / soil_moisture
    bool hasTemperature = false;
    double temperature = 0.0;       // degrees Celsius
    bool hasAirHumidity = false;
    double airHumidity = 0.0;       // relative air humidity %RH (field air_humidity)
    bool hasLight = false;
    double light = 0.0;             // illuminance lux
    bool hasSoilMoisture = false;
    double soilMoisture = 0.0;      // soil moisture % (independent from airHumidity)

    QString lastStatusDetail;       // e.g. "status: online", "heartbeat", "heartbeat timeout"
};

// "在线" / "超时" / "离线" / "未知" for UI display.
QString deviceOnlineLabel(const DeviceState &state);

} // namespace PlantCare

Q_DECLARE_METATYPE(PlantCare::DeviceState)

#endif // PLANCARE_DEVICE_STATE_H
