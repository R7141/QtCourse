#ifndef PLANCARE_IRRIGATION_SIMULATOR_DEVICE_H
#define PLANCARE_IRRIGATION_SIMULATOR_DEVICE_H

#include "../../desktop/mqtt/mqttmessage.h"
#include "../../desktop/mqtt/mqttprotocol.h"

#include <QMetaType>
#include <QObject>
#include <QSet>
#include <QString>

#include <functional>

namespace PlantCare {

struct SimulatorAck
{
    QString deviceId;
    QString commandId;
    QString action;
    QString result;   // success / failed / rejected
    QString message;
    qint64 timestamp = 0;
    qint64 seq = 0;
};

// Core of the standalone simulated irrigation device (no network code here).
//
// It validates command expiry/duplicates, simulates a pump (start/stop/auto
// end after duration), supports fault injection (reject / fail), delayed ACK,
// offline/link-down state and emits clearly marked simulation ACKs. It never
// controls real hardware.
class IrrigationSimulatorDevice : public QObject
{
    Q_OBJECT
public:
    enum class FaultMode {
        None = 0,
        Fail,    // command is accepted then reported as execution failed
        Reject   // device rejects the command
    };

    explicit IrrigationSimulatorDevice(const QString &deviceId, QObject *parent = nullptr);

    QString deviceId() const { return m_deviceId; }

    void setFaultMode(FaultMode mode);
    FaultMode faultMode() const { return m_faultMode; }
    void setResponseDelayMs(int delayMs);
    int responseDelayMs() const { return m_responseDelayMs; }
    void setLinkUp(bool up);
    bool isLinkUp() const { return m_linkUp; }
    void setClock(const std::function<qint64()> &clock);

    qint64 nowSec() const;
    // Next outgoing envelope seq shared by ACK/status/heartbeat/telemetry so
    // the desktop DeviceStatusManager always sees a monotonic per-device seq.
    qint64 nextSeq();

    bool pumpRunning() const { return m_pumpRunning; }
    QString activeCommandId() const { return m_activeCommandId; }
    int activeDurationSec() const { return m_activeDurationSec; }
    int remainingSeconds() const;

    // Consumes one already protocol-parsed command. Returns true when the
    // command was handled (an ACK is scheduled/emitted); false when it was
    // ignored (offline, wrong device, duplicate command_id, malformed).
    bool handleCommand(const IrrigationCommand &command, QString *error = nullptr);
    void tick(qint64 nowSec);
    void tick();

signals:
    void ackReady(const PlantCare::SimulatorAck &ack);
    void pumpStateChanged(bool running, const QString &commandId, int durationSeconds);
    void logMessage(const QString &level, const QString &text);

private:
    void emitAck(const IrrigationCommand &command, const QString &result,
                 const QString &message);
    void log(const QString &level, const QString &text);

    QString m_deviceId;
    FaultMode m_faultMode = FaultMode::None;
    int m_responseDelayMs = 0;
    bool m_linkUp = true;
    std::function<qint64()> m_clock;
    qint64 m_seq = 0;

    bool m_pumpRunning = false;
    QString m_activeCommandId;
    int m_activeDurationSec = 0;
    qint64 m_startedAtSec = 0;
    QSet<QString> m_handledCommandIds;
};

} // namespace PlantCare

Q_DECLARE_METATYPE(PlantCare::SimulatorAck)

#endif // PLANCARE_IRRIGATION_SIMULATOR_DEVICE_H
