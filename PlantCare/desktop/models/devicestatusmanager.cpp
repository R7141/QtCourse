#include "devicestatusmanager.h"

#include <QDateTime>
#include <QTimer>

#include <algorithm>

namespace PlantCare {

QString deviceOnlineLabel(const DeviceState &state)
{
    if (state.heartbeatTimedOut) {
        return QStringLiteral("超时");
    }
    if (state.online) {
        return QStringLiteral("在线");
    }
    if (state.hasStatus || state.hasHeartbeat) {
        return QStringLiteral("离线");
    }
    return QStringLiteral("未知");
}

DeviceStatusManager::DeviceStatusManager(int heartbeatTimeoutSec, QObject *parent)
    : QObject(parent)
    , m_timeoutSec(qMax(1, heartbeatTimeoutSec))
{
    qRegisterMetaType<PlantCare::DeviceState>("PlantCare::DeviceState");

    m_timer = new QTimer(this);
    m_timer->setInterval(1000);
    connect(m_timer, &QTimer::timeout, this, [this]() { checkHeartbeatTimeouts(); });
    m_timer->start();
}

int DeviceStatusManager::heartbeatTimeoutSec() const
{
    return m_timeoutSec;
}

void DeviceStatusManager::setHeartbeatTimeoutSec(int seconds)
{
    m_timeoutSec = qMax(1, seconds);
}

bool DeviceStatusManager::applyMessage(const MqttMessage &message, qint64 receivedAtSec)
{
    const qint64 receivedAt = receivedAtSec > 0
        ? receivedAtSec : QDateTime::currentSecsSinceEpoch();

    auto it = m_states.find(message.deviceId);
    if (it == m_states.end()) {
        DeviceState fresh;
        fresh.deviceId = message.deviceId;
        it = m_states.insert(message.deviceId, fresh);
    }
    DeviceState &state = it.value();

    // Reject older or duplicate sequence numbers before touching any field.
    if (state.lastSeq >= 0 && message.seq <= state.lastSeq) {
        emit staleMessageIgnored(message.deviceId, message.seq, state.lastSeq);
        return false;
    }

    state.source = message.source;
    state.lastSeq = message.seq;
    state.lastMsgType = messageTypeToString(message.type);
    state.lastMessageTimestamp = message.timestamp;
    state.lastMessageReceivedAt = receivedAt;

    QString reason;
    switch (message.type) {
    case MqttMessageType::Telemetry:
        // Refresh sensor fields from this telemetry message only. A field not
        // present means "no data" for the device's latest telemetry; never copy
        // air_humidity into soil_moisture or show a missing value as 0.
        state.hasTemperature = message.payload.contains(QStringLiteral("temperature"));
        state.temperature = state.hasTemperature
            ? message.payload.value(QStringLiteral("temperature")).toDouble() : 0.0;
        state.hasAirHumidity = message.payload.contains(QStringLiteral("air_humidity"));
        state.airHumidity = state.hasAirHumidity
            ? message.payload.value(QStringLiteral("air_humidity")).toDouble() : 0.0;
        state.hasLight = message.payload.contains(QStringLiteral("light"));
        state.light = state.hasLight
            ? message.payload.value(QStringLiteral("light")).toDouble() : 0.0;
        state.hasSoilMoisture = message.payload.contains(QStringLiteral("soil_moisture"));
        state.soilMoisture = state.hasSoilMoisture
            ? message.payload.value(QStringLiteral("soil_moisture")).toDouble() : 0.0;
        state.lastTelemetryReceivedAt = receivedAt;
        state.lastSoilMoistureReceivedAt = state.hasSoilMoisture ? receivedAt : 0;
        reason = QStringLiteral("telemetry");
        break;
    case MqttMessageType::Status: {
        const bool online = message.payload.value(QStringLiteral("online")).toBool();
        state.hasStatus = true;
        state.heartbeatTimedOut = false;
        state.online = online;
        state.lastStatusDetail = online ? QStringLiteral("status: online")
                                        : QStringLiteral("status: offline");
        reason = state.lastStatusDetail;
        break;
    }
    case MqttMessageType::Heartbeat:
        state.hasHeartbeat = true;
        state.heartbeatTimedOut = false;
        state.online = true;
        state.lastHeartbeatTimestamp = message.timestamp;
        state.lastHeartbeatReceivedAt = receivedAt;
        state.lastStatusDetail = QStringLiteral("heartbeat");
        reason = QStringLiteral("heartbeat");
        break;
    case MqttMessageType::Ack:
        reason = QStringLiteral("ack");
        break;
    case MqttMessageType::Alarm:
        reason = QStringLiteral("alarm");
        break;
    }

    emit deviceStateChanged(state, reason);
    return true;
}

void DeviceStatusManager::checkHeartbeatTimeouts(qint64 nowSec)
{
    const qint64 now = nowSec > 0 ? nowSec : QDateTime::currentSecsSinceEpoch();
    for (auto it = m_states.begin(); it != m_states.end(); ++it) {
        DeviceState &state = it.value();
        if (!state.online || !state.hasHeartbeat || state.heartbeatTimedOut) {
            continue;
        }
        if (now >= state.lastHeartbeatReceivedAt
            && (now - state.lastHeartbeatReceivedAt) >= m_timeoutSec) {
            state.online = false;
            state.heartbeatTimedOut = true;
            state.lastStatusDetail = QStringLiteral("heartbeat timeout");
            emit heartbeatTimedOut(state.deviceId);
            emit deviceStateChanged(state, QStringLiteral("heartbeat timeout"));
        }
    }
}

QList<DeviceState> DeviceStatusManager::devices() const
{
    QList<DeviceState> result = m_states.values();
    std::sort(result.begin(), result.end(),
              [](const DeviceState &a, const DeviceState &b) {
                  return a.deviceId < b.deviceId;
              });
    return result;
}

bool DeviceStatusManager::deviceState(const QString &deviceId, DeviceState *out) const
{
    const auto it = m_states.constFind(deviceId);
    if (it == m_states.constEnd()) {
        return false;
    }
    if (out != nullptr) {
        *out = it.value();
    }
    return true;
}

int DeviceStatusManager::deviceCount() const
{
    return m_states.size();
}

void DeviceStatusManager::clear()
{
    m_states.clear();
}

} // namespace PlantCare
