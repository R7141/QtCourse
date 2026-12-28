#include "telemetryrecord.h"

#include "../mqtt/mqttmessage.h"

#include <cmath>

namespace PlantCare {

namespace {

const qint64 kMaxTimestampSec = Q_INT64_C(253402300799); // 9999-12-31T23:59:59Z
const qint64 kMaxSeq = Q_INT64_C(9007199254740991);      // 2^53 - 1

bool validateField(const QString &field, bool present, double value,
                   double minimum, double maximum, QString *error)
{
    if (!present) {
        return true;
    }
    if (!std::isfinite(value)) {
        *error = QStringLiteral("%1 必须为有限数值").arg(field);
        return false;
    }
    if (value < minimum || value > maximum) {
        *error = QStringLiteral("%1 超出允许范围 [%2, %3]")
                     .arg(field).arg(minimum).arg(maximum);
        return false;
    }
    return true;
}

} // namespace

TelemetryRecord telemetryRecordFromDeviceState(const DeviceState &state)
{
    TelemetryRecord record;
    record.deviceId = state.deviceId;
    record.source = state.source;
    record.timestamp = state.lastMessageTimestamp;
    record.seq = state.lastSeq;
    record.hasTemperature = state.hasTemperature;
    record.temperature = state.hasTemperature ? state.temperature : 0.0;
    record.hasAirHumidity = state.hasAirHumidity;
    record.airHumidity = state.hasAirHumidity ? state.airHumidity : 0.0;
    record.hasLight = state.hasLight;
    record.light = state.hasLight ? state.light : 0.0;
    record.hasSoilMoisture = state.hasSoilMoisture;
    record.soilMoisture = state.hasSoilMoisture ? state.soilMoisture : 0.0;
    return record;
}

QString validateTelemetryRecord(const TelemetryRecord &record)
{
    if (!isValidDeviceId(record.deviceId)) {
        return QStringLiteral("遥测记录的设备 ID 无效");
    }
    if (record.source != MqttSource::Hardware && record.source != MqttSource::Simulation) {
        return QStringLiteral("遥测记录的数据来源必须为 hardware 或 simulation");
    }
    if (record.timestamp < 0 || record.timestamp > kMaxTimestampSec) {
        return QStringLiteral("遥测记录的时间戳超出允许范围");
    }
    if (record.seq < 0 || record.seq > kMaxSeq) {
        return QStringLiteral("遥测记录的消息序号超出允许范围");
    }
    if (record.source == MqttSource::Hardware && record.hasSoilMoisture) {
        return QStringLiteral("source=hardware 的遥测不允许包含 soil_moisture（当前硬件无土壤湿度传感器）");
    }

    QString error;
    if (!validateField(QStringLiteral("temperature"), record.hasTemperature,
                       record.temperature, -40.0, 125.0, &error)) {
        return error;
    }
    if (!validateField(QStringLiteral("air_humidity"), record.hasAirHumidity,
                       record.airHumidity, 0.0, 100.0, &error)) {
        return error;
    }
    if (!validateField(QStringLiteral("light"), record.hasLight,
                       record.light, 0.0, 65535.0, &error)) {
        return error;
    }
    if (!validateField(QStringLiteral("soil_moisture"), record.hasSoilMoisture,
                       record.soilMoisture, 0.0, 100.0, &error)) {
        return error;
    }
    return QString();
}

} // namespace PlantCare
