#ifndef PLANCARE_AUTO_IRRIGATION_POLICY_H
#define PLANCARE_AUTO_IRRIGATION_POLICY_H

#include "../models/devicestate.h"
#include "../models/thresholdconfig.h"
#include "irrigationcontrolservice.h"

#include <QMetaType>
#include <QObject>
#include <QSet>
#include <QString>

#include <functional>

class QTimer;

namespace PlantCare {

class DeviceStatusManager;

// Soil-moisture-only automatic irrigation policy (hysteresis control).
//
// Safety rules:
//  - disabled by default; only runs after the user explicitly enables it;
//  - only soil_moisture is used; air_humidity, temperature and light are never
//    consulted as a substitute;
//  - only devices with source=simulation are eligible (this stage);
//  - missing or stale soil_moisture never triggers;
//  - offline devices never trigger;
//  - at most one active irrigation command per device (enforced by the control
//    service, and the policy never triggers while a session is active);
//  - hysteresis: trigger below soilMoistureMin, then stay disarmed until a
//    fresh soil_moisture reading reaches soilMoistureMax;
//  - cooldown after a successful automatic irrigation;
//  - single-run duration is bounded by maxDurationSec;
//  - a failed/timed-out/cancelled automatic command locks the policy out and
//    stops automatic re-issuing until the user disables and re-enables it;
//  - if soil_moisture reaches the upper threshold while an automatic
//    irrigation is executing, an automatic stop command is sent through the
//    same MQTT command + ACK flow.
class AutoIrrigationPolicy : public QObject
{
    Q_OBJECT
public:
    explicit AutoIrrigationPolicy(IrrigationControlService *control,
                                  DeviceStatusManager *devices,
                                  QObject *parent = nullptr);

    void setEnabled(bool enabled);
    bool isEnabled() const { return m_enabled; }
    bool isLockedOut() const { return m_lockedOut; }
    bool isArmed() const { return m_armed; }

    void setThresholds(const CareThresholds &thresholds);
    CareThresholds thresholds() const { return m_thresholds; }

    void setTargetDeviceId(const QString &deviceId);
    QString targetDeviceId() const { return m_targetDeviceId; }

    void setAutoDurationSec(int seconds);
    int autoDurationSec() const { return m_autoDurationSec; }
    void setMaxDurationSec(int seconds);
    int maxDurationSec() const { return m_maxDurationSec; }
    void setCooldownSec(int seconds);
    int cooldownSec() const { return m_cooldownSec; }
    void setSoilMaxAgeSec(int seconds);
    int soilMaxAgeSec() const { return m_soilMaxAgeSec; }
    // MQTT/Broker connection gate set by MainWindow from MqttClient state.
    void setBrokerConnected(bool connected);
    bool isBrokerConnected() const { return m_brokerConnected; }

    QString stateText() const { return m_stateText; }
    qint64 cooldownUntilSec() const { return m_cooldownUntilSec; }

    // Test seams: deterministic clock and optional internal 500 ms timer.
    void setClock(const std::function<qint64()> &clock);
    void setEvaluationTimerEnabled(bool enabled);

public slots:
    // nowSec <= 0 uses the injected clock (or the local clock by default).
    void evaluate(qint64 nowSec = -1);

signals:
    void enabledChanged(bool enabled);
    void stateChanged(const QString &stateText);
    void autoIrrigationTriggered(const QString &deviceId, const QString &commandId);
    void autoIrrigationBlocked(const QString &reason);
    void logMessage(const QString &level, const QString &text);

private slots:
    void onSessionChanged(const PlantCare::IrrigationSession &session);

private:
    qint64 nowSec(qint64 overrideSec = -1) const;
    QString resolveDeviceId() const;
    void setStateText(const QString &text);
    bool evaluateTrigger(const DeviceState &state, const QString &deviceId, qint64 now);

    IrrigationControlService *m_control = nullptr;
    DeviceStatusManager *m_devices = nullptr;
    CareThresholds m_thresholds;
    bool m_enabled = false;
    bool m_armed = true;
    bool m_lockedOut = false;
    QString m_targetDeviceId;
    int m_autoDurationSec = 5;
    int m_maxDurationSec = 30;
    int m_cooldownSec = 10;
    int m_soilMaxAgeSec = 15;
    bool m_brokerConnected = true;
    qint64 m_cooldownUntilSec = 0;
    QSet<QString> m_handledTerminalCommands;
    QTimer *m_timer = nullptr;
    std::function<qint64()> m_clock;
    QString m_stateText;
};

} // namespace PlantCare

#endif // PLANCARE_AUTO_IRRIGATION_POLICY_H
