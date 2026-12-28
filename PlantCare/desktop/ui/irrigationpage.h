#ifndef PLANCARE_IRRIGATION_PAGE_H
#define PLANCARE_IRRIGATION_PAGE_H

#include "../models/devicestate.h"
#include "../models/irrigationrecord.h"
#include "../services/irrigationcontrolservice.h"

#include <QHash>
#include <QList>
#include <QVector>
#include <QWidget>

class QCheckBox;
class QComboBox;
class QLabel;
class QPushButton;
class QSpinBox;
class QTableWidget;

namespace PlantCare {

class AutoIrrigationPolicy;
class IrrigationRepository;
class WaterShortageAlarmMonitor;

// Smart irrigation page (MQTT command + ACK closed loop, simulation only).
//
// The page never builds or publishes MQTT messages itself: it forwards manual
// start/stop requests to IrrigationControlService (which owns the protocol,
// command ids/seq, ACK correlation and timeouts) and toggles
// AutoIrrigationPolicy. It only displays session states, policy state and
// persisted irrigation records. "命令已发布" is never shown as success; only
// an ACK result or configured simulated duration marks a command successful.
class IrrigationPage : public QWidget
{
    Q_OBJECT
public:
    static const int kHistoryLimit = 200;

    explicit IrrigationPage(IrrigationRepository *repository = nullptr,
                            IrrigationControlService *control = nullptr,
                            AutoIrrigationPolicy *policy = nullptr,
                            WaterShortageAlarmMonitor *alarmMonitor = nullptr,
                            QWidget *parent = nullptr);

    void updateDevices(const QList<DeviceState> &devices);
    void setBrokerConnected(bool connected);

    // Loads persisted irrigation history (newest first) into the table.
    bool loadHistory(QString *error = nullptr);
    int historyRowCount() const;
    QString resultText() const;
    QString historyStatusText() const;
    QString stateText() const;
    QString autoStateText() const;
    QString droughtAlarmText() const;
    QString deviceStatusText() const;
    QString selectedDeviceId() const;
    bool selectDevice(const QString &deviceId);
    void setDurationSec(int seconds);
    int durationSec() const;

    // Same request path as the Start/Stop buttons (used by CLI hooks/tests).
    bool startManualIrrigation(QString *error = nullptr);
    bool stopManualIrrigation(QString *error = nullptr);

    // Refreshes policy checkbox/state/config labels from AutoIrrigationPolicy.
    void refreshPolicyDisplay();

signals:
    void selectedDeviceChanged(const QString &deviceId);
    void autoToggled(bool enabled);
    void databaseError(const QString &message);

private slots:
    void onStartClicked();
    void onStopClicked();
    void onDeviceChanged(int index);
    void onAutoCheckToggled(bool checked);
    void onSessionChanged(const PlantCare::IrrigationSession &session);
    void onRecordPersisted(const PlantCare::IrrigationRecord &record, bool ok,
                           const QString &error);
    void onAckIgnored(const QString &deviceId, const QString &commandId, const QString &reason);
    void onRequestRejected(const QString &deviceId, const QString &reason);
    void onPolicyStateChanged(const QString &text);
    void onPolicyEnabledChanged(bool enabled);
    void onDroughtAlarmStatusChanged(const QString &text);

private:
    void rebuildDeviceCombo();
    void refreshDeviceStatusLabel();
    void refreshActionAvailability();
    void refreshAutoConfigLabel();
    void appendRecordRow(const IrrigationRecord &record);
    void refreshCounts();
    QString formatDuration(const IrrigationRecord &record) const;

    IrrigationRepository *m_repository = nullptr;
    IrrigationControlService *m_control = nullptr;
    AutoIrrigationPolicy *m_policy = nullptr;
    WaterShortageAlarmMonitor *m_alarmMonitor = nullptr;

    QLabel *m_soilValue = nullptr;
    QLabel *m_soilSource = nullptr;
    QLabel *m_droughtAlarmLabel = nullptr;
    QComboBox *m_deviceCombo = nullptr;
    QSpinBox *m_durationSpin = nullptr;
    QPushButton *m_startButton = nullptr;
    QPushButton *m_stopButton = nullptr;
    QLabel *m_brokerLabel = nullptr;
    QLabel *m_resultLabel = nullptr;
    QLabel *m_deviceStatusLabel = nullptr;
    QLabel *m_stateLabel = nullptr;
    QLabel *m_sessionDetailLabel = nullptr;
    QCheckBox *m_autoCheck = nullptr;
    QLabel *m_autoStateLabel = nullptr;
    QLabel *m_autoConfigLabel = nullptr;
    QTableWidget *m_recordTable = nullptr;
    QLabel *m_emptyLabel = nullptr;
    QLabel *m_historyStatusLabel = nullptr;
    QLabel *m_recordCountLabel = nullptr;

    QHash<QString, DeviceState> m_deviceStates;
    QList<DeviceState> m_devices;
    QString m_preferredDeviceId;
    bool m_brokerConnected = false;
    int m_totalPersisted = 0;
};

} // namespace PlantCare

#endif // PLANCARE_IRRIGATION_PAGE_H
