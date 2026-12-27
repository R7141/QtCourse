#ifndef PLANCARE_MQTT_CLIENT_H
#define PLANCARE_MQTT_CLIENT_H

#include "mqttmessage.h"

#include <QMqttClient>
#include <QMqttSubscription>
#include <QMap>
#include <QObject>
#include <QPointer>
#include <QString>

class QTimer;

namespace PlantCare {

// Qt MQTT wrapper for the PlantCare desktop client.
//
// Responsibilities:
//  - configure broker host/port/client ID and connect asynchronously;
//  - resubscribe desired topic filters on every (re)connect;
//  - parse incoming payloads through MqttProtocol and emit typed signals;
//  - report connection state changes, errors and publish/subscribe results;
//  - reconnect with a non-blocking QTimer backoff after connection loss.
//
// The class never blocks the UI thread and never touches widgets.
class MqttClient : public QObject
{
    Q_OBJECT
public:
    enum class ConnectionState {
        Disconnected,
        Connecting,
        Connected,
        Reconnecting,
        Error
    };
    Q_ENUM(ConnectionState)

    explicit MqttClient(QObject *parent = nullptr);
    ~MqttClient() override;

    // Connect using host/port/clientId. Must be called while Disconnected.
    void connectToBroker(const QString &host, quint16 port, const QString &clientId);
    // User initiated disconnect; suppresses automatic reconnect.
    void disconnectFromBroker();

    bool isConnected() const;
    ConnectionState state() const;
    QString stateKey() const; // "disconnected"/"connecting"/"connected"/"reconnecting"/"error"
    QString host() const;
    quint16 port() const;
    QString clientId() const;

    // Desired subscriptions. Stored even while disconnected and (re)applied
    // after every successful connection. Default QoS is 1.
    void subscribeTopic(const QString &filter, quint8 qos = 1);
    void unsubscribeTopic(const QString &filter);
    QMap<QString, quint8> desiredSubscriptions() const;

    // Publish a message. Returns the Qt MQTT publish id, or -1 on failure.
    // Never blocks. QoS 0/1 are forwarded to QMqttClient.
    qint32 publish(const QString &topic, const QByteArray &payload, quint8 qos = 1,
                   bool retain = false);

    // Reconnect backoff (defaults 1000 ms, doubling up to 5000 ms).
    void setReconnectDelays(int baseMs, int maxMs);
    void setConnectTimeoutMs(int timeoutMs);

signals:
    void connectionStateChanged(PlantCare::MqttClient::ConnectionState state,
                                const QString &detail);
    void subscribed(const QString &filter, quint8 grantedQos);
    void unsubscribed(const QString &filter);
    void publishStatusChanged(qint32 id, const QString &status);
    void messageParsed(const PlantCare::MqttMessage &message);
    void messageRejected(const QString &topic, const QByteArray &payload,
                         const QString &error);
    void errorOccurred(const QString &error);

private slots:
    void doConnect();
    void onReconnectTimeout();
    void onConnectTimeout();

private:
    void setState(ConnectionState newState, const QString &detail);
    void handleBrokerConnected();
    void handleLinkDown(const QString &reason);
    void handleMqttStateChanged(QMqttClient::ClientState state);
    void handleMqttError(QMqttClient::ClientError error);
    void handleIncoming(const QString &topic, const QByteArray &payload);
    void handlePublishStatus(qint32 id, QMqtt::MessageStatus status);
    void scheduleReconnect(const QString &reason);
    void sendSubscriptions();
    void sendSubscribe(const QString &filter, quint8 qos);
    void clearSubscriptionRefs();
    static QString clientErrorText(QMqttClient::ClientError error);
    static QString publishStatusText(QMqtt::MessageStatus status);

    QMqttClient *m_client = nullptr;
    QTimer *m_reconnectTimer = nullptr;
    QTimer *m_connectTimer = nullptr;

    QString m_host;
    quint16 m_port = 1883;
    QString m_clientId;
    ConnectionState m_state = ConnectionState::Disconnected;

    bool m_wantConnected = false;
    bool m_connecting = false;      // TCP/MQTT connect in progress
    bool m_sessionActive = false;   // CONNECTED and not yet handled as down
    bool m_wasReconnecting = false; // next successful connect is a reconnect
    int m_reconnectAttempt = 0;
    int m_baseDelayMs = 1000;
    int m_maxDelayMs = 5000;
    int m_connectTimeoutMs = 6000;

    QMap<QString, quint8> m_desiredSubs;
    QHash<QString, QPointer<QMqttSubscription>> m_subscriptions;
};

} // namespace PlantCare

Q_DECLARE_METATYPE(PlantCare::MqttClient::ConnectionState)

#endif // PLANCARE_MQTT_CLIENT_H
