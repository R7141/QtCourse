#ifndef PLANCARE_WATER_SHORTAGE_ALARM_MONITOR_H
#define PLANCARE_WATER_SHORTAGE_ALARM_MONITOR_H

#include "../models/alarmrecord.h"
#include "../models/devicestate.h"
#include "../models/thresholdconfig.h"

#include <QObject>
#include <QString>
#include <QVector>

#include <functional>

class QTimer;

namespace PlantCare {

class DeviceStatusManager;

// Local drought (water shortage) alarm monitor based ONLY on soil_moisture.
//
// Rules:
//  - only soil_moisture is used (never air_humidity / temperature / light);
//  - only devices with source=simulation, online state, a present
//    soil_moisture reading and a fresh reading (<= soilMaxAgeSec, measured by
//    local receive time) can trigger or recover an alarm;
//  - missing / stale / offline / hardware data never triggers a drought
//    alarm and never falsely clears an active alarm (the active alarm is kept
//    with an explicit "cannot confirm recovery" status);
//  - hysteresis: trigger when soil_moisture < soilMoistureMin, recover when
//    soil_moisture >= soilMoistureMax (uses the persisted care thresholds);
//  - while MQTT is disconnected no new alarm is raised (waiting state);
//  - alarm records are emitted for persistence by the caller; no MQTT command
//    or MQTT alarm publication is performed here.
class WaterShortageAlarmMonitor : public QObject
{
    Q_OBJECT
public:
    explicit WaterShortageAlarmMonitor(DeviceStatusManager *devices,
                                       QObject *parent = nullptr);

    void setThresholds(const CareThresholds &thresholds);
    CareThresholds thresholds() const { return m_thresholds; }

    void setTargetDeviceId(const QString &deviceId);
    QString targetDeviceId() const { return m_targetDeviceId; }

    void setSoilMaxAgeSec(int seconds);
    int soilMaxAgeSec() const { return m_soilMaxAgeSec; }

    void setBrokerConnected(bool connected);
    bool isBrokerConnected() const { return m_brokerConnected; }

    bool isAlarmActive() const { return m_active; }
    QString activeAlarmDeviceId() const { return m_activeDeviceId; }
    QString statusText() const { return m_stateText; }

    // Restores the alarm state from persisted history (newest first) so an
    // active drought alarm survives an application restart and can later
    // produce a recovery record when fresh soil_moisture reaches the upper
    // threshold. Does not emit new records.
    void restoreFromHistory(const QVector<AlarmRecord> &records);

    // Test seams: deterministic clock and optional internal 500 ms timer.
    void setClock(const std::function<qint64()> &clock);
    void setEvaluationTimerEnabled(bool enabled);

public slots:
    // nowSec <= 0 uses the injected clock (or the local clock by default).
    void evaluate(qint64 nowSec = -1);

signals:
    void statusChanged(const QString &statusText);
    void alarmRecordCreated(const PlantCare::AlarmRecord &record);
    void logMessage(const QString &level, const QString &text);

private:
    qint64 nowSec(qint64 overrideSec = -1) const;
    QString resolveDeviceId() const;
    void setStateText(const QString &text);
    bool dataUsable(const DeviceState &state, const QString &deviceId, qint64 now,
                    QString *reason) const;
    AlarmRecord makeRecord(const QString &deviceId, const QString &event, const QString &level,
                           double soilMoisture, double threshold, const QString &message) const;

    DeviceStatusManager *m_devices = nullptr;
    CareThresholds m_thresholds;
    QString m_targetDeviceId;
    int m_soilMaxAgeSec = 15;
    bool m_brokerConnected = true;
    bool m_active = false;
    QString m_activeDeviceId;
    double m_activeSoilMoisture = 0.0;
    double m_activeLowThreshold = 0.0;
    QTimer *m_timer = nullptr;
    std::function<qint64()> m_clock;
    QString m_stateText;
};

} // namespace PlantCare

#endif // PLANCARE_WATER_SHORTAGE_ALARM_MONITOR_H
