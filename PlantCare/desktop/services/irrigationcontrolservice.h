#ifndef PLANCARE_IRRIGATION_CONTROL_SERVICE_H
#define PLANCARE_IRRIGATION_CONTROL_SERVICE_H

#include "irrigationpublisher.h"
#include "../models/irrigationrecord.h"
#include "../mqtt/mqttmessage.h"

#include <QHash>
#include <QList>
#include <QMetaType>
#include <QObject>
#include <QSet>
#include <QString>

class QTimer;

namespace PlantCare {

class DeviceStatusManager;
class IrrigationRepository;

enum class IrrigationAction {
    Start = 0,
    Stop
};

enum class IrrigationMode {
    Manual = 0,
    Automatic
};

// Clear command lifecycle states required by the irrigation task:
//   PendingSend  待发送  (command created, not yet handed to MQTT)
//   WaitingAck   等待应答 (published, waiting for matching ACK)
//   Executing    执行中  (start ACK success, simulated duration running)
//   Succeeded    成功    (completion / stop ACK success)
//   Failed       失败    (publish failure, ACK failed or ACK rejected)
//   TimedOut     超时    (no ACK before the timeout; device state unknown)
//   Cancelled    已取消  (pending command cancelled before any ACK)
enum class IrrigationCommandState {
    PendingSend = 0,
    WaitingAck,
    Executing,
    Succeeded,
    Failed,
    TimedOut,
    Cancelled
};

QString irrigationActionToString(IrrigationAction action);
bool irrigationActionFromString(const QString &text, IrrigationAction *out);
QString irrigationModeToString(IrrigationMode mode);
bool irrigationModeFromString(const QString &text, IrrigationMode *out);
QString irrigationCommandStateToString(IrrigationCommandState state);
QString irrigationCommandStateLabel(IrrigationCommandState state); // Chinese UI label
QString irrigationModeLabel(IrrigationMode mode);                 // 手动 / 自动

// Latest per-device irrigation session (command lifecycle + result details).
struct IrrigationSession
{
    QString deviceId;
    QString startCommandId;   // command_id of the start command of this session
    QString activeCommandId;  // command_id currently expected by the ACK timer
    QString lastCommandId;    // most recently published command_id
    IrrigationAction activeAction = IrrigationAction::Start;
    IrrigationMode mode = IrrigationMode::Manual;
    IrrigationCommandState state = IrrigationCommandState::PendingSend;
    int durationSeconds = 0;
    int remainingSeconds = 0;
    qint64 expiresAt = 0;
    qint64 startedAtSec = 0;  // start ACK success time (local Unix seconds)
    qint64 ackAtSec = 0;
    qint64 finishedAtSec = 0;
    qint64 seq = 0;           // seq of the active command
    QString ackResult;        // "", success, failed, rejected, timeout, publish_failed, cancelled
    QString message;          // human readable detail shown in the UI

    bool isTerminal() const
    {
        return state == IrrigationCommandState::Succeeded
            || state == IrrigationCommandState::Failed
            || state == IrrigationCommandState::TimedOut
            || state == IrrigationCommandState::Cancelled;
    }
    bool isActive() const { return !isTerminal(); }
};

// Independent irrigation control service.
//
//  - receives manual/automatic start/stop requests (never called from MQTT
//    directly; UI and auto policy only call the public request methods);
//  - validates device id, online state, simulation capability, duration and
//    per-device command conflicts;
//  - generates unique command_id and per-device monotonic seq values;
//  - publishes irrigation commands as PlantCare v1 JSON envelopes on
//    plantcare/v1/device/{device_id}/command (QoS 1, no retain);
//  - correlates ACKs by command_id + device_id, ignores unrelated/duplicate/
//    invalid ACKs, distinguishes success/failed/rejected;
//  - enforces ACK timeout and completion timeout with explicit results;
//  - records terminal results (success, failure, rejection, timeout,
//    cancellation, publish failure) through IrrigationRepository.
class IrrigationControlService : public QObject
{
    Q_OBJECT
public:
    explicit IrrigationControlService(IrrigationCommandPublisher *publisher,
                                      DeviceStatusManager *devices,
                                      IrrigationRepository *repository,
                                      QObject *parent = nullptr);

    void setPublisher(IrrigationCommandPublisher *publisher);
    IrrigationCommandPublisher *publisher() const { return m_publisher; }

    void setAckTimeoutMs(int timeoutMs);
    int ackTimeoutMs() const { return m_ackTimeoutMs; }
    // Command validity window written to payload.expires_at (now + ttl).
    void setCommandTtlSec(int seconds);
    int commandTtlSec() const { return m_commandTtlSec; }
    void setMaxDurationSec(int seconds);
    int maxDurationSec() const { return m_maxDurationSec; }

    bool requestStart(const QString &deviceId, int durationSeconds, IrrigationMode mode,
                      QString *error = nullptr);
    bool requestStop(const QString &deviceId, IrrigationMode mode, QString *error = nullptr);
    // Cancels a pending command (PendingSend/WaitingAck) before any ACK.
    // Executing sessions must be stopped through the MQTT stop command + ACK.
    bool cancelActive(const QString &deviceId, const QString &reason = QString(),
                      QString *error = nullptr);

    bool sessionForDevice(const QString &deviceId, IrrigationSession *out = nullptr) const;
    bool isDeviceBusy(const QString &deviceId) const;
    QList<IrrigationSession> sessions() const;

public slots:
    // Feed parsed inbound MQTT messages (only msg_type=ack is handled).
    void handleParsedMessage(const PlantCare::MqttMessage &message);

signals:
    void sessionChanged(const PlantCare::IrrigationSession &session);
    void commandPublished(const QString &deviceId, const QString &commandId,
                          const QString &action, qint64 seq, qint32 publishId,
                          const QString &topic);
    void ackAccepted(const QString &deviceId, const QString &commandId,
                     const QString &result, const QString &message);
    void ackIgnored(const QString &deviceId, const QString &commandId, const QString &reason);
    void requestRejected(const QString &deviceId, const QString &reason);
    void recordCreated(const PlantCare::IrrigationRecord &record);
    void recordPersisted(const PlantCare::IrrigationRecord &record, bool ok,
                         const QString &error);
    void databaseError(const QString &message);
    void logMessage(const QString &level, const QString &text);

private slots:
    void onAckTimeout(const QString &deviceId);
    void onCompletionTimeout(const QString &deviceId);

private:
    qint64 nowSec() const;
    QString nextCommandId();
    qint64 nextSeq(const QString &deviceId);
    QTimer *ackTimer(const QString &deviceId);
    QTimer *completionTimer(const QString &deviceId);
    void stopTimers(const QString &deviceId);
    bool rejectRequest(const QString &deviceId, const QString &reason, QString *error);
    QByteArray buildCommandEnvelope(const IrrigationSession &session, IrrigationAction action,
                                    const QString &commandId, qint64 seq, int durationSeconds,
                                    IrrigationMode mode, qint64 now, qint64 expiresAt) const;
    void finalizeRecord(const IrrigationSession &session, IrrigationAction action,
                        const QString &commandId, const QString &triggerType,
                        const QString &result, const QString &ackResult,
                        const QString &failureReason, int durationSeconds, bool hasDuration,
                        const QString &remark);
    void emitRecord(const IrrigationRecord &record);

    IrrigationCommandPublisher *m_publisher = nullptr;
    DeviceStatusManager *m_devices = nullptr;
    IrrigationRepository *m_repository = nullptr;

    QHash<QString, IrrigationSession> m_sessions;
    QHash<QString, QTimer *> m_ackTimers;
    QHash<QString, QTimer *> m_completionTimers;
    QHash<QString, qint64> m_seqCounters;
    QSet<QString> m_processedCommandIds;

    int m_ackTimeoutMs = 5000;
    int m_commandTtlSec = 10;
    int m_maxDurationSec = 3600;
    quint64 m_commandCounter = 0;
};

} // namespace PlantCare

Q_DECLARE_METATYPE(PlantCare::IrrigationSession)

#endif // PLANCARE_IRRIGATION_CONTROL_SERVICE_H
