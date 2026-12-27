#include "mqttclient.h"

#include "mqttprotocol.h"

#include <QMqttTopicFilter>
#include <QMqttTopicName>
#include <QTimer>

namespace PlantCare {

MqttClient::MqttClient(QObject *parent)
    : QObject(parent)
{
    qRegisterMetaType<PlantCare::MqttMessage>("PlantCare::MqttMessage");
    qRegisterMetaType<PlantCare::MqttClient::ConnectionState>(
        "PlantCare::MqttClient::ConnectionState");

    m_client = new QMqttClient(this);
    m_client->setProtocolVersion(QMqttClient::MQTT_3_1_1);
    m_client->setKeepAlive(30);
    m_client->setCleanSession(true);
    m_client->setAutoKeepAlive(true);

    m_reconnectTimer = new QTimer(this);
    m_reconnectTimer->setSingleShot(true);
    connect(m_reconnectTimer, &QTimer::timeout, this, &MqttClient::onReconnectTimeout);

    m_connectTimer = new QTimer(this);
    m_connectTimer->setSingleShot(true);
    connect(m_connectTimer, &QTimer::timeout, this, &MqttClient::onConnectTimeout);

    connect(m_client, &QMqttClient::connected, this, &MqttClient::handleBrokerConnected);
    connect(m_client, &QMqttClient::disconnected, this, [this]() {
        handleLinkDown(QStringLiteral("连接已断开"));
    });
    connect(m_client, &QMqttClient::stateChanged, this, &MqttClient::handleMqttStateChanged);
    connect(m_client, &QMqttClient::errorChanged, this, &MqttClient::handleMqttError);
    connect(m_client, &QMqttClient::messageReceived, this,
            [this](const QByteArray &payload, const QMqttTopicName &topic) {
                handleIncoming(topic.name(), payload);
            });
    connect(m_client, &QMqttClient::messageStatusChanged, this,
            [this](qint32 id, QMqtt::MessageStatus status,
                   const QMqttMessageStatusProperties &) {
                handlePublishStatus(id, status);
            });
}

MqttClient::~MqttClient() = default;

void MqttClient::connectToBroker(const QString &host, quint16 port, const QString &clientId)
{
    if (m_state != ConnectionState::Disconnected) {
        emit errorOccurred(QStringLiteral("当前不是未连接状态，请先断开再重新连接"));
        return;
    }
    const QString trimmedHost = host.trimmed();
    const QString trimmedClientId = clientId.trimmed();
    if (trimmedHost.isEmpty()) {
        emit errorOccurred(QStringLiteral("Broker 地址不能为空"));
        return;
    }
    if (port == 0) {
        emit errorOccurred(QStringLiteral("Broker 端口必须在 1..65535 之间"));
        return;
    }
    if (trimmedClientId.isEmpty()) {
        emit errorOccurred(QStringLiteral("Client ID 不能为空"));
        return;
    }

    m_host = trimmedHost;
    m_port = port;
    m_clientId = trimmedClientId;
    m_wantConnected = true;
    m_wasReconnecting = false;
    m_reconnectAttempt = 0;
    m_reconnectTimer->stop();
    m_connectTimer->stop();
    doConnect();
}

void MqttClient::disconnectFromBroker()
{
    m_wantConnected = false;
    m_wasReconnecting = false;
    m_reconnectAttempt = 0;
    m_reconnectTimer->stop();
    m_connectTimer->stop();
    m_connecting = false;
    m_sessionActive = false;
    clearSubscriptionRefs();
    if (m_client->state() != QMqttClient::Disconnected) {
        m_client->disconnectFromHost();
    }
    setState(ConnectionState::Disconnected, QStringLiteral("已断开"));
}

bool MqttClient::isConnected() const
{
    return m_state == ConnectionState::Connected
        && m_client->state() == QMqttClient::Connected;
}

MqttClient::ConnectionState MqttClient::state() const
{
    return m_state;
}

QString MqttClient::stateKey() const
{
    switch (m_state) {
    case ConnectionState::Disconnected: return QStringLiteral("disconnected");
    case ConnectionState::Connecting: return QStringLiteral("connecting");
    case ConnectionState::Connected: return QStringLiteral("connected");
    case ConnectionState::Reconnecting: return QStringLiteral("reconnecting");
    case ConnectionState::Error: return QStringLiteral("error");
    }
    return QStringLiteral("unknown");
}

QString MqttClient::host() const
{
    return m_host;
}

quint16 MqttClient::port() const
{
    return m_port;
}

QString MqttClient::clientId() const
{
    return m_clientId;
}

void MqttClient::subscribeTopic(const QString &filter, quint8 qos)
{
    const QString trimmed = filter.trimmed();
    if (trimmed.isEmpty()) {
        emit errorOccurred(QStringLiteral("订阅 Topic 不能为空"));
        return;
    }
    m_desiredSubs.insert(trimmed, qos);
    if (isConnected()) {
        sendSubscribe(trimmed, qos);
    }
}

void MqttClient::unsubscribeTopic(const QString &filter)
{
    m_desiredSubs.remove(filter);
    if (isConnected()) {
        m_client->unsubscribe(QMqttTopicFilter(filter));
        m_subscriptions.remove(filter);
        emit unsubscribed(filter);
    }
}

QMap<QString, quint8> MqttClient::desiredSubscriptions() const
{
    return m_desiredSubs;
}

qint32 MqttClient::publish(const QString &topic, const QByteArray &payload, quint8 qos,
                           bool retain)
{
    if (!isConnected()) {
        emit errorOccurred(QStringLiteral("发布失败: 未连接到 Broker"));
        return -1;
    }
    if (topic.trimmed().isEmpty()) {
        emit errorOccurred(QStringLiteral("发布失败: Topic 不能为空"));
        return -1;
    }
    if (qos > 2) {
        emit errorOccurred(QStringLiteral("发布失败: QoS 必须为 0、1 或 2"));
        return -1;
    }
    const qint32 id = m_client->publish(QMqttTopicName(topic.trimmed()), payload, qos, retain);
    if (id < 0) {
        emit errorOccurred(QStringLiteral("发布失败: QMqttClient 拒绝了发布请求"));
        return -1;
    }
    emit publishStatusChanged(id, QStringLiteral("已提交"));
    return id;
}

void MqttClient::setReconnectDelays(int baseMs, int maxMs)
{
    m_baseDelayMs = qMax(100, baseMs);
    m_maxDelayMs = qMax(m_baseDelayMs, maxMs);
}

void MqttClient::setConnectTimeoutMs(int timeoutMs)
{
    m_connectTimeoutMs = qMax(1000, timeoutMs);
}

void MqttClient::doConnect()
{
    if (!m_wantConnected) {
        return;
    }
    if (m_client->state() != QMqttClient::Disconnected) {
        m_client->disconnectFromHost();
    }
    m_client->setProtocolVersion(QMqttClient::MQTT_3_1_1);
    m_client->setKeepAlive(30);
    m_client->setCleanSession(true);
    m_client->setAutoKeepAlive(true);
    m_client->setHostname(m_host);
    m_client->setPort(m_port);
    m_client->setClientId(m_clientId);

    m_connecting = true;
    m_sessionActive = false;
    const QString detail = m_wasReconnecting
        ? QStringLiteral("正在重新连接 %1:%2（第 %3 次）")
              .arg(m_host).arg(m_port).arg(m_reconnectAttempt)
        : QStringLiteral("正在连接 %1:%2 ...").arg(m_host).arg(m_port);
    setState(ConnectionState::Connecting, detail);
    m_connectTimer->start(m_connectTimeoutMs);
    m_client->connectToHost();
}

void MqttClient::onReconnectTimeout()
{
    if (!m_wantConnected) {
        return;
    }
    doConnect();
}

void MqttClient::onConnectTimeout()
{
    if (!m_connecting) {
        return;
    }
    const QString reason = QStringLiteral("连接超时（%1 ms）").arg(m_connectTimeoutMs);
    emit errorOccurred(reason);
    handleLinkDown(reason);
}

void MqttClient::setState(ConnectionState newState, const QString &detail)
{
    m_state = newState;
    emit connectionStateChanged(m_state, detail);
}

void MqttClient::handleBrokerConnected()
{
    if (!m_wantConnected) {
        m_client->disconnectFromHost();
        return;
    }
    m_connecting = false;
    m_sessionActive = true;
    m_connectTimer->stop();
    m_reconnectTimer->stop();
    m_reconnectAttempt = 0;

    const QString detail = m_wasReconnecting
        ? QStringLiteral("重新连接成功 · %1:%2").arg(m_host).arg(m_port)
        : QStringLiteral("已连接 · %1:%2").arg(m_host).arg(m_port);
    m_wasReconnecting = false;
    setState(ConnectionState::Connected, detail);
    sendSubscriptions();
}

void MqttClient::handleLinkDown(const QString &reason)
{
    if (!m_connecting && !m_sessionActive) {
        if (!m_wantConnected && m_state != ConnectionState::Disconnected) {
            setState(ConnectionState::Disconnected, reason);
        }
        return;
    }

    m_connectTimer->stop();
    m_connecting = false;
    m_sessionActive = false;
    clearSubscriptionRefs();
    if (m_client->state() != QMqttClient::Disconnected) {
        m_client->disconnectFromHost();
    }

    if (m_wantConnected) {
        scheduleReconnect(reason.isEmpty() ? QStringLiteral("连接已断开") : reason);
    } else {
        m_reconnectTimer->stop();
        setState(ConnectionState::Disconnected,
                 reason.isEmpty() ? QStringLiteral("已断开") : reason);
    }
}

void MqttClient::handleMqttStateChanged(QMqttClient::ClientState state)
{
    if (state == QMqttClient::Disconnected) {
        if (m_connecting || m_sessionActive) {
            handleLinkDown(QStringLiteral("连接已断开"));
        } else if (!m_wantConnected && m_state != ConnectionState::Disconnected) {
            setState(ConnectionState::Disconnected, QStringLiteral("已断开"));
        }
    }
}

void MqttClient::handleMqttError(QMqttClient::ClientError error)
{
    if (error == QMqttClient::NoError) {
        return;
    }
    const QString text = clientErrorText(error);
    if (m_connecting) {
        const QString reason = QStringLiteral("连接失败: %1").arg(text);
        emit errorOccurred(QStringLiteral("%1（%2:%3）").arg(reason, m_host).arg(m_port));
        // Do not tear down/reconnect synchronously from inside QMqttClient's
        // errorChanged emission; schedule it on the next event-loop turn.
        QTimer::singleShot(0, this, [this, reason]() { handleLinkDown(reason); });
    } else if (m_sessionActive && m_client->state() != QMqttClient::Connected) {
        const QString reason = QStringLiteral("连接异常: %1").arg(text);
        emit errorOccurred(reason);
        QTimer::singleShot(0, this, [this, reason]() { handleLinkDown(reason); });
    } else {
        emit errorOccurred(QStringLiteral("MQTT 错误: %1").arg(text));
    }
}

void MqttClient::handleIncoming(const QString &topic, const QByteArray &payload)
{
    const MqttParseResult result = MqttProtocol::parseMessage(topic, payload);
    if (result.ok) {
        emit messageParsed(result.message);
    } else {
        emit messageRejected(topic, payload, result.error);
    }
}

void MqttClient::handlePublishStatus(qint32 id, QMqtt::MessageStatus status)
{
    emit publishStatusChanged(id, publishStatusText(status));
}

void MqttClient::scheduleReconnect(const QString &reason)
{
    if (!m_wantConnected) {
        return;
    }
    if (m_reconnectTimer->isActive()) {
        return;
    }
    m_wasReconnecting = true;

    qint64 delay = m_baseDelayMs;
    for (int i = 0; i < m_reconnectAttempt && delay < m_maxDelayMs; ++i) {
        delay *= 2;
        if (delay >= m_maxDelayMs) {
            delay = m_maxDelayMs;
            break;
        }
    }
    delay = qMin<qint64>(delay, m_maxDelayMs);
    ++m_reconnectAttempt;

    setState(ConnectionState::Reconnecting,
             QStringLiteral("%1；%2 ms 后重连").arg(reason).arg(delay));
    m_reconnectTimer->start(static_cast<int>(delay));
}

void MqttClient::sendSubscriptions()
{
    if (!isConnected()) {
        return;
    }
    for (auto it = m_desiredSubs.constBegin(); it != m_desiredSubs.constEnd(); ++it) {
        sendSubscribe(it.key(), it.value());
    }
}

void MqttClient::sendSubscribe(const QString &filter, quint8 qos)
{
    if (!isConnected()) {
        return;
    }
    QMqttSubscription *sub = m_client->subscribe(QMqttTopicFilter(filter), qos);
    if (sub == nullptr) {
        emit errorOccurred(QStringLiteral("订阅失败: %1（QMqttClient 未返回订阅对象）").arg(filter));
        return;
    }
    m_subscriptions.insert(filter, sub);
    connect(sub, &QMqttSubscription::stateChanged, this,
            [this, filter, sub](QMqttSubscription::SubscriptionState subState) {
        if (m_subscriptions.value(filter).data() != sub) {
            return;
        }
        if (subState == QMqttSubscription::Subscribed) {
            emit subscribed(filter, sub->qos());
        } else if (subState == QMqttSubscription::Error) {
            emit errorOccurred(QStringLiteral("订阅失败（Broker 拒绝或断开）: %1").arg(filter));
        }
    });
    if (sub->state() == QMqttSubscription::Subscribed) {
        emit subscribed(filter, sub->qos());
    }
}

void MqttClient::clearSubscriptionRefs()
{
    m_subscriptions.clear();
}

QString MqttClient::clientErrorText(QMqttClient::ClientError error)
{
    switch (error) {
    case QMqttClient::NoError: return QStringLiteral("无错误");
    case QMqttClient::InvalidProtocolVersion: return QStringLiteral("协议版本无效");
    case QMqttClient::IdRejected: return QStringLiteral("Client ID 被 Broker 拒绝");
    case QMqttClient::ServerUnavailable: return QStringLiteral("Broker 不可用");
    case QMqttClient::BadUsernameOrPassword: return QStringLiteral("用户名或密码错误");
    case QMqttClient::NotAuthorized: return QStringLiteral("未授权");
    case QMqttClient::TransportInvalid: return QStringLiteral("传输层错误（Broker 不可达或连接中断）");
    case QMqttClient::ProtocolViolation: return QStringLiteral("协议违规");
    case QMqttClient::UnknownError: return QStringLiteral("未知错误");
    case QMqttClient::Mqtt5SpecificError: return QStringLiteral("MQTT 5 特定错误");
    }
    return QStringLiteral("未知错误(%1)").arg(static_cast<int>(error));
}

QString MqttClient::publishStatusText(QMqtt::MessageStatus status)
{
    switch (status) {
    case QMqtt::MessageStatus::Unknown: return QStringLiteral("未知");
    case QMqtt::MessageStatus::Published: return QStringLiteral("已发布");
    case QMqtt::MessageStatus::Acknowledged: return QStringLiteral("已确认");
    case QMqtt::MessageStatus::Received: return QStringLiteral("已接收");
    case QMqtt::MessageStatus::Released: return QStringLiteral("已释放");
    case QMqtt::MessageStatus::Completed: return QStringLiteral("已完成");
    }
    return QStringLiteral("未知");
}

} // namespace PlantCare
