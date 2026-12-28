#ifndef PLANCARE_HOME_PAGE_H
#define PLANCARE_HOME_PAGE_H

#include "../models/alarmrecord.h"
#include "../models/devicestate.h"
#include "../models/irrigationrecord.h"

#include <QList>
#include <QVector>
#include <QWidget>

class QFrame;
class QLabel;
class QTableWidget;

namespace PlantCare {

class HomePage : public QWidget
{
    Q_OBJECT
public:
    explicit HomePage(QWidget *parent = nullptr);

    void updateDevices(const QList<DeviceState> &devices);
    void setPlantCount(int count);
    void addAlarm(const QString &time, const QString &deviceId, const QString &level,
                  const QString &content);
    // Replaces the recent alarm table with persisted alarm history (newest first).
    void setAlarmHistory(const QVector<AlarmRecord> &records);
    void addIrrigationRecord(const QString &time, const QString &deviceId,
                             const QString &mode, const QString &status);
    // Replaces the irrigation table with persisted history (newest first).
    void setIrrigationHistory(const QVector<IrrigationRecord> &records);

private:
    QFrame *createMetricCard(const QString &title, QLabel **valueLabel, QLabel **sourceLabel);
    void refreshOverview();
    void refreshDeviceTable(const QList<DeviceState> &devices);
    void updateMetricCard(const QString &field, const QList<DeviceState> &devices);

    QLabel *m_overviewLabel = nullptr;
    QLabel *m_plantValue = nullptr;
    QLabel *m_plantSource = nullptr;
    QLabel *m_onlineValue = nullptr;
    QLabel *m_onlineSource = nullptr;
    QLabel *m_tempValue = nullptr;
    QLabel *m_tempSource = nullptr;
    QLabel *m_airValue = nullptr;
    QLabel *m_airSource = nullptr;
    QLabel *m_lightValue = nullptr;
    QLabel *m_lightSource = nullptr;
    QLabel *m_soilValue = nullptr;
    QLabel *m_soilSource = nullptr;
    QLabel *m_deviceSummaryLabel = nullptr;
    QTableWidget *m_deviceTable = nullptr;
    QTableWidget *m_alarmTable = nullptr;
    QTableWidget *m_irrigationTable = nullptr;
    QLabel *m_alarmEmptyLabel = nullptr;
    QLabel *m_irrigationEmptyLabel = nullptr;

    int m_onlineCount = 0;
    int m_deviceCount = 0;
    int m_plantCount = 0;
    QList<DeviceState> m_devices;
};

} // namespace PlantCare

#endif // PLANCARE_HOME_PAGE_H
