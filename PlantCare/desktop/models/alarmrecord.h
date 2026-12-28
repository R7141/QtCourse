#ifndef PLANCARE_ALARM_RECORD_H
#define PLANCARE_ALARM_RECORD_H

#include <QMetaType>
#include <QString>

namespace PlantCare {

// Persisted alarm record (SQLite schema v3, table alarm_records).
// The same structure is also used as the in-memory event before persistence
// for the irrigation page drought label, home page recent alarms and logs.
//
// alarmType:
//   "water_shortage"  locally computed drought alarm from soil_moisture
//                     (source=simulation only, hysteresis low->trigger / high->recover)
//   "mqtt_alarm"      external MQTT alarm received on plantcare/v1/system/alarm
// event: "triggered" or "recovered" (mqtt_alarm only uses "triggered").
// level: "info", "warning" or "critical".
// source: "hardware" or "simulation".
// soilMoisture / threshold are present for water_shortage records only.
struct AlarmRecord
{
    qint64 id = -1;
    QString timestamp;      // local time yyyy-MM-dd HH:mm:ss
    QString deviceId;
    QString alarmType;      // water_shortage / mqtt_alarm
    QString event;          // triggered / recovered
    QString level;          // info / warning / critical
    QString source;         // hardware / simulation
    bool hasSoilMoisture = false;
    double soilMoisture = 0.0; // percent [0,100]
    bool hasThreshold = false;
    double threshold = 0.0;    // percent [0,100] (trigger=lower limit, recovery=upper limit)
    QString message;
    QString createdAt;      // local insertion time ISO-8601 with ms
};

// Returns an empty string when valid, otherwise a Chinese error message.
QString validateAlarmRecord(const AlarmRecord &record);

} // namespace PlantCare

Q_DECLARE_METATYPE(PlantCare::AlarmRecord)

#endif // PLANCARE_ALARM_RECORD_H
