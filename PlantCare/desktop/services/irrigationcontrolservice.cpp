#include "irrigationcontrolservice.h"

#include "../database/irrigationrepository.h"
#include "../models/devicestatusmanager.h"
#include "../mqtt/mqttprotocol.h"

#include <QDateTime>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTimer>

namespace PlantCare {

namespace {

QString triggerTypeFor(IrrigationMode mode, IrrigationAction action)
{
    const QString modeText = mode == IrrigationMode::Automatic
        ? QStringLiteral("自动") : QStringLiteral("手动");
    const QString actionText = action == IrrigationAction::Start
        ? QStringLiteral("灌溉") : QStringLiteral("停止");
    return QStringLiteral("%1%2（模拟设备）").arg(modeText, actionText);
}

} // namespace

QString irrigationActionToString(IrrigationAction action)
{
    return action == IrrigationAction::Stop ? QStringLiteral("stop") : QStringLiteral("start");
}

bool irrigationActionFromString(const QString &text, IrrigationAction *out)
{
    if (text == QLatin1String("start")) {
        if (out != nullptr) {
            *out = IrrigationAction::Start;
        }
        return true;
    }
    if (text == QLatin1String("stop")) {
        if (out != nullptr) {
            *out = IrrigationAction::Stop;
        }
        return true;
    }
    return false;
}

QString irrigationModeToString(IrrigationMode mode)
{
    return mode == IrrigationMode::Automatic ? QStringLiteral("automatic")
                                             : QStringLiteral("manual");
}

bool irrigationModeFromString(const QString &text, IrrigationMode *out)
{
    if (text == QLatin1String("manual")) {
        if (out != nullptr) {
            *out = IrrigationMode::Manual;
        }
        return true;
    }
    if (text == QLatin1String("automatic")) {
        if (out != nullptr) {
            *out = IrrigationMode::Automatic;
        }
        return true;
    }
    return false;
}

QString irrigationCommandStateToString(IrrigationCommandState state)
{
    switch (state) {
    case IrrigationCommandState::PendingSend: return QStringLiteral("pending_send");
    case IrrigationCommandState::WaitingAck: return QStringLiteral("waiting_ack");
    case IrrigationCommandState::Executing: return QStringLiteral("executing");
    case IrrigationCommandState::Succeeded: return QStringLiteral("succeeded");
    case IrrigationCommandState::Failed: return QStringLiteral("failed");
    case IrrigationCommandState::TimedOut: return QStringLiteral("timed_out");
    case IrrigationCommandState::Cancelled: return QStringLiteral("cancelled");
    }
    return QStringLiteral("unknown");
}

QString irrigationCommandStateLabel(IrrigationCommandState state)
{
    switch (state) {
    case IrrigationCommandState::PendingSend: return QStringLiteral("待发送");
    case IrrigationCommandState::WaitingAck: return QStringLiteral("等待应答");
    case IrrigationCommandState::Executing: return QStringLiteral("执行中");
    case IrrigationCommandState::Succeeded: return QStringLiteral("成功");
    case IrrigationCommandState::Failed: return QStringLiteral("失败");
    case IrrigationCommandState::TimedOut: return QStringLiteral("超时");
    case IrrigationCommandState::Cancelled: return QStringLiteral("已取消");
    }
    return QStringLiteral("未知");
}

QString irrigationModeLabel(IrrigationMode mode)
{
    return mode == IrrigationMode::Automatic ? QStringLiteral("自动") : QStringLiteral("手动");
}

IrrigationControlService::IrrigationControlService(IrrigationCommandPublisher *publisher,
                                                   DeviceStatusManager *devices,
                                                   IrrigationRepository *repository,
                                                   QObject *parent)
    : QObject(parent)
    , m_publisher(publisher)
    , m_devices(devices)
    , m_repository(repository)
{
    qRegisterMetaType<PlantCare::IrrigationSession>("PlantCare::IrrigationSession");
    qRegisterMetaType<PlantCare::IrrigationRecord>("PlantCare::IrrigationRecord");
}

void IrrigationControlService::setPublisher(IrrigationCommandPublisher *publisher)
{
    m_publisher = publisher;
}

void IrrigationControlService::setAckTimeoutMs(int timeoutMs)
{
    m_ackTimeoutMs = qMax(10, timeoutMs);
}

void IrrigationControlService::setCommandTtlSec(int seconds)
{
    m_commandTtlSec = qMax(1, seconds);
}

void IrrigationControlService::setMaxDurationSec(int seconds)
{
    m_maxDurationSec = qBound(1, seconds, 3600);
}

qint64 IrrigationControlService::nowSec() const
{
    return QDateTime::currentSecsSinceEpoch();
}

QString IrrigationControlService::nextCommandId()
{
    ++m_commandCounter;
    return QStringLiteral("irr-%1-%2")
        .arg(QDateTime::currentMSecsSinceEpoch())
        .arg(m_commandCounter);
}

qint64 IrrigationControlService::nextSeq(const QString &deviceId)
{
    const qint64 seq = m_seqCounters.value(deviceId, 0) + 1;
    m_seqCounters.insert(deviceId, seq);
    return seq;
}

QTimer *IrrigationControlService::ackTimer(const QString &deviceId)
{
    QTimer *timer = m_ackTimers.value(deviceId, nullptr);
    if (timer == nullptr) {
        timer = new QTimer(this);
        timer->setSingleShot(true);
        connect(timer, &QTimer::timeout, this, [this, deviceId]() { onAckTimeout(deviceId); });
        m_ackTimers.insert(deviceId, timer);
    }
    return timer;
}

QTimer *IrrigationControlService::completionTimer(const QString &deviceId)
{
    QTimer *timer = m_completionTimers.value(deviceId, nullptr);
    if (timer == nullptr) {
        timer = new QTimer(this);
        timer->setSingleShot(true);
        connect(timer, &QTimer::timeout, this,
                [this, deviceId]() { onCompletionTimeout(deviceId); });
        m_completionTimers.insert(deviceId, timer);
    }
    return timer;
}

void IrrigationControlService::stopTimers(const QString &deviceId)
{
    if (QTimer *timer = m_ackTimers.value(deviceId, nullptr)) {
        timer->stop();
    }
    if (QTimer *timer = m_completionTimers.value(deviceId, nullptr)) {
        timer->stop();
    }
}

bool IrrigationControlService::rejectRequest(const QString &deviceId, const QString &reason,
                                             QString *error)
{
    if (error != nullptr) {
        *error = reason;
    }
    emit requestRejected(deviceId, reason);
    emit logMessage(QStringLiteral("灌溉"),
                    QStringLiteral("请求被拒绝 device=%1 原因=%2").arg(deviceId, reason));
    return false;
}

QByteArray IrrigationControlService::buildCommandEnvelope(const IrrigationSession &session,
                                                          IrrigationAction action,
                                                          const QString &commandId, qint64 seq,
                                                          int durationSeconds,
                                                          IrrigationMode mode, qint64 now,
                                                          qint64 expiresAt) const
{
    QJsonObject payload;
    payload.insert(QStringLiteral("command_id"), commandId);
    payload.insert(QStringLiteral("action"), irrigationActionToString(action));
    payload.insert(QStringLiteral("duration"), durationSeconds);
    payload.insert(QStringLiteral("mode"), irrigationModeToString(mode));
    payload.insert(QStringLiteral("expires_at"), static_cast<double>(expiresAt));

    QJsonObject envelope;
    envelope.insert(QStringLiteral("device_id"), session.deviceId);
    envelope.insert(QStringLiteral("msg_type"), QStringLiteral("command"));
    envelope.insert(QStringLiteral("timestamp"), static_cast<double>(now));
    envelope.insert(QStringLiteral("seq"), static_cast<double>(seq));
    envelope.insert(QStringLiteral("source"), QStringLiteral("simulation"));
    envelope.insert(QStringLiteral("payload"), payload);
    return QJsonDocument(envelope).toJson(QJsonDocument::Compact);
}

void IrrigationControlService::emitRecord(const IrrigationRecord &record)
{
    emit recordCreated(record);
    if (m_repository == nullptr) {
        return;
    }
    IrrigationRecord stored = record;
    QString error;
    if (!m_repository->insert(&stored, &error)) {
        emit recordPersisted(stored, false, error);
        emit databaseError(QStringLiteral("灌溉记录写入数据库失败：%1").arg(error));
        emit logMessage(QStringLiteral("数据库"),
                        QStringLiteral("灌溉记录写入数据库失败：%1").arg(error));
        return;
    }
    emit recordPersisted(stored, true, QString());
    emit logMessage(QStringLiteral("数据库"),
                    QStringLiteral("灌溉记录已写入 SQLite：id=%1 device=%2 command_id=%3 mode=%4 ack=%5 result=%6")
                        .arg(stored.id)
                        .arg(stored.deviceId, stored.commandId, stored.mode,
                             stored.ackResult, stored.result));
}

void IrrigationControlService::finalizeRecord(const IrrigationSession &session,
                                              IrrigationAction action,
                                              const QString &commandId,
                                              const QString &triggerType,
                                              const QString &result,
                                              const QString &ackResult,
                                              const QString &failureReason,
                                              int durationSeconds, bool hasDuration,
                                              const QString &remark)
{
    IrrigationRecord record;
    record.timestamp = QDateTime::currentDateTime().toString(
        QStringLiteral("yyyy-MM-dd HH:mm:ss"));
    record.deviceId = session.deviceId;
    record.commandId = commandId;
    record.mode = irrigationModeToString(session.mode);
    record.triggerType = triggerType;
    record.hasDuration = hasDuration && durationSeconds > 0;
    record.durationSeconds = record.hasDuration ? durationSeconds : 0;
    record.result = result;
    record.source = QStringLiteral("simulation");
    record.ackResult = ackResult;
    record.failureReason = failureReason.left(300);
    record.remark = QStringLiteral("command_id=%1 action=%2 mode=%3 start_command_id=%4；仅模拟执行，不代表真实硬件执行，未控制真实水泵")
                        .arg(commandId, irrigationActionToString(action),
                             record.mode, session.startCommandId);
    if (!remark.isEmpty()) {
        record.remark += QStringLiteral("；") + remark;
    }
    emitRecord(record);
}

bool IrrigationControlService::requestStart(const QString &deviceId, int durationSeconds,
                                            IrrigationMode mode, QString *error)
{
    if (error != nullptr) {
        error->clear();
    }
    if (!isValidDeviceId(deviceId)) {
        return rejectRequest(deviceId, QStringLiteral("设备 ID 无效，无法启动灌溉"), error);
    }
    if (durationSeconds < 1 || durationSeconds > m_maxDurationSec) {
        return rejectRequest(deviceId,
                             QStringLiteral("灌溉时长必须在 1~%1 秒之间").arg(m_maxDurationSec),
                             error);
    }
    DeviceState state;
    if (m_devices == nullptr || !m_devices->deviceState(deviceId, &state)) {
        return rejectRequest(deviceId, QStringLiteral("设备未上报状态，禁止启动灌溉"), error);
    }
    if (deviceOnlineLabel(state) != QStringLiteral("在线")) {
        return rejectRequest(deviceId, QStringLiteral("设备离线，禁止启动灌溉"), error);
    }
    if (state.source != MqttSource::Simulation) {
        return rejectRequest(deviceId,
                             QStringLiteral("仅支持对模拟设备执行灌溉（当前设备来源：%1）")
                                 .arg(sourceToString(state.source)),
                             error);
    }
    const auto existing = m_sessions.constFind(deviceId);
    if (existing != m_sessions.constEnd() && existing.value().isActive()) {
        return rejectRequest(deviceId,
                             QStringLiteral("设备正在灌溉或等待应答，禁止重复启动（command_id=%1）")
                                 .arg(existing.value().activeCommandId),
                             error);
    }

    const qint64 now = nowSec();
    IrrigationSession session;
    session.deviceId = deviceId;
    session.mode = mode;
    session.durationSeconds = durationSeconds;
    session.remainingSeconds = durationSeconds;
    session.startCommandId = nextCommandId();
    session.activeCommandId = session.startCommandId;
    session.lastCommandId = session.startCommandId;
    session.activeAction = IrrigationAction::Start;
    session.state = IrrigationCommandState::PendingSend;
    session.expiresAt = now + m_commandTtlSec;
    session.seq = nextSeq(deviceId);
    session.message = QStringLiteral("待发送");
    m_sessions.insert(deviceId, session);
    emit sessionChanged(session);
    emit logMessage(QStringLiteral("灌溉"),
                    QStringLiteral("创建%1灌溉命令 command_id=%2 device=%3 duration=%4s seq=%5 expires_at=%6")
                        .arg(irrigationModeLabel(mode), session.startCommandId, deviceId)
                        .arg(durationSeconds).arg(session.seq).arg(session.expiresAt));

    const QString topic = MqttProtocol::commandTopic(deviceId);
    const QByteArray payload = buildCommandEnvelope(session, IrrigationAction::Start,
                                                    session.startCommandId, session.seq,
                                                    durationSeconds, mode, now,
                                                    session.expiresAt);
    QString publishError;
    qint32 publishId = -1;
    if (m_publisher == nullptr) {
        publishError = QStringLiteral("命令发布失败：发布通道未配置");
    } else if (!m_publisher->isConnected()) {
        publishError = QStringLiteral("命令发布失败：未连接到 Broker");
    } else {
        publishId = m_publisher->publishCommand(topic, payload, 1);
        if (publishId < 0) {
            publishError = QStringLiteral("命令发布失败：MQTT 发布未被接受");
        }
    }

    if (!publishError.isEmpty()) {
        session = m_sessions.value(deviceId);
        session.state = IrrigationCommandState::Failed;
        session.ackResult = QStringLiteral("publish_failed");
        session.message = publishError;
        session.finishedAtSec = nowSec();
        m_sessions.insert(deviceId, session);
        emit sessionChanged(session);
        finalizeRecord(session, IrrigationAction::Start, session.startCommandId,
                       triggerTypeFor(mode, IrrigationAction::Start),
                       QStringLiteral("命令发布失败（仅模拟，未下发到设备）"),
                       QStringLiteral("publish_failed"), publishError, durationSeconds, true,
                       QString());
        return rejectRequest(deviceId, publishError, error);
    }

    session = m_sessions.value(deviceId);
    session.state = IrrigationCommandState::WaitingAck;
    session.message = QStringLiteral("命令已发布（seq=%1），等待设备 ACK").arg(session.seq);
    m_sessions.insert(deviceId, session);
    ackTimer(deviceId)->start(m_ackTimeoutMs);
    emit sessionChanged(session);
    emit commandPublished(deviceId, session.startCommandId,
                          irrigationActionToString(IrrigationAction::Start), session.seq,
                          publishId, topic);
    emit logMessage(QStringLiteral("灌溉"),
                    QStringLiteral("已发布启动命令（QoS 1，topic=%1，command_id=%2，seq=%3）；发布成功不等于执行成功，等待 ACK")
                        .arg(topic, session.startCommandId).arg(session.seq));
    return true;
}

bool IrrigationControlService::requestStop(const QString &deviceId, IrrigationMode mode,
                                           QString *error)
{
    if (error != nullptr) {
        error->clear();
    }
    if (!isValidDeviceId(deviceId)) {
        return rejectRequest(deviceId, QStringLiteral("设备 ID 无效，无法停止灌溉"), error);
    }
    auto it = m_sessions.find(deviceId);
    if (it == m_sessions.end() || it.value().isTerminal()) {
        return rejectRequest(deviceId,
                             QStringLiteral("当前没有正在执行的模拟灌溉，无法停止"), error);
    }
    IrrigationSession session = it.value();
    if (session.state == IrrigationCommandState::WaitingAck) {
        if (session.activeAction == IrrigationAction::Stop) {
            return rejectRequest(deviceId, QStringLiteral("停止命令正在等待 ACK，请勿重复发送"),
                                 error);
        }
        return rejectRequest(deviceId,
                             QStringLiteral("启动命令尚未收到 ACK，暂不能停止；请等待命令结果"),
                             error);
    }
    if (session.state != IrrigationCommandState::Executing) {
        return rejectRequest(deviceId, QStringLiteral("当前状态不允许下发停止命令"), error);
    }

    const qint64 now = nowSec();
    const int elapsed = qMax(0, static_cast<int>(now - session.startedAtSec));
    const int remaining = qMax(1, session.durationSeconds - elapsed);
    session.remainingSeconds = remaining;
    if (QTimer *timer = m_completionTimers.value(deviceId, nullptr)) {
        timer->stop();
    }

    const QString stopCommandId = nextCommandId();
    const qint64 stopSeq = nextSeq(deviceId);
    const qint64 expiresAt = now + m_commandTtlSec;
    const QString topic = MqttProtocol::commandTopic(deviceId);
    const QByteArray payload = buildCommandEnvelope(session, IrrigationAction::Stop,
                                                    stopCommandId, stopSeq, 0, mode, now,
                                                    expiresAt);

    session.activeAction = IrrigationAction::Stop;
    session.activeCommandId = stopCommandId;
    session.lastCommandId = stopCommandId;
    session.seq = stopSeq;
    session.expiresAt = expiresAt;
    session.mode = mode;
    session.state = IrrigationCommandState::PendingSend;
    session.message = QStringLiteral("待发送停止命令");
    m_sessions.insert(deviceId, session);
    emit sessionChanged(session);
    emit logMessage(QStringLiteral("灌溉"),
                    QStringLiteral("创建%1停止命令 command_id=%2 device=%3 seq=%4 expires_at=%5")
                        .arg(irrigationModeLabel(mode), stopCommandId, deviceId)
                        .arg(stopSeq).arg(expiresAt));

    QString publishError;
    qint32 publishId = -1;
    if (m_publisher == nullptr) {
        publishError = QStringLiteral("命令发布失败：发布通道未配置");
    } else if (!m_publisher->isConnected()) {
        publishError = QStringLiteral("命令发布失败：未连接到 Broker");
    } else {
        publishId = m_publisher->publishCommand(topic, payload, 1);
        if (publishId < 0) {
            publishError = QStringLiteral("命令发布失败：MQTT 发布未被接受");
        }
    }

    if (!publishError.isEmpty()) {
        // Stop command could not be published: record the failure, keep the
        // simulated irrigation running and resume the completion timer.
        finalizeRecord(session, IrrigationAction::Stop, stopCommandId,
                       triggerTypeFor(mode, IrrigationAction::Stop),
                       QStringLiteral("停止命令发布失败（仅模拟，模拟灌溉仍在执行）"),
                       QStringLiteral("publish_failed"), publishError,
                       session.durationSeconds, true, QString());
        session.activeAction = IrrigationAction::Start;
        session.activeCommandId = session.startCommandId;
        session.state = IrrigationCommandState::Executing;
        session.ackResult = QStringLiteral("success");
        session.message = QStringLiteral("%1（模拟灌溉仍在执行）").arg(publishError);
        m_sessions.insert(deviceId, session);
        if (QTimer *timer = completionTimer(deviceId)) {
            timer->start(remaining * 1000);
        }
        emit sessionChanged(session);
        return rejectRequest(deviceId, publishError, error);
    }

    session = m_sessions.value(deviceId);
    session.state = IrrigationCommandState::WaitingAck;
    session.message = QStringLiteral("停止命令已发布（seq=%1），等待设备 ACK").arg(stopSeq);
    m_sessions.insert(deviceId, session);
    ackTimer(deviceId)->start(m_ackTimeoutMs);
    emit sessionChanged(session);
    emit commandPublished(deviceId, stopCommandId,
                          irrigationActionToString(IrrigationAction::Stop), stopSeq,
                          publishId, topic);
    emit logMessage(QStringLiteral("灌溉"),
                    QStringLiteral("已发布停止命令（QoS 1，topic=%1，command_id=%2，seq=%3）；等待 ACK 确认，不直接认定设备已停止")
                        .arg(topic, stopCommandId).arg(stopSeq));
    return true;
}

bool IrrigationControlService::cancelActive(const QString &deviceId, const QString &reason,
                                            QString *error)
{
    if (error != nullptr) {
        error->clear();
    }
    auto it = m_sessions.find(deviceId);
    if (it == m_sessions.end() || it.value().isTerminal()) {
        if (error != nullptr) {
            *error = QStringLiteral("没有可取消的待处理灌溉命令");
        }
        return false;
    }
    IrrigationSession session = it.value();
    if (session.state != IrrigationCommandState::PendingSend
        && session.state != IrrigationCommandState::WaitingAck) {
        if (error != nullptr) {
            *error = QStringLiteral("灌溉执行中，必须通过 MQTT 停止命令与 ACK 才能停止");
        }
        return false;
    }
    stopTimers(deviceId);
    const IrrigationAction action = session.activeAction;
    const QString commandId = session.activeCommandId;
    session.state = IrrigationCommandState::Cancelled;
    session.ackResult = QStringLiteral("cancelled");
    session.message = reason.trimmed().isEmpty()
        ? QStringLiteral("已取消（未等待到 ACK，不视为设备已执行）")
        : reason.trimmed();
    session.finishedAtSec = nowSec();
    m_sessions.insert(deviceId, session);
    emit sessionChanged(session);
    finalizeRecord(session, action, commandId, triggerTypeFor(session.mode, action),
                   QStringLiteral("已取消（仅模拟，未确认设备执行）"),
                   QStringLiteral("cancelled"), session.message, session.durationSeconds,
                   session.durationSeconds > 0, QString());
    emit logMessage(QStringLiteral("灌溉"),
                    QStringLiteral("已取消待处理命令 device=%1 command_id=%2 原因=%3")
                        .arg(deviceId, commandId, session.message));
    return true;
}

void IrrigationControlService::handleParsedMessage(const MqttMessage &message)
{
    if (message.type != MqttMessageType::Ack) {
        return;
    }
    const QString deviceId = message.deviceId;
    const QString rawCommandId = message.payload.value(QStringLiteral("command_id")).toString();
    auto it = m_sessions.find(deviceId);
    if (it == m_sessions.end()) {
        emit ackIgnored(deviceId, rawCommandId,
                        QStringLiteral("无匹配的待处理灌溉命令（忽略无关 ACK）"));
        return;
    }
    IrrigationSession session = it.value();
    IrrigationAckPayload ack;
    QString ackError;
    if (!MqttProtocol::validateIrrigationAckPayload(message.payload, &ack, &ackError)) {
        emit ackIgnored(deviceId, rawCommandId,
                        QStringLiteral("ACK 非法，不确认命令成功：%1").arg(ackError));
        return;
    }
    if (m_processedCommandIds.contains(ack.commandId)) {
        emit ackIgnored(deviceId, ack.commandId, QStringLiteral("重复 ACK 已忽略"));
        return;
    }
    if (session.isTerminal()) {
        if (session.lastCommandId == ack.commandId
            || session.startCommandId == ack.commandId
            || session.activeCommandId == ack.commandId) {
            m_processedCommandIds.insert(ack.commandId);
            emit ackIgnored(deviceId, ack.commandId,
                            QStringLiteral("命令已结束（%1），忽略迟到/重复 ACK")
                                .arg(irrigationCommandStateLabel(session.state)));
        } else {
            emit ackIgnored(deviceId, ack.commandId, QStringLiteral("ACK 与已结束的命令不匹配"));
        }
        return;
    }
    if (session.state != IrrigationCommandState::WaitingAck
        || session.activeCommandId != ack.commandId) {
        emit ackIgnored(deviceId, ack.commandId,
                        QStringLiteral("ACK 与待处理命令不匹配（期望 command_id=%1）")
                            .arg(session.activeCommandId));
        return;
    }

    m_processedCommandIds.insert(ack.commandId);
    if (QTimer *timer = m_ackTimers.value(deviceId, nullptr)) {
        timer->stop();
    }
    const qint64 now = nowSec();
    session.ackAtSec = now;
    session.ackResult = ack.result;
    const bool startAction = session.activeAction == IrrigationAction::Start;
    const QString commandId = session.activeCommandId;
    const IrrigationMode mode = session.mode;
    const int duration = session.durationSeconds;

    emit ackAccepted(deviceId, ack.commandId, ack.result, ack.message);
    emit logMessage(QStringLiteral("灌溉"),
                    QStringLiteral("收到匹配 ACK device=%1 command_id=%2 action=%3 result=%4 message=%5")
                        .arg(deviceId, ack.commandId,
                             irrigationActionToString(session.activeAction), ack.result,
                             ack.message));

    if (startAction) {
        if (ack.result == QLatin1String("success")) {
            session.state = IrrigationCommandState::Executing;
            session.startedAtSec = now;
            session.remainingSeconds = duration;
            session.message = QStringLiteral("模拟灌溉执行中（计划持续 %1 秒，仅模拟）").arg(duration);
            m_sessions.insert(deviceId, session);
            completionTimer(deviceId)->start(duration * 1000);
            emit logMessage(QStringLiteral("灌溉"),
                            QStringLiteral("模拟灌溉执行中：device=%1 command_id=%2 计划持续 %3 秒（仅模拟，等待时长结束）")
                                .arg(deviceId, commandId).arg(duration));
            emit sessionChanged(session);
            return;
        }
        const bool rejected = ack.result == QLatin1String("rejected");
        session.state = IrrigationCommandState::Failed;
        session.message = QStringLiteral("%1：%2")
                              .arg(rejected ? QStringLiteral("设备拒绝执行")
                                            : QStringLiteral("设备执行失败"),
                                   ack.message);
        session.finishedAtSec = now;
        m_sessions.insert(deviceId, session);
        emit sessionChanged(session);
        finalizeRecord(session, IrrigationAction::Start, commandId,
                       triggerTypeFor(mode, IrrigationAction::Start),
                       rejected ? QStringLiteral("拒绝执行（仅模拟）：%1").arg(ack.message)
                                : QStringLiteral("执行失败（仅模拟）：%1").arg(ack.message),
                       ack.result, ack.message, duration, true, QString());
        return;
    }

    // Stop command ACK.
    if (ack.result == QLatin1String("success")) {
        stopTimers(deviceId);
        session.state = IrrigationCommandState::Succeeded;
        session.message = QStringLiteral("已停止：%1").arg(ack.message);
        session.finishedAtSec = now;
        m_sessions.insert(deviceId, session);
        emit sessionChanged(session);
        finalizeRecord(session, IrrigationAction::Stop, commandId,
                       triggerTypeFor(mode, IrrigationAction::Stop),
                       QStringLiteral("已停止（停止命令 ACK 成功，仅模拟）"),
                       QStringLiteral("success"), QString(), duration, duration > 0,
                       QString());
        return;
    }

    // Stop command failed/rejected: record the stop failure, keep the
    // simulated irrigation executing until its duration completes.
    const bool rejected = ack.result == QLatin1String("rejected");
    finalizeRecord(session, IrrigationAction::Stop, commandId,
                   triggerTypeFor(mode, IrrigationAction::Stop),
                   rejected ? QStringLiteral("停止被拒绝（仅模拟）：%1").arg(ack.message)
                            : QStringLiteral("停止失败（仅模拟）：%1").arg(ack.message),
                   ack.result, ack.message, duration, duration > 0,
                   QStringLiteral("模拟灌溉仍在执行"));
    const int elapsed = qMax(0, static_cast<int>(now - session.startedAtSec));
    const int remaining = qMax(1, duration - elapsed);
    session.activeAction = IrrigationAction::Start;
    session.activeCommandId = session.startCommandId;
    session.state = IrrigationCommandState::Executing;
    session.ackResult = QStringLiteral("success");
    session.remainingSeconds = remaining;
    session.message = QStringLiteral("%1：%2（模拟灌溉仍在执行，剩余约 %3 秒）")
                          .arg(rejected ? QStringLiteral("停止命令被拒绝")
                                        : QStringLiteral("停止命令失败"),
                               ack.message)
                          .arg(remaining);
    m_sessions.insert(deviceId, session);
    completionTimer(deviceId)->start(remaining * 1000);
    emit sessionChanged(session);
}

void IrrigationControlService::onAckTimeout(const QString &deviceId)
{
    auto it = m_sessions.find(deviceId);
    if (it == m_sessions.end()) {
        return;
    }
    IrrigationSession session = it.value();
    if (session.state != IrrigationCommandState::WaitingAck) {
        return;
    }
    const qint64 now = nowSec();
    const bool startAction = session.activeAction == IrrigationAction::Start;
    const QString commandId = session.activeCommandId;
    session.state = IrrigationCommandState::TimedOut;
    session.ackResult = QStringLiteral("timeout");
    session.finishedAtSec = now;
    if (startAction) {
        session.message = QStringLiteral("ACK 超时（%1 ms）：未确认设备已启动，不视为执行成功，也不认定设备已停止")
                              .arg(m_ackTimeoutMs);
    } else {
        session.message = QStringLiteral("ACK 超时（%1 ms）：未确认设备已停止，设备状态未知，不视为已停止")
                              .arg(m_ackTimeoutMs);
    }
    m_sessions.insert(deviceId, session);
    emit sessionChanged(session);
    emit logMessage(QStringLiteral("灌溉"),
                    QStringLiteral("命令 ACK 超时 device=%1 command_id=%2 action=%3（%4 ms）")
                        .arg(deviceId, commandId,
                             irrigationActionToString(session.activeAction))
                        .arg(m_ackTimeoutMs));
    finalizeRecord(session, session.activeAction, commandId,
                   triggerTypeFor(session.mode, session.activeAction),
                   startAction
                       ? QStringLiteral("ACK 超时（仅模拟，未确认设备已启动，不视为执行成功）")
                       : QStringLiteral("ACK 超时（仅模拟，未确认设备已停止，设备状态未知，不视为已停止）"),
                   QStringLiteral("timeout"), session.message, session.durationSeconds,
                   session.durationSeconds > 0, QString());
}

void IrrigationControlService::onCompletionTimeout(const QString &deviceId)
{
    auto it = m_sessions.find(deviceId);
    if (it == m_sessions.end()) {
        return;
    }
    IrrigationSession session = it.value();
    if (session.state != IrrigationCommandState::Executing
        || session.activeAction != IrrigationAction::Start) {
        return;
    }
    const qint64 now = nowSec();
    session.state = IrrigationCommandState::Succeeded;
    session.ackResult = QStringLiteral("success");
    session.finishedAtSec = now;
    session.message = QStringLiteral("灌溉完成（计划时长 %1 秒，仅模拟）")
                          .arg(session.durationSeconds);
    m_sessions.insert(deviceId, session);
    emit sessionChanged(session);
    emit logMessage(QStringLiteral("灌溉"),
                    QStringLiteral("模拟灌溉时长完成 device=%1 command_id=%2 duration=%3s（仅模拟）")
                        .arg(deviceId, session.startCommandId).arg(session.durationSeconds));
    finalizeRecord(session, IrrigationAction::Start, session.startCommandId,
                   triggerTypeFor(session.mode, IrrigationAction::Start),
                   QStringLiteral("执行成功（仅模拟，灌溉时长 %1 秒，不代表真实硬件执行）")
                       .arg(session.durationSeconds),
                   QStringLiteral("success"), QString(), session.durationSeconds, true,
                   QString());
}

bool IrrigationControlService::sessionForDevice(const QString &deviceId,
                                                IrrigationSession *out) const
{
    const auto it = m_sessions.constFind(deviceId);
    if (it == m_sessions.constEnd()) {
        return false;
    }
    if (out != nullptr) {
        *out = it.value();
    }
    return true;
}

bool IrrigationControlService::isDeviceBusy(const QString &deviceId) const
{
    const auto it = m_sessions.constFind(deviceId);
    return it != m_sessions.constEnd() && it.value().isActive();
}

QList<IrrigationSession> IrrigationControlService::sessions() const
{
    return m_sessions.values();
}

} // namespace PlantCare
