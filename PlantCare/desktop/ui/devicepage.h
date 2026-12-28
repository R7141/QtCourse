#ifndef PLANCARE_DEVICE_PAGE_H
#define PLANCARE_DEVICE_PAGE_H

#include "../models/devicestate.h"

#include <QList>
#include <QWidget>

class QLabel;
class QTableWidget;

namespace PlantCare {

class DevicePage : public QWidget
{
    Q_OBJECT
public:
    explicit DevicePage(QWidget *parent = nullptr);

    void updateDevices(const QList<DeviceState> &devices);

private:
    QLabel *m_summaryLabel = nullptr;
    QTableWidget *m_deviceTable = nullptr;
};

} // namespace PlantCare

#endif // PLANCARE_DEVICE_PAGE_H
