#ifndef PLANCARE_DISPLAY_UTILS_H
#define PLANCARE_DISPLAY_UTILS_H

#include "../models/devicestate.h"
#include "../mqtt/mqttclient.h"

#include <QDateTime>
#include <QList>
#include <QString>

namespace PlantCare {
namespace DisplayUtils {

inline QString connectionLabel(MqttClient::ConnectionState state)
{
    switch (state) {
    case MqttClient::ConnectionState::Disconnected: return QStringLiteral("未连接");
    case MqttClient::ConnectionState::Connecting: return QStringLiteral("连接中");
    case MqttClient::ConnectionState::Connected: return QStringLiteral("已连接");
    case MqttClient::ConnectionState::Reconnecting: return QStringLiteral("连接异常，等待重连");
    case MqttClient::ConnectionState::Error: return QStringLiteral("连接错误");
    }
    return QStringLiteral("未知");
}

inline QString connectionColor(MqttClient::ConnectionState state)
{
    switch (state) {
    case MqttClient::ConnectionState::Disconnected: return QStringLiteral("#6b7280");
    case MqttClient::ConnectionState::Connecting: return QStringLiteral("#d97706");
    case MqttClient::ConnectionState::Connected: return QStringLiteral("#2f8f4e");
    case MqttClient::ConnectionState::Reconnecting: return QStringLiteral("#c2410c");
    case MqttClient::ConnectionState::Error: return QStringLiteral("#c2410c");
    }
    return QStringLiteral("#6b7280");
}

inline QString formatUtc(qint64 epochSec, bool compact = false)
{
    if (epochSec <= 0) {
        return QStringLiteral("—");
    }
    const QDateTime dt = QDateTime::fromSecsSinceEpoch(epochSec, Qt::UTC);
    return dt.toString(compact ? QStringLiteral("MM-dd HH:mm")
                               : QStringLiteral("yyyy-MM-dd HH:mm:ss 'UTC'"));
}

inline QString sourceLabel(MqttSource source)
{
    return source == MqttSource::Hardware
        ? QStringLiteral("真实硬件（hardware）")
        : QStringLiteral("模拟设备（simulation）");
}

inline QString sourceShortLabel(MqttSource source)
{
    return source == MqttSource::Hardware
        ? QStringLiteral("实测硬件")
        : QStringLiteral("模拟数据");
}

inline QString onlineColor(const QString &label)
{
    if (label == QStringLiteral("在线")) {
        return QStringLiteral("#2f8f4e");
    }
    if (label == QStringLiteral("超时")) {
        return QStringLiteral("#c2410c");
    }
    return QStringLiteral("#6b7280");
}

// Missing sensor data is always shown as "暂无数据", never 0% and never filled
// from another sensor field (e.g. air_humidity must not become soil_moisture).
inline QString formatMetric(bool available, double value, int decimals, const QString &unit,
                            const QString &missing = QStringLiteral("暂无数据"))
{
    if (!available) {
        return missing;
    }
    return QStringLiteral("%1 %2").arg(QString::number(value, 'f', decimals), unit);
}

inline QString formatTemperature(bool available, double value)
{
    return formatMetric(available, value, 1, QStringLiteral("℃"));
}

inline QString formatAirHumidity(bool available, double value)
{
    return formatMetric(available, value, 1, QStringLiteral("%RH"));
}

inline QString formatLight(bool available, double value)
{
    return formatMetric(available, value, 0, QStringLiteral("lx"));
}

inline QString formatSoilMoisture(bool available, double value)
{
    return formatMetric(available, value, 1, QStringLiteral("%"));
}

inline QString formatTemperature(const DeviceState &state)
{
    return formatTemperature(state.hasTemperature, state.temperature);
}

inline QString formatAirHumidity(const DeviceState &state)
{
    return formatAirHumidity(state.hasAirHumidity, state.airHumidity);
}

inline QString formatLight(const DeviceState &state)
{
    return formatLight(state.hasLight, state.light);
}

inline QString formatSoilMoisture(const DeviceState &state)
{
    return formatSoilMoisture(state.hasSoilMoisture, state.soilMoisture);
}

enum class SensorField {
    Temperature,
    AirHumidity,
    Light,
    SoilMoisture
};

struct MetricSnapshot
{
    bool available = false;
    double value = 0.0;
    QString deviceId;
    MqttSource source = MqttSource::Simulation;
    qint64 timestamp = 0;
};

// Picks the most recently updated device that actually carries the requested
// field. Missing fields stay unavailable; soil moisture is never derived from
// air humidity.
inline MetricSnapshot latestMetric(const QList<DeviceState> &devices, SensorField field)
{
    MetricSnapshot best;
    bool found = false;
    for (const DeviceState &state : devices) {
        bool has = false;
        double value = 0.0;
        switch (field) {
        case SensorField::Temperature:
            has = state.hasTemperature;
            value = state.temperature;
            break;
        case SensorField::AirHumidity:
            has = state.hasAirHumidity;
            value = state.airHumidity;
            break;
        case SensorField::Light:
            has = state.hasLight;
            value = state.light;
            break;
        case SensorField::SoilMoisture:
            has = state.hasSoilMoisture;
            value = state.soilMoisture;
            break;
        }
        if (!has) {
            continue;
        }
        const bool prefer = !found
            || state.lastMessageTimestamp > best.timestamp
            || (state.lastMessageTimestamp == best.timestamp
                && state.source == MqttSource::Hardware
                && best.source != MqttSource::Hardware);
        if (prefer) {
            found = true;
            best.available = true;
            best.value = value;
            best.deviceId = state.deviceId;
            best.source = state.source;
            best.timestamp = state.lastMessageTimestamp;
        }
    }
    return best;
}

} // namespace DisplayUtils
} // namespace PlantCare

#endif // PLANCARE_DISPLAY_UTILS_H
