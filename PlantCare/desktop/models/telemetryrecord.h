#ifndef PLANCARE_TELEMETRY_RECORD_H
#define PLANCARE_TELEMETRY_RECORD_H

#include "devicestate.h"

#include <QString>

namespace PlantCare {

// One valid archived telemetry message. Presence is tracked independently for
// every sensor field so an absent value is stored as SQL NULL and is never
// replaced by 0 or by another field (for example air_humidity must not become
// soil_moisture).
struct TelemetryRecord
{
    qint64 id = -1;
    QString deviceId;
    MqttSource source = MqttSource::Simulation;
    qint64 timestamp = 0; // raw MQTT envelope timestamp, Unix seconds
    qint64 seq = 0;

    bool hasTemperature = false;
    double temperature = 0.0;
    bool hasAirHumidity = false;
    double airHumidity = 0.0;
    bool hasLight = false;
    double light = 0.0;
    bool hasSoilMoisture = false;
    double soilMoisture = 0.0;

    QString receivedAt; // local insertion time, ISO-8601 text
};

// Converts the latest accepted telemetry state into an archive record.
TelemetryRecord telemetryRecordFromDeviceState(const DeviceState &state);

// Returns an empty string when valid, otherwise a Chinese error message.
// Rejects invalid identity/time/sequence values, non-finite or out-of-range
// sensor values, and hardware telemetry claiming soil_moisture.
QString validateTelemetryRecord(const TelemetryRecord &record);

} // namespace PlantCare

#endif // PLANCARE_TELEMETRY_RECORD_H
