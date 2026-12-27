#ifndef PLANCARE_MAINWINDOW_H
#define PLANCARE_MAINWINDOW_H

#include "../models/devicestatusmanager.h"
#include "../mqtt/mqttclient.h"

#include <QWidget>

class QFile;
class QLabel;
class QLineEdit;
class QPlainTextEdit;
class QPushButton;
class QSpinBox;
class QTableWidget;

namespace PlantCare {

// P1 shell window: broker connection controls, connection status, basic device
// status table and message/status log. It only talks to MqttClient and
// DeviceStatusManager through signals/slots and never handles MQTT packets.
class MainWindow : public QWidget
{
    Q_OBJECT
public:
    explicit MainWindow(QWidget *parent = nullptr);
    ~MainWindow() override;

    void setBrokerDefaults(const QString &host, quint16 port, const QString &clientId);
    void setHeartbeatTimeoutSec(int seconds);
    void setLogFilePath(const QString &path);
    bool autoConnect();

    MqttClient *mqttClient() const { return m_client; }
    DeviceStatusManager *deviceStatusManager() const { return m_deviceManager; }

private slots:
    void onConnectClicked();
    void onDisconnectClicked();
    void onConnectionStateChanged(PlantCare::MqttClient::ConnectionState state,
                                  const QString &detail);
    void onSubscribed(const QString &filter, quint8 qos);
    void onUnsubscribed(const QString &filter);
    void onPublishStatusChanged(qint32 id, const QString &status);
    void onMessageParsed(const PlantCare::MqttMessage &message);
    void onMessageRejected(const QString &topic, const QByteArray &payload,
                           const QString &error);
    void onErrorOccurred(const QString &error);
    void onStaleMessageIgnored(const QString &deviceId, qint64 seq, qint64 lastSeq);
    void onDeviceStateChanged(const PlantCare::DeviceState &state, const QString &reason);

private:
    void buildUi();
    void applyConnectionState(MqttClient::ConnectionState state, const QString &detail);
    void updateSubscriptionLabel();
    void refreshDeviceTable();
    void appendLog(const QString &level, const QString &text);

    QLineEdit *m_hostEdit = nullptr;
    QSpinBox *m_portSpin = nullptr;
    QLineEdit *m_clientIdEdit = nullptr;
    QPushButton *m_connectButton = nullptr;
    QPushButton *m_disconnectButton = nullptr;
    QLabel *m_statusDot = nullptr;
    QLabel *m_statusLabel = nullptr;
    QLabel *m_statusDetailLabel = nullptr;
    QLabel *m_subscriptionLabel = nullptr;
    QTableWidget *m_deviceTable = nullptr;
    QPlainTextEdit *m_logView = nullptr;

    MqttClient *m_client = nullptr;
    DeviceStatusManager *m_deviceManager = nullptr;
    QFile *m_logFile = nullptr;
    int m_subscribedCount = 0;
    int m_receivedCount = 0;
    int m_rejectedCount = 0;
};

} // namespace PlantCare

#endif // PLANCARE_MAINWINDOW_H
