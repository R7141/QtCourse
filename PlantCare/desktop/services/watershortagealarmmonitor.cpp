#include "watershortagealarmmonitor.h"

#include "../models/devicestatusmanager.h"

#include <QDateTime>
#include <QTimer>

namespace PlantCare {

WaterShortageAlarmMonitor::WaterShortageAlarmMonitor(DeviceStatusManager *devices,
                                                     QObject *parent)
    : QObject(parent)
    , m_devices(devices)
    , m_thresholds(CareThresholds::defaults())
    , m_stateText(QStringLiteral("等待：尚未评估缺水告警"))
{
    qRegisterMetaType<PlantCare::AlarmRecord>("PlantCare::AlarmRecord");
    m_timer = new QTimer(this);
    m_timer->setInterval(500);
    connect(m_timer, &QTimer::timeout, this, [this]() { evaluate(); });
    m_timer->start();
}

void WaterShortageAlarmMonitor::setThresholds(const CareThresholds &thresholds)
{
    m_thresholds = thresholds;
    evaluate();
}

void WaterShortageAlarmMonitor::setTargetDeviceId(const QString &deviceId)
{
    const QString trimmed = deviceId.trimmed();
    if (m_targetDeviceId == trimmed) {
        return;
    }
    m_targetDeviceId = trimmed;
    evaluate();
}

void WaterShortageAlarmMonitor::setSoilMaxAgeSec(int seconds)
{
    m_soilMaxAgeSec = qBound(1, seconds, 86400);
    evaluate();
}

void WaterShortageAlarmMonitor::setBrokerConnected(bool connected)
{
    if (m_brokerConnected == connected) {
        return;
    }
    m_brokerConnected = connected;
    evaluate();
}

void WaterShortageAlarmMonitor::restoreFromHistory(const QVector<AlarmRecord> &records)
{
    // Records are expected newest first (AlarmRepository::loadRecent order).
    m_active = false;
    m_activeDeviceId.clear();
    m_activeSoilMoisture = 0.0;
    m_activeLowThreshold = 0.0;
    for (const AlarmRecord &record : records) {
        if (record.alarmType != QLatin1String("water_shortage")) {
            continue;
        }
        if (record.event == QLatin1String("triggered")) {
            m_active = true;
            m_activeDeviceId = record.deviceId;
            m_activeSoilMoisture = record.soilMoisture;
            m_activeLowThreshold = record.threshold;
        }
        break; // most recent water shortage event decides the current state
    }
    evaluate();
}

void WaterShortageAlarmMonitor::setClock(const std::function<qint64()> &clock)
{
    m_clock = clock;
}

void WaterShortageAlarmMonitor::setEvaluationTimerEnabled(bool enabled)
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

qint64 WaterShortageAlarmMonitor::nowSec(qint64 overrideSec) const
{
    if (overrideSec > 0) {
        return overrideSec;
    }
    if (m_clock) {
        return m_clock();
    }
    return QDateTime::currentSecsSinceEpoch();
}

void WaterShortageAlarmMonitor::setStateText(const QString &text)
{
    if (m_stateText == text) {
        return;
    }
    m_stateText = text;
    emit statusChanged(m_stateText);
}

QString WaterShortageAlarmMonitor::resolveDeviceId() const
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

bool WaterShortageAlarmMonitor::dataUsable(const DeviceState &state, const QString &deviceId,
                                           qint64 now, QString *reason) const
{
    if (state.source != MqttSource::Simulation) {
        if (reason != nullptr) {
            *reason = QStringLiteral("仅模拟设备可判定缺水告警（当前设备 %1 来源：%2）")
                          .arg(deviceId, sourceToString(state.source));
        }
        return false;
    }
    if (deviceOnlineLabel(state) != QStringLiteral("在线")) {
        if (reason != nullptr) {
            *reason = QStringLiteral("设备离线（%1）").arg(deviceId);
        }
        return false;
    }
    if (!state.hasSoilMoisture) {
        if (reason != nullptr) {
            *reason = QStringLiteral("缺少 soil_moisture（禁止用空气湿度/温度/光照替代）");
        }
        return false;
    }
    if (state.lastSoilMoistureReceivedAt <= 0) {
        if (reason != nullptr) {
            *reason = QStringLiteral("土壤湿度数据缺少接收时间");
        }
        return false;
    }
    if (now - state.lastSoilMoistureReceivedAt > m_soilMaxAgeSec
        || now < state.lastSoilMoistureReceivedAt) {
        if (reason != nullptr) {
            *reason = QStringLiteral("土壤湿度数据已过期（超过 %1 秒）").arg(m_soilMaxAgeSec);
        }
        return false;
    }
    if (reason != nullptr) {
        reason->clear();
    }
    return true;
}

AlarmRecord WaterShortageAlarmMonitor::makeRecord(const QString &deviceId, const QString &event,
                                                  const QString &level, double soilMoisture,
                                                  double threshold,
                                                  const QString &message) const
{
    AlarmRecord record;
    record.timestamp = QDateTime::currentDateTime().toString(
        QStringLiteral("yyyy-MM-dd HH:mm:ss"));
    record.deviceId = deviceId;
    record.alarmType = QStringLiteral("water_shortage");
    record.event = event;
    record.level = level;
    record.source = QStringLiteral("simulation");
    record.hasSoilMoisture = true;
    record.soilMoisture = soilMoisture;
    record.hasThreshold = true;
    record.threshold = threshold;
    record.message = message;
    record.createdAt = QDateTime::currentDateTime().toString(Qt::ISODateWithMs);
    return record;
}

void WaterShortageAlarmMonitor::evaluate(qint64 nowOverride)
{
    const qint64 now = nowSec(nowOverride);
    const double low = m_thresholds.soilMoistureMin;
    const double high = m_thresholds.soilMoistureMax;
    if (m_devices == nullptr) {
        setStateText(QStringLiteral("不可用：设备状态管理器未配置"));
        return;
    }

    if (m_active) {
        DeviceState state;
        const bool hasState = m_devices->deviceState(m_activeDeviceId, &state);
        if (!m_brokerConnected) {
            setStateText(QStringLiteral("缺水告警保持：设备 %1（MQTT 未连接，无法获取新数据确认恢复）")
                             .arg(m_activeDeviceId));
            return;
        }
        QString reason;
        if (!hasState) {
            setStateText(QStringLiteral("缺水告警保持：设备 %1 暂无状态，无法确认恢复")
                             .arg(m_activeDeviceId));
            return;
        }
        if (!dataUsable(state, m_activeDeviceId, now, &reason)) {
            setStateText(QStringLiteral("缺水告警保持：设备 %1 %2，无法确认恢复")
                             .arg(m_activeDeviceId, reason));
            return;
        }
        if (state.soilMoisture < high) {
            setStateText(QStringLiteral("缺水告警：设备 %1 土壤湿度 %2% 低于下限 %3%（仅模拟土壤湿度），待恢复至上限 %4%")
                             .arg(m_activeDeviceId)
                             .arg(state.soilMoisture, 0, 'f', 1)
                             .arg(low, 0, 'f', 1)
                             .arg(high, 0, 'f', 1));
            return;
        }
        // Recovery: fresh valid soil_moisture reached the upper threshold.
        const QString message =
            QStringLiteral("缺水告警恢复：土壤湿度 %1% 已达到上限 %2%（设备 %3，仅模拟土壤湿度）")
                .arg(state.soilMoisture, 0, 'f', 1)
                .arg(high, 0, 'f', 1)
                .arg(m_activeDeviceId);
        const AlarmRecord record = makeRecord(m_activeDeviceId, QStringLiteral("recovered"),
                                              QStringLiteral("info"), state.soilMoisture, high,
                                              message);
        m_active = false;
        m_activeDeviceId.clear();
        m_activeSoilMoisture = 0.0;
        m_activeLowThreshold = 0.0;
        emit alarmRecordCreated(record);
        emit logMessage(QStringLiteral("告警"), message);
        // Continue to evaluate the currently selected target (it may already
        // be below the lower threshold again).
    }

    if (!m_brokerConnected) {
        setStateText(QStringLiteral("等待：MQTT 未连接（禁止评估/触发缺水告警）"));
        return;
    }

    const QString deviceId = resolveDeviceId();
    if (deviceId.isEmpty()) {
        setStateText(QStringLiteral("等待：未发现模拟设备（仅模拟设备可判定缺水告警）"));
        return;
    }
    DeviceState state;
    if (!m_devices->deviceState(deviceId, &state)) {
        setStateText(QStringLiteral("等待：设备 %1 未上报状态，不判定缺水").arg(deviceId));
        return;
    }
    QString reason;
    if (!dataUsable(state, deviceId, now, &reason)) {
        setStateText(QStringLiteral("等待：%1（不判定缺水）").arg(reason));
        return;
    }

    const double soil = state.soilMoisture;
    if (soil < low) {
        const QString message =
            QStringLiteral("缺水告警：土壤湿度 %1% 低于下限 %2%（设备 %3，仅模拟土壤湿度；达到上限 %4% 后恢复）")
                .arg(soil, 0, 'f', 1)
                .arg(low, 0, 'f', 1)
                .arg(deviceId)
                .arg(high, 0, 'f', 1);
        const AlarmRecord record = makeRecord(deviceId, QStringLiteral("triggered"),
                                              QStringLiteral("warning"), soil, low, message);
        m_active = true;
        m_activeDeviceId = deviceId;
        m_activeSoilMoisture = soil;
        m_activeLowThreshold = low;
        emit alarmRecordCreated(record);
        emit logMessage(QStringLiteral("告警"), message);
        setStateText(QStringLiteral("缺水告警：设备 %1 土壤湿度 %2% 低于下限 %3%（仅模拟土壤湿度），待恢复至上限 %4%")
                         .arg(deviceId)
                         .arg(soil, 0, 'f', 1)
                         .arg(low, 0, 'f', 1)
                         .arg(high, 0, 'f', 1));
        return;
    }
    setStateText(QStringLiteral("正常：设备 %1 土壤湿度 %2% 不低于下限 %3%（仅模拟土壤湿度，上限 %4%）")
                     .arg(deviceId)
                     .arg(soil, 0, 'f', 1)
                     .arg(low, 0, 'f', 1)
                     .arg(high, 0, 'f', 1));
}

} // namespace PlantCare
