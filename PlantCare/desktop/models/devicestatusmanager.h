#ifndef PLANCARE_DEVICE_STATUS_MANAGER_H
#define PLANCARE_DEVICE_STATUS_MANAGER_H

#include "devicestate.h"

#include <QHash>
#include <QList>
#include <QObject>
#include <QString>

class QTimer;

namespace PlantCare {

// Maintains basic per-device status using a non-blocking QTimer.
//
// Rules (P1):
//  - Every accepted envelope carries a per-device monotonic `seq`. A message
//    with seq <= lastSeq is ignored for state updates (stale/duplicate).
//  - `status` updates online from payload.online (bool).
//  - `heartbeat` records the heartbeat time and marks the device online.
//  - `telemetry` / `ack` / `alarm` record latest message metadata but do not
//    change online/heartbeat state.
//  - When an online device with at least one heartbeat has not sent a heartbeat
//    for heartbeatTimeoutSec seconds (measured by local receive time), it is
//    marked heartbeatTimedOut and offline; a later heartbeat or status online
//    clears the timeout flag. A status online with an already stale heartbeat
//    will be timed out again on the next check.
class DeviceStatusManager : public QObject
{
    Q_OBJECT
public:
    explicit DeviceStatusManager(int heartbeatTimeoutSec = 30, QObject *parent = nullptr);

    int heartbeatTimeoutSec() const;
    void setHeartbeatTimeoutSec(int seconds);

    // Apply one parsed message. receivedAtSec <= 0 means "now".
    // Returns false (and emits staleMessageIgnored) when the message seq is
    // not newer than the stored seq for the same device.
    bool applyMessage(const MqttMessage &message, qint64 receivedAtSec = -1);

    // Check all devices for heartbeat timeout. nowSec <= 0 means "now".
    // Public so tests can drive it deterministically; the internal QTimer
    // calls it once per second.
    void checkHeartbeatTimeouts(qint64 nowSec = -1);

    QList<DeviceState> devices() const; // sorted by deviceId
    bool deviceState(const QString &deviceId, DeviceState *out = nullptr) const;
    int deviceCount() const;
    void clear();

signals:
    void deviceStateChanged(const PlantCare::DeviceState &state, const QString &reason);
    void staleMessageIgnored(const QString &deviceId, qint64 seq, qint64 lastSeq);
    void heartbeatTimedOut(const QString &deviceId);

private:
    QHash<QString, DeviceState> m_states;
    QTimer *m_timer = nullptr;
    int m_timeoutSec = 30;
};

} // namespace PlantCare

#endif // PLANCARE_DEVICE_STATUS_MANAGER_H
