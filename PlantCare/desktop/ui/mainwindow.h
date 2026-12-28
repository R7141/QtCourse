#ifndef PLANCARE_MAINWINDOW_H
#define PLANCARE_MAINWINDOW_H

#include "../models/devicestatusmanager.h"
#include "../models/thresholdconfig.h"
#include "../mqtt/mqttclient.h"

#include <QStringList>
#include <QWidget>

class QFile;
class QLabel;
class QPushButton;
class QStackedWidget;

namespace PlantCare {

class AlarmRepository;
class AutoIrrigationPolicy;
class DatabaseManager;
class DevicePage;
class EnvironmentPage;
class IrrigationCommandPublisher;
class IrrigationControlService;
class IrrigationRepository;
class MqttIrrigationPublisher;
class PlantRepository;
class TelemetryRepository;
class ThresholdRepository;
class HomePage;
class IrrigationPage;
class PlantPage;
class PlantProfileModel;
class SettingsPage;
class WaterShortageAlarmMonitor;
struct AlarmRecord;

// Main application shell: fixed left navigation, top status bar and six pages.
// MQTT protocol/connection logic stays in MqttClient/DeviceStatusManager; this
// window only coordinates signals, pages and the optional UI log file.
class MainWindow : public QWidget
{
    Q_OBJECT
public:
    enum class Page {
        Home = 0,
        Environment = 1,
        Irrigation = 2,
        Devices = 3,
        Plants = 4,
        Settings = 5
    };
    Q_ENUM(Page)

    // databasePath empty uses the per-user application data path
    // (QStandardPaths::AppDataLocation/plantcare.db). Tests and integration
    // pass an explicit temporary path so the formal user database is untouched.
    explicit MainWindow(const QString &databasePath = QString(), QWidget *parent = nullptr);
    ~MainWindow() override;

    DatabaseManager *databaseManager() const { return m_database; }
    PlantRepository *plantRepository() const { return m_plantRepository; }
    ThresholdRepository *thresholdRepository() const { return m_thresholdRepository; }
    TelemetryRepository *telemetryRepository() const { return m_telemetryRepository; }
    IrrigationRepository *irrigationRepository() const { return m_irrigationRepository; }
    AlarmRepository *alarmRepository() const { return m_alarmRepository; }
    bool databaseReady() const { return m_databaseReady; }
    QString databaseInitError() const { return m_databaseInitError; }
    QString databasePath() const;

    void setBrokerDefaults(const QString &host, quint16 port, const QString &clientId);
    void setHeartbeatTimeoutSec(int seconds);
    void setLogFilePath(const QString &path);
    bool autoConnect();

    MqttClient *mqttClient() const { return m_client; }
    DeviceStatusManager *deviceStatusManager() const { return m_deviceManager; }
    IrrigationControlService *irrigationControlService() const { return m_irrigationService; }
    AutoIrrigationPolicy *autoIrrigationPolicy() const { return m_autoPolicy; }
    WaterShortageAlarmMonitor *alarmMonitor() const { return m_alarmMonitor; }
    IrrigationPage *irrigationPage() const { return m_irrigationPage; }
    // Test seam: replace the MQTT command publisher used by the control
    // service (for unit tests without a broker). Does not affect MQTT parsing
    // or the real MqttClient connection.
    void setIrrigationPublisherForTest(IrrigationCommandPublisher *publisher);

    // CLI/test hooks that call the same UI/control-service paths as the
    // irrigation page buttons and the automatic irrigation switch.
    void setIrrigationDevice(const QString &deviceId);
    void setIrrigationDurationSec(int seconds);
    bool startManualIrrigation(QString *error = nullptr);
    bool stopManualIrrigation(QString *error = nullptr);
    void setAutoIrrigationEnabled(bool enabled);

    Page currentPage() const;
    void showPage(Page page);
    int pageCount() const;
    QString pageTitle(Page page) const;
    PlantProfileModel *plantModel() const;
    CareThresholds thresholds() const;

private slots:
    void onConnectRequested(const QString &host, quint16 port, const QString &clientId);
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
    void refreshDeviceViews();
    void refreshOnlineCount();
    void updateClock();
    void appendLog(const QString &level, const QString &text);
    void handleAlarmRecord(const PlantCare::AlarmRecord &record);

    QPushButton *m_navButtons[6] = {nullptr, nullptr, nullptr, nullptr, nullptr, nullptr};
    QStackedWidget *m_stacked = nullptr;
    QLabel *m_topMqttDot = nullptr;
    QLabel *m_topMqttLabel = nullptr;
    QLabel *m_topOnlineLabel = nullptr;
    QLabel *m_topTimeLabel = nullptr;

    HomePage *m_homePage = nullptr;
    EnvironmentPage *m_environmentPage = nullptr;
    IrrigationPage *m_irrigationPage = nullptr;
    DevicePage *m_devicePage = nullptr;
    PlantProfileModel *m_plantModel = nullptr;
    PlantPage *m_plantPage = nullptr;
    SettingsPage *m_settingsPage = nullptr;

    DatabaseManager *m_database = nullptr;
    PlantRepository *m_plantRepository = nullptr;
    ThresholdRepository *m_thresholdRepository = nullptr;
    TelemetryRepository *m_telemetryRepository = nullptr;
    IrrigationRepository *m_irrigationRepository = nullptr;
    AlarmRepository *m_alarmRepository = nullptr;
    bool m_databaseReady = false;
    QString m_databaseInitError;

    MqttClient *m_client = nullptr;
    DeviceStatusManager *m_deviceManager = nullptr;
    MqttIrrigationPublisher *m_irrigationPublisher = nullptr;
    IrrigationControlService *m_irrigationService = nullptr;
    AutoIrrigationPolicy *m_autoPolicy = nullptr;
    WaterShortageAlarmMonitor *m_alarmMonitor = nullptr;
    QStringList m_logLines;
    QFile *m_logFile = nullptr;
    int m_subscribedCount = 0;
    int m_receivedCount = 0;
    int m_rejectedCount = 0;
};

} // namespace PlantCare

#endif // PLANCARE_MAINWINDOW_H
