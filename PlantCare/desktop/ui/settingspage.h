#ifndef PLANCARE_SETTINGS_PAGE_H
#define PLANCARE_SETTINGS_PAGE_H

#include "../models/thresholdconfig.h"
#include "../mqtt/mqttclient.h"

#include <QWidget>

class QDoubleSpinBox;
class QLabel;
class QLineEdit;
class QPlainTextEdit;
class QPushButton;
class QSpinBox;

namespace PlantCare {

class ThresholdRepository;

class SettingsPage : public QWidget
{
    Q_OBJECT
public:
    explicit SettingsPage(ThresholdRepository *repository = nullptr, QWidget *parent = nullptr);

    // Loads persisted thresholds (or writes defaults on first launch). Safe to
    // call again; on failure the current configuration is left unchanged.
    bool loadThresholds(QString *error = nullptr, bool *initializedDefaults = nullptr);
    QString databaseStatusMessage() const { return m_databaseStatusMessage; }

    void setBrokerDefaults(const QString &host, quint16 port, const QString &clientId);
    QString brokerHost() const;
    quint16 brokerPort() const;
    QString brokerClientId() const;

    void setConnectionState(MqttClient::ConnectionState state, const QString &detail);
    void setSubscribedCount(int count);
    void appendLogLine(const QString &line);

    CareThresholds thresholds() const { return m_thresholds; }
    void setThresholds(const CareThresholds &thresholds);

signals:
    void connectRequested(const QString &host, quint16 port, const QString &clientId);
    void disconnectRequested();
    void inputError(const QString &message);
    void thresholdsSaved(const PlantCare::CareThresholds &thresholds);
    void databaseError(const QString &message);

private slots:
    void onConnectButtonClicked();
    void onDisconnectButtonClicked();
    void onSaveThresholds();
    void onResetThresholds();

private:
    QDoubleSpinBox *createThresholdSpin(const QString &objectName, double minimum, double maximum,
                                        double decimals, const QString &suffix);
    CareThresholds readThresholdsFromUi() const;
    void applyThresholdsToUi(const CareThresholds &thresholds);
    void updateThresholdsUi();
    void updateSubscriptionLabel();

    // Care thresholds.
    ThresholdRepository *m_repository = nullptr;
    CareThresholds m_thresholds;
    QString m_databaseStatusMessage;
    QDoubleSpinBox *m_tempMinSpin = nullptr;
    QDoubleSpinBox *m_tempMaxSpin = nullptr;
    QDoubleSpinBox *m_airMinSpin = nullptr;
    QDoubleSpinBox *m_airMaxSpin = nullptr;
    QDoubleSpinBox *m_soilMinSpin = nullptr;
    QDoubleSpinBox *m_soilMaxSpin = nullptr;
    QDoubleSpinBox *m_lightMinSpin = nullptr;
    QDoubleSpinBox *m_lightMaxSpin = nullptr;
    QLabel *m_thresholdStatusLabel = nullptr;

    // MQTT configuration / log.
    QLineEdit *m_hostEdit = nullptr;
    QSpinBox *m_portSpin = nullptr;
    QLineEdit *m_clientIdEdit = nullptr;
    QPushButton *m_connectButton = nullptr;
    QPushButton *m_disconnectButton = nullptr;
    QLabel *m_statusDot = nullptr;
    QLabel *m_statusLabel = nullptr;
    QLabel *m_statusDetailLabel = nullptr;
    QLabel *m_subscriptionLabel = nullptr;
    QPlainTextEdit *m_logView = nullptr;
    int m_subscribedCount = 0;
};

} // namespace PlantCare

#endif // PLANCARE_SETTINGS_PAGE_H
