#include "irrigationsimulatordevice.h"

#include <QDateTime>
#include <QTimer>

namespace PlantCare {

IrrigationSimulatorDevice::IrrigationSimulatorDevice(const QString &deviceId, QObject *parent)
    : QObject(parent)
    , m_deviceId(deviceId)
{
    qRegisterMetaType<PlantCare::SimulatorAck>("PlantCare::SimulatorAck");
}

void IrrigationSimulatorDevice::setFaultMode(FaultMode mode)
{
    m_faultMode = mode;
}

void IrrigationSimulatorDevice::setResponseDelayMs(int delayMs)
{
    m_responseDelayMs = qMax(0, delayMs);
}

void IrrigationSimulatorDevice::setLinkUp(bool up)
{
    if (m_linkUp == up) {
        return;
    }
    m_linkUp = up;
    log(QStringLiteral("INFO"),
        up ? QStringLiteral("设备链路恢复在线（source=simulation，仅模拟）")
           : QStringLiteral("设备链路断开（离线期间不接受命令、不发送 ACK）"));
}

void IrrigationSimulatorDevice::setClock(const std::function<qint64()> &clock)
{
    m_clock = clock;
}

qint64 IrrigationSimulatorDevice::nowSec() const
{
    if (m_clock) {
        return m_clock();
    }
    return QDateTime::currentSecsSinceEpoch();
}

qint64 IrrigationSimulatorDevice::nextSeq()
{
    ++m_seq;
    return m_seq;
}

int IrrigationSimulatorDevice::remainingSeconds() const
{
    if (!m_pumpRunning) {
        return 0;
    }
    const qint64 elapsed = qMax<qint64>(0, nowSec() - m_startedAtSec);
    return qMax(0, m_activeDurationSec - static_cast<int>(elapsed));
}

void IrrigationSimulatorDevice::log(const QString &level, const QString &text)
{
    emit logMessage(level, text);
}

void IrrigationSimulatorDevice::emitAck(const IrrigationCommand &command, const QString &result,
                                        const QString &message)
{
    SimulatorAck ack;
    ack.deviceId = m_deviceId;
    ack.commandId = command.commandId;
    ack.action = command.action;
    ack.result = result;
    ack.message = message.left(240);

    auto send = [this, ack, result, message]() {
        SimulatorAck out = ack;
        out.timestamp = nowSec();
        out.seq = nextSeq();
        log(result == QLatin1String("success") ? QStringLiteral("INFO")
                                                : QStringLiteral("WARN"),
            QStringLiteral("发送 ACK command_id=%1 action=%2 result=%3 seq=%4 message=%5（source=simulation，仅模拟）")
                .arg(out.commandId, out.action, result).arg(out.seq).arg(message));
        emit ackReady(out);
    };

    if (m_responseDelayMs > 0) {
        log(QStringLiteral("INFO"),
            QStringLiteral("模拟响应延迟 %1 ms 后发送 ACK command_id=%2")
                .arg(m_responseDelayMs).arg(command.commandId));
        QTimer::singleShot(m_responseDelayMs, this, send);
    } else {
        send();
    }
}

bool IrrigationSimulatorDevice::handleCommand(const IrrigationCommand &command, QString *error)
{
    auto fail = [&](const QString &reason) {
        if (error != nullptr) {
            *error = reason;
        }
        log(QStringLiteral("WARN"), QStringLiteral("忽略命令：%1").arg(reason));
        return false;
    };

    if (!m_linkUp) {
        return fail(QStringLiteral("设备离线，忽略命令 command_id=%1").arg(command.commandId));
    }
    if (command.deviceId != m_deviceId) {
        return fail(QStringLiteral("命令设备 ID 不匹配（命令 %1，设备 %2）")
                        .arg(command.deviceId, m_deviceId));
    }
    if (command.source != MqttSource::Simulation) {
        return fail(QStringLiteral("仅接受 source=simulation 的模拟灌溉命令"));
    }
    if (!MqttProtocol::isValidCommandId(command.commandId)) {
        return fail(QStringLiteral("command_id 格式非法"));
    }
    if (!MqttProtocol::isValidIrrigationAction(command.action)) {
        return fail(QStringLiteral("action 必须为 start 或 stop"));
    }
    if (command.expiresAt <= 0) {
        return fail(QStringLiteral("缺少命令有效期 expires_at"));
    }
    if (command.action == QLatin1String("start")
        && (command.durationSeconds < 1 || command.durationSeconds > 3600)) {
        return fail(QStringLiteral("start 命令 duration 必须为 1~3600 秒"));
    }
    if (m_handledCommandIds.contains(command.commandId)) {
        return fail(QStringLiteral("重复命令 command_id=%1 已处理，忽略").arg(command.commandId));
    }

    const qint64 now = nowSec();
    if (now > command.expiresAt) {
        m_handledCommandIds.insert(command.commandId);
        log(QStringLiteral("WARN"),
            QStringLiteral("命令已过期 command_id=%1 expires_at=%2 now=%3，拒绝执行")
                .arg(command.commandId).arg(command.expiresAt).arg(now));
        emitAck(command, QStringLiteral("rejected"),
                QStringLiteral("命令已过期（expires_at=%1，当前=%2），未执行")
                    .arg(command.expiresAt).arg(now));
        return true;
    }

    if (m_faultMode == FaultMode::Reject) {
        m_handledCommandIds.insert(command.commandId);
        log(QStringLiteral("WARN"),
            QStringLiteral("故障注入：拒绝执行 command_id=%1（仅模拟）").arg(command.commandId));
        emitAck(command, QStringLiteral("rejected"),
                QStringLiteral("模拟设备拒绝执行（故障注入，仅模拟）"));
        return true;
    }
    if (m_faultMode == FaultMode::Fail) {
        m_handledCommandIds.insert(command.commandId);
        log(QStringLiteral("WARN"),
            QStringLiteral("故障注入：模拟执行失败 command_id=%1（仅模拟）").arg(command.commandId));
        emitAck(command, QStringLiteral("failed"),
                QStringLiteral("模拟执行失败（模拟设备故障注入，仅模拟）"));
        return true;
    }

    if (command.action == QLatin1String("stop")) {
        m_handledCommandIds.insert(command.commandId);
        if (!m_pumpRunning) {
            log(QStringLiteral("WARN"),
                QStringLiteral("收到 stop 命令但当前没有运行中的模拟灌溉 command_id=%1")
                    .arg(command.commandId));
            emitAck(command, QStringLiteral("rejected"),
                    QStringLiteral("当前没有正在执行的模拟灌溉"));
            return true;
        }
        const QString stoppedId = m_activeCommandId;
        const int stoppedDuration = m_activeDurationSec;
        m_pumpRunning = false;
        m_activeCommandId.clear();
        m_activeDurationSec = 0;
        m_startedAtSec = 0;
        log(QStringLiteral("INFO"),
            QStringLiteral("收到有效 stop 命令 command_id=%1，模拟水泵已停止（原 command_id=%2，仅模拟）")
                .arg(command.commandId, stoppedId));
        emit pumpStateChanged(false, stoppedId, stoppedDuration);
        emitAck(command, QStringLiteral("success"),
                QStringLiteral("模拟水泵已停止（仅模拟，不代表真实硬件执行）"));
        return true;
    }

    // start command
    if (m_pumpRunning) {
        m_handledCommandIds.insert(command.commandId);
        log(QStringLiteral("WARN"),
            QStringLiteral("设备正在执行其他模拟灌溉 command_id=%1，拒绝并发 start 命令 command_id=%2")
                .arg(m_activeCommandId, command.commandId));
        emitAck(command, QStringLiteral("rejected"),
                QStringLiteral("设备正在执行其他灌溉命令（command_id=%1）").arg(m_activeCommandId));
        return true;
    }

    m_handledCommandIds.insert(command.commandId);
    m_pumpRunning = true;
    m_activeCommandId = command.commandId;
    m_activeDurationSec = command.durationSeconds;
    m_startedAtSec = now;
    log(QStringLiteral("INFO"),
        QStringLiteral("收到有效 start 命令 command_id=%1 mode=%2 duration=%3s，模拟水泵启动（source=simulation，仅模拟，不代表真实硬件执行）")
            .arg(command.commandId, command.mode).arg(command.durationSeconds));
    emit pumpStateChanged(true, command.commandId, command.durationSeconds);
    emitAck(command, QStringLiteral("success"),
            QStringLiteral("模拟水泵已启动，计划持续 %1 秒（仅模拟，不代表真实硬件执行）")
                .arg(command.durationSeconds));
    return true;
}

void IrrigationSimulatorDevice::tick(qint64 now)
{
    if (!m_pumpRunning) {
        return;
    }
    if (now - m_startedAtSec >= m_activeDurationSec) {
        const QString endedId = m_activeCommandId;
        const int endedDuration = m_activeDurationSec;
        m_pumpRunning = false;
        m_activeCommandId.clear();
        m_activeDurationSec = 0;
        m_startedAtSec = 0;
        log(QStringLiteral("INFO"),
            QStringLiteral("模拟灌溉按持续时间自动结束 command_id=%1 duration=%2s，模拟水泵停止（仅模拟）")
                .arg(endedId).arg(endedDuration));
        emit pumpStateChanged(false, endedId, endedDuration);
    }
}

void IrrigationSimulatorDevice::tick()
{
    tick(nowSec());
}

} // namespace PlantCare
