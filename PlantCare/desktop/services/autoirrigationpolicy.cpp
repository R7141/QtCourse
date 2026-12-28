#include "autoirrigationpolicy.h"

#include "../models/devicestatusmanager.h"

#include <QDateTime>
#include <QTimer>

namespace PlantCare {

AutoIrrigationPolicy::AutoIrrigationPolicy(IrrigationControlService *control,
                                           DeviceStatusManager *devices,
                                           QObject *parent)
    : QObject(parent)
    , m_control(control)
    , m_devices(devices)
    , m_thresholds(CareThresholds::defaults())
    , m_stateText(QStringLiteral("已停用（自动灌溉默认关闭）"))
{
    if (m_control != nullptr) {
        connect(m_control, &IrrigationControlService::sessionChanged,
                this, &AutoIrrigationPolicy::onSessionChanged);
    }
    m_timer = new QTimer(this);
    m_timer->setInterval(500);
    connect(m_timer, &QTimer::timeout, this, [this]() { evaluate(); });
    m_timer->start();
}

void AutoIrrigationPolicy::setEnabled(bool enabled)
{
    if (m_enabled == enabled) {
        return;
    }
    m_enabled = enabled;
    m_handledTerminalCommands.clear();
    if (enabled) {
        // User action clears a previous failure lockout and starts armed.
        m_lockedOut = false;
        m_armed = true;
        m_cooldownUntilSec = 0;
        emit logMessage(QStringLiteral("自动灌溉"),
                        QStringLiteral("用户启用自动灌溉（仅模拟设备，依据 soil_moisture）"));
    } else {
        emit logMessage(QStringLiteral("自动灌溉"), QStringLiteral("用户停用自动灌溉"));
    }
    emit enabledChanged(m_enabled);
    evaluate();
}

void AutoIrrigationPolicy::setThresholds(const CareThresholds &thresholds)
{
    m_thresholds = thresholds;
    evaluate();
}

void AutoIrrigationPolicy::setTargetDeviceId(const QString &deviceId)
{
    const QString trimmed = deviceId.trimmed();
    if (m_targetDeviceId == trimmed) {
        return;
    }
    m_targetDeviceId = trimmed;
    evaluate();
}

void AutoIrrigationPolicy::setAutoDurationSec(int seconds)
{
    m_autoDurationSec = qBound(1, seconds, 3600);
}

void AutoIrrigationPolicy::setMaxDurationSec(int seconds)
{
    m_maxDurationSec = qBound(1, seconds, 3600);
    if (m_autoDurationSec > m_maxDurationSec) {
        m_autoDurationSec = m_maxDurationSec;
    }
}

void AutoIrrigationPolicy::setCooldownSec(int seconds)
{
    m_cooldownSec = qBound(0, seconds, 86400);
}

void AutoIrrigationPolicy::setSoilMaxAgeSec(int seconds)
{
    m_soilMaxAgeSec = qBound(1, seconds, 86400);
}

void AutoIrrigationPolicy::setBrokerConnected(bool connected)
{
    if (m_brokerConnected == connected) {
        return;
    }
    m_brokerConnected = connected;
    evaluate();
}

void AutoIrrigationPolicy::setClock(const std::function<qint64()> &clock)
{
    m_clock = clock;
}

void AutoIrrigationPolicy::setEvaluationTimerEnabled(bool enabled)
{
    if (m_timer == nullptr) {
        return;
    }
    if (enabled) {
        m_timer->start();
    } else {
        m_timer->stop();
    }
}

qint64 AutoIrrigationPolicy::nowSec(qint64 overrideSec) const
{
    if (overrideSec > 0) {
        return overrideSec;
    }
    if (m_clock) {
        return m_clock();
    }
    return QDateTime::currentSecsSinceEpoch();
}

void AutoIrrigationPolicy::setStateText(const QString &text)
{
    if (m_stateText == text) {
        return;
    }
    m_stateText = text;
    emit stateChanged(m_stateText);
}

QString AutoIrrigationPolicy::resolveDeviceId() const
{
    if (!m_targetDeviceId.isEmpty()) {
        return m_targetDeviceId;
    }
    if (m_devices == nullptr) {
        return QString();
    }
    const QList<DeviceState> devices = m_devices->devices();
    for (const DeviceState &state : devices) {
        if (state.source == MqttSource::Simulation) {
            return state.deviceId;
        }
    }
    return QString();
}

void AutoIrrigationPolicy::onSessionChanged(const IrrigationSession &session)
{
    if (!m_enabled) {
        return;
    }
    if (session.mode == IrrigationMode::Automatic && session.isTerminal()) {
        const QString terminalKey = session.lastCommandId.isEmpty()
            ? session.startCommandId : session.lastCommandId;
        if (!m_handledTerminalCommands.contains(terminalKey)) {
            m_handledTerminalCommands.insert(terminalKey);
            const qint64 now = nowSec();
            if (session.state == IrrigationCommandState::Succeeded) {
                m_armed = false; // re-arm only after soil_moisture >= upper limit
                m_cooldownUntilSec = now + m_cooldownSec;
                emit logMessage(QStringLiteral("自动灌溉"),
                                QStringLiteral("自动灌溉完成（command_id=%1）；进入冷却 %2 秒，等待土壤湿度达到上限 %3% 后恢复触发")
                                    .arg(terminalKey).arg(m_cooldownSec)
                                    .arg(m_thresholds.soilMoistureMax));
            } else {
                m_lockedOut = true;
                m_armed = false;
                emit logMessage(QStringLiteral("自动灌溉"),
                                QStringLiteral("自动灌溉命令结束状态=%1（%2）；已停止自动重复下发，需关闭后重新启用自动灌溉")
                                    .arg(irrigationCommandStateLabel(session.state),
                                         session.message));
            }
        }
    }
    evaluate();
}

bool AutoIrrigationPolicy::evaluateTrigger(const DeviceState &state, const QString &deviceId,
                                           qint64 now)
{
    if (m_control == nullptr) {
        setStateText(QStringLiteral("不可用：灌溉控制服务未配置"));
        return false;
    }
    if (!m_brokerConnected) {
        setStateText(QStringLiteral("等待：MQTT 未连接（禁止自动触发/下发）"));
        return false;
    }
    if (state.source != MqttSource::Simulation) {
        setStateText(QStringLiteral("不可用：仅允许模拟设备自动灌溉（当前设备 %1 来源：%2）")
                         .arg(deviceId, sourceToString(state.source)));
        return false;
    }
    if (deviceOnlineLabel(state) != QStringLiteral("在线")) {
        setStateText(QStringLiteral("等待：设备离线（%1）").arg(deviceId));
        return false;
    }
    if (state.hasSoilMoisture && state.lastSoilMoistureReceivedAt <= 0) {
        setStateText(QStringLiteral("等待：土壤湿度数据缺少接收时间，无法判断是否过期"));
        return false;
    }
    if (!state.hasSoilMoisture) {
        setStateText(QStringLiteral("等待：设备 %1 缺少 soil_moisture（禁止用空气湿度/温度/光照替代）")
                         .arg(deviceId));
        return false;
    }
    if (now - state.lastSoilMoistureReceivedAt > m_soilMaxAgeSec
        || now < state.lastSoilMoistureReceivedAt) {
        setStateText(QStringLiteral("等待：土壤湿度数据已过期（超过 %1 秒，禁止触发）")
                         .arg(m_soilMaxAgeSec));
        return false;
    }

    const double soil = state.soilMoisture;
    const double low = m_thresholds.soilMoistureMin;
    const double high = m_thresholds.soilMoistureMax;

    // Hysteresis: reaching the upper threshold re-arms the policy.
    if (soil >= high) {
        if (!m_armed) {
            m_armed = true;
            emit logMessage(QStringLiteral("自动灌溉"),
                            QStringLiteral("土壤湿度 %1% 已达到上限 %2%，迟滞策略恢复等待状态")
                                .arg(soil, 0, 'f', 1).arg(high, 0, 'f', 1));
        }
        setStateText(QStringLiteral("等待：土壤湿度 %1% 已达到上限 %2%，允许下一次低于下限时触发")
                         .arg(soil, 0, 'f', 1).arg(high, 0, 'f', 1));
        return false;
    }
    if (soil >= low) {
        setStateText(QStringLiteral("等待：土壤湿度 %1% 高于下限 %2%")
                         .arg(soil, 0, 'f', 1).arg(low, 0, 'f', 1));
        return false;
    }
    if (!m_armed) {
        setStateText(QStringLiteral("等待：迟滞控制中，土壤湿度需恢复到上限 %1% 后才允许再次触发（当前 %2%）")
                         .arg(high, 0, 'f', 1).arg(soil, 0, 'f', 1));
        return false;
    }
    if (now < m_cooldownUntilSec) {
        setStateText(QStringLiteral("冷却中：还需等待 %1 秒（冷却时间 %2 秒）")
                         .arg(m_cooldownUntilSec - now).arg(m_cooldownSec));
        return false;
    }

    const int duration = qBound(1, m_autoDurationSec, m_maxDurationSec);
    m_armed = false;
    QString error;
    if (!m_control->requestStart(deviceId, duration, IrrigationMode::Automatic, &error)) {
        setStateText(QStringLiteral("触发失败：%1").arg(error));
        emit autoIrrigationBlocked(error);
        return false;
    }
    IrrigationSession session;
    const bool hasSession = m_control->sessionForDevice(deviceId, &session);
    setStateText(QStringLiteral("已触发自动灌溉：土壤湿度 %1% < 下限 %2%，时长 %3 秒，等待设备 ACK（command_id=%4）")
                     .arg(soil, 0, 'f', 1).arg(low, 0, 'f', 1).arg(duration)
                     .arg(hasSession ? session.startCommandId : QStringLiteral("?")));
    emit logMessage(QStringLiteral("自动灌溉"),
                    QStringLiteral("触发自动灌溉 device=%1 soil_moisture=%2% < 下限 %3%，duration=%4s mode=automatic command_id=%5")
                        .arg(deviceId, QString::number(soil, 'f', 1),
                             QString::number(low, 'f', 1))
                        .arg(duration)
                        .arg(hasSession ? session.startCommandId : QStringLiteral("?")));
    if (hasSession) {
        emit autoIrrigationTriggered(deviceId, session.startCommandId);
    }
    return true;
}

void AutoIrrigationPolicy::evaluate(qint64 nowOverride)
{
    if (!m_enabled) {
        setStateText(QStringLiteral("已停用（自动灌溉默认关闭）"));
        return;
    }
    if (m_lockedOut) {
        setStateText(QStringLiteral("已锁定：上次自动灌溉失败/超时/取消，已停止自动重复下发；请关闭后重新启用自动灌溉"));
        return;
    }
    const QString deviceId = resolveDeviceId();
    if (deviceId.isEmpty()) {
        setStateText(QStringLiteral("不可用：未发现模拟设备（仅允许模拟设备自动灌溉）"));
        return;
    }
    if (m_devices == nullptr) {
        setStateText(QStringLiteral("不可用：设备状态管理器未配置"));
        return;
    }

    const qint64 now = nowSec(nowOverride);
    IrrigationSession session;
    if (m_control != nullptr && m_control->sessionForDevice(deviceId, &session)
        && session.isActive()) {
        if (session.mode == IrrigationMode::Manual) {
            setStateText(QStringLiteral("等待：设备 %1 正在执行手动灌溉（command_id=%2，状态=%3）")
                             .arg(deviceId, session.activeCommandId,
                                  irrigationCommandStateLabel(session.state)));
            return;
        }
        if (session.state == IrrigationCommandState::PendingSend
            || session.state == IrrigationCommandState::WaitingAck) {
            setStateText(QStringLiteral("等待设备 ACK：设备 %1 command_id=%2 状态=%3")
                             .arg(deviceId, session.activeCommandId,
                                  irrigationCommandStateLabel(session.state)));
            return;
        }
        if (session.state == IrrigationCommandState::Executing) {
            if (!m_brokerConnected) {
                setStateText(QStringLiteral("自动灌溉执行中：设备 %1 command_id=%2（MQTT 未连接，暂停自动停止命令）")
                                 .arg(deviceId, session.startCommandId));
                return;
            }
            DeviceState state;
            if (m_devices->deviceState(deviceId, &state) && state.source == MqttSource::Simulation
                && state.hasSoilMoisture && state.lastSoilMoistureReceivedAt > 0
                && now - state.lastSoilMoistureReceivedAt <= m_soilMaxAgeSec
                && now >= state.lastSoilMoistureReceivedAt
                && state.soilMoisture >= m_thresholds.soilMoistureMax) {
                QString stopError;
                if (!m_control->requestStop(deviceId, IrrigationMode::Automatic, &stopError)) {
                    setStateText(QStringLiteral("自动灌溉执行中（command_id=%1）；土壤湿度达到上限 %2% 但停止命令未下发：%3")
                                     .arg(session.startCommandId)
                                     .arg(m_thresholds.soilMoistureMax, 0, 'f', 1)
                                     .arg(stopError));
                }
                // If requestStop succeeded, the synchronous sessionChanged
                // signal already updated the state text to "停止命令已发布".
                return;
            }
            setStateText(QStringLiteral("自动灌溉执行中：设备 %1 command_id=%2（计划 %3 秒，仅模拟）")
                             .arg(deviceId, session.startCommandId).arg(session.durationSeconds));
            return;
        }
    }

    DeviceState state;
    if (!m_devices->deviceState(deviceId, &state)) {
        setStateText(QStringLiteral("等待：设备 %1 未上报状态").arg(deviceId));
        return;
    }
    evaluateTrigger(state, deviceId, now);
}

} // namespace PlantCare
