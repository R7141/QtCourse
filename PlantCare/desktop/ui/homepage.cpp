#include "uiscale.h"
#include "homepage.h"

#include "displayutils.h"

#include <QColor>
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QTableWidget>
#include <QTableWidgetItem>
#include <QVBoxLayout>

namespace PlantCare {

using namespace DisplayUtils;

namespace {

QTableWidget *createTable(const QStringList &headers, QWidget *parent)
{
    QTableWidget *table = new QTableWidget(0, headers.size(), parent);
    table->setHorizontalHeaderLabels(headers);
    table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    table->setSelectionBehavior(QAbstractItemView::SelectRows);
    table->setSelectionMode(QAbstractItemView::SingleSelection);
    table->setAlternatingRowColors(true);
    table->verticalHeader()->setVisible(false);
    table->verticalHeader()->setDefaultSectionSize(UiScale::px(30));
    table->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    table->setShowGrid(false);
    return table;
}

QTableWidgetItem *makeItem(const QString &text, Qt::Alignment alignment = Qt::AlignCenter)
{
    QTableWidgetItem *item = new QTableWidgetItem(text);
    item->setTextAlignment(static_cast<int>(alignment));
    return item;
}

} // namespace

HomePage::HomePage(QWidget *parent)
    : QWidget(parent)
{
    setObjectName(QStringLiteral("homePage"));
    QVBoxLayout *root = new QVBoxLayout(this);
    root->setContentsMargins(UiScale::px(24), UiScale::px(12), UiScale::px(24), UiScale::px(12));
    root->setSpacing(UiScale::px(8));

    QLabel *title = new QLabel(QStringLiteral("首页"), this);
    title->setObjectName(QStringLiteral("pageTitle"));
    QLabel *subtitle = new QLabel(
        QStringLiteral("系统概况、环境数据与设备运行状态一览。实测环境数据与模拟土壤湿度分开标示。"), this);
    subtitle->setObjectName(QStringLiteral("pageSubtitle"));
    subtitle->setWordWrap(true);
    root->addWidget(title);
    root->addWidget(subtitle);

    // Metric cards: plants / devices / temperature / air humidity / light / soil moisture.
    QGridLayout *cardsGrid = new QGridLayout();
    cardsGrid->setHorizontalSpacing(12);
    cardsGrid->setVerticalSpacing(12);
    cardsGrid->addWidget(createMetricCard(QStringLiteral("植物档案"), &m_plantValue, &m_plantSource), 0, 0);
    cardsGrid->addWidget(createMetricCard(QStringLiteral("在线设备"), &m_onlineValue, &m_onlineSource), 0, 1);
    cardsGrid->addWidget(createMetricCard(QStringLiteral("环境温度"), &m_tempValue, &m_tempSource), 0, 2);
    cardsGrid->addWidget(createMetricCard(QStringLiteral("空气湿度"), &m_airValue, &m_airSource), 0, 3);
    cardsGrid->addWidget(createMetricCard(QStringLiteral("环境光照"), &m_lightValue, &m_lightSource), 0, 4);
    cardsGrid->addWidget(createMetricCard(QStringLiteral("土壤湿度"), &m_soilValue, &m_soilSource), 0, 5);
    for (int col = 0; col < 6; ++col) {
        cardsGrid->setColumnStretch(col, 1);
    }
    m_plantValue->setObjectName(QStringLiteral("homePlantValue"));
    m_plantSource->setObjectName(QStringLiteral("homePlantSource"));
    m_onlineValue->setObjectName(QStringLiteral("homeOnlineValue"));
    m_onlineSource->setObjectName(QStringLiteral("homeOnlineSource"));
    m_tempValue->setObjectName(QStringLiteral("homeTempValue"));
    m_tempSource->setObjectName(QStringLiteral("homeTempSource"));
    m_airValue->setObjectName(QStringLiteral("homeAirValue"));
    m_airSource->setObjectName(QStringLiteral("homeAirSource"));
    m_lightValue->setObjectName(QStringLiteral("homeLightValue"));
    m_lightSource->setObjectName(QStringLiteral("homeLightSource"));
    m_soilValue->setObjectName(QStringLiteral("homeSoilValue"));
    m_soilSource->setObjectName(QStringLiteral("homeSoilSource"));
    m_plantValue->setProperty("role", QStringLiteral("cardValue"));
    m_onlineValue->setProperty("role", QStringLiteral("cardValue"));
    m_tempValue->setProperty("role", QStringLiteral("cardValue"));
    m_airValue->setProperty("role", QStringLiteral("cardValue"));
    m_lightValue->setProperty("role", QStringLiteral("cardValue"));
    m_soilValue->setProperty("role", QStringLiteral("cardValue"));
    m_plantSource->setProperty("role", QStringLiteral("cardSource"));
    m_onlineSource->setProperty("role", QStringLiteral("cardSource"));
    m_tempSource->setProperty("role", QStringLiteral("cardSource"));
    m_airSource->setProperty("role", QStringLiteral("cardSource"));
    m_lightSource->setProperty("role", QStringLiteral("cardSource"));
    m_soilSource->setProperty("role", QStringLiteral("cardSource"));
    root->addLayout(cardsGrid);

    // Device status card.
    QFrame *deviceCard = new QFrame(this);
    deviceCard->setObjectName(QStringLiteral("card"));
    QVBoxLayout *deviceLayout = new QVBoxLayout(deviceCard);
    deviceLayout->setContentsMargins(UiScale::px(16), UiScale::px(10), UiScale::px(16), UiScale::px(12));
    deviceLayout->setSpacing(UiScale::px(8));
    QHBoxLayout *deviceHeader = new QHBoxLayout();
    QLabel *deviceTitle = new QLabel(QStringLiteral("设备状态"), deviceCard);
    deviceTitle->setObjectName(QStringLiteral("sectionTitle"));
    m_deviceSummaryLabel = new QLabel(QStringLiteral("尚未收到设备消息"), deviceCard);
    m_deviceSummaryLabel->setObjectName(QStringLiteral("homeDeviceSummaryLabel"));
    m_deviceSummaryLabel->setProperty("role", QStringLiteral("mutedLabel"));
    deviceHeader->addWidget(deviceTitle);
    deviceHeader->addStretch();
    deviceHeader->addWidget(m_deviceSummaryLabel);
    deviceLayout->addLayout(deviceHeader);
    m_deviceTable = createTable(QStringList()
        << QStringLiteral("设备 ID") << QStringLiteral("设备类型") << QStringLiteral("在线状态")
        << QStringLiteral("温度") << QStringLiteral("空气湿度") << QStringLiteral("光照")
        << QStringLiteral("土壤湿度") << QStringLiteral("最近消息"), deviceCard);
    m_deviceTable->setObjectName(QStringLiteral("homeDeviceTable"));
    m_deviceTable->horizontalHeader()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    m_deviceTable->horizontalHeader()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    m_deviceTable->horizontalHeader()->setSectionResizeMode(7, QHeaderView::ResizeToContents);
    m_deviceTable->setMinimumHeight(UiScale::px(120));
    m_deviceTable->setMaximumHeight(UiScale::px(160));
    deviceLayout->addWidget(m_deviceTable);
    root->addWidget(deviceCard);

    // Recent alarms + irrigation records.
    QHBoxLayout *bottomRow = new QHBoxLayout();
    bottomRow->setSpacing(UiScale::px(12));

    QFrame *alarmCard = new QFrame(this);
    alarmCard->setObjectName(QStringLiteral("card"));
    QVBoxLayout *alarmLayout = new QVBoxLayout(alarmCard);
    alarmLayout->setContentsMargins(UiScale::px(16), UiScale::px(10), UiScale::px(16), UiScale::px(12));
    alarmLayout->setSpacing(UiScale::px(8));
    QLabel *alarmTitle = new QLabel(QStringLiteral("近期告警"), alarmCard);
    alarmTitle->setObjectName(QStringLiteral("sectionTitle"));
    alarmLayout->addWidget(alarmTitle);
    m_alarmEmptyLabel = new QLabel(QStringLiteral("暂无告警记录"), alarmCard);
    m_alarmEmptyLabel->setObjectName(QStringLiteral("homeAlarmEmptyLabel"));
    m_alarmEmptyLabel->setProperty("role", QStringLiteral("emptyHint"));
    alarmLayout->addWidget(m_alarmEmptyLabel);
    m_alarmTable = createTable(QStringList()
        << QStringLiteral("时间") << QStringLiteral("设备") << QStringLiteral("级别")
        << QStringLiteral("内容"), alarmCard);
    m_alarmTable->setObjectName(QStringLiteral("homeAlarmTable"));
    m_alarmTable->horizontalHeader()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    m_alarmTable->horizontalHeader()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    m_alarmTable->horizontalHeader()->setSectionResizeMode(2, QHeaderView::ResizeToContents);
    m_alarmTable->setMinimumHeight(UiScale::px(84));
    m_alarmTable->setMaximumHeight(UiScale::px(150));
    alarmLayout->addWidget(m_alarmTable);
    alarmLayout->addStretch(1);
    bottomRow->addWidget(alarmCard, 1);

    QFrame *irrigationCard = new QFrame(this);
    irrigationCard->setObjectName(QStringLiteral("card"));
    QVBoxLayout *irrigationLayout = new QVBoxLayout(irrigationCard);
    irrigationLayout->setContentsMargins(UiScale::px(16), UiScale::px(10), UiScale::px(16), UiScale::px(12));
    irrigationLayout->setSpacing(UiScale::px(8));
    QLabel *irrigationTitle = new QLabel(QStringLiteral("灌溉记录"), irrigationCard);
    irrigationTitle->setObjectName(QStringLiteral("sectionTitle"));
    irrigationLayout->addWidget(irrigationTitle);
    m_irrigationEmptyLabel = new QLabel(
        QStringLiteral("暂无灌溉记录"), irrigationCard);
    m_irrigationEmptyLabel->setObjectName(QStringLiteral("homeIrrigationEmptyLabel"));
    m_irrigationEmptyLabel->setProperty("role", QStringLiteral("emptyHint"));
    m_irrigationEmptyLabel->setWordWrap(true);
    irrigationLayout->addWidget(m_irrigationEmptyLabel);
    m_irrigationTable = createTable(QStringList()
        << QStringLiteral("时间") << QStringLiteral("设备") << QStringLiteral("方式")
        << QStringLiteral("状态"), irrigationCard);
    m_irrigationTable->setObjectName(QStringLiteral("homeIrrigationTable"));
    m_irrigationTable->horizontalHeader()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    m_irrigationTable->horizontalHeader()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    m_irrigationTable->horizontalHeader()->setSectionResizeMode(2, QHeaderView::ResizeToContents);
    m_irrigationTable->setMinimumHeight(UiScale::px(84));
    m_irrigationTable->setMaximumHeight(UiScale::px(150));
    irrigationLayout->addWidget(m_irrigationTable);
    irrigationLayout->addStretch(1);
    bottomRow->addWidget(irrigationCard, 1);

    root->addLayout(bottomRow, 1);

    refreshOverview();
    updateMetricCard(QStringLiteral("temperature"), m_devices);
    updateMetricCard(QStringLiteral("air_humidity"), m_devices);
    updateMetricCard(QStringLiteral("light"), m_devices);
    updateMetricCard(QStringLiteral("soil_moisture"), m_devices);
}

QFrame *HomePage::createMetricCard(const QString &title, QLabel **valueLabel, QLabel **sourceLabel)
{
    QFrame *card = new QFrame(this);
    card->setObjectName(QStringLiteral("card"));
    QVBoxLayout *layout = new QVBoxLayout(card);
    layout->setContentsMargins(UiScale::px(14), UiScale::px(10), UiScale::px(14), UiScale::px(10));
    layout->setSpacing(UiScale::px(4));

    QLabel *titleLabel = new QLabel(title, card);
    titleLabel->setObjectName(QStringLiteral("cardTitle"));
    QLabel *value = new QLabel(QStringLiteral("—"), card);
    value->setObjectName(QStringLiteral("cardValue"));
    value->setMinimumHeight(UiScale::px(32));
    QLabel *source = new QLabel(QStringLiteral("等待数据"), card);
    source->setObjectName(QStringLiteral("cardSource"));
    source->setWordWrap(true);

    layout->addWidget(titleLabel);
    layout->addWidget(value);
    layout->addWidget(source);
    *valueLabel = value;
    *sourceLabel = source;
    return card;
}

void HomePage::updateDevices(const QList<DeviceState> &devices)
{
    m_devices = devices;
    m_deviceCount = devices.size();
    m_onlineCount = 0;
    for (const DeviceState &state : devices) {
        if (deviceOnlineLabel(state) == QStringLiteral("在线")) {
            ++m_onlineCount;
        }
    }

    refreshOverview();
    refreshDeviceTable(devices);
    updateMetricCard(QStringLiteral("temperature"), devices);
    updateMetricCard(QStringLiteral("air_humidity"), devices);
    updateMetricCard(QStringLiteral("light"), devices);
    updateMetricCard(QStringLiteral("soil_moisture"), devices);
}

void HomePage::setPlantCount(int count)
{
    m_plantCount = count;
    refreshOverview();
    m_plantValue->setText(QString::number(count));
    m_plantSource->setText(count == 0 ? QStringLiteral("暂无档案")
                                      : QStringLiteral("已登记"));
}

void HomePage::refreshOverview()
{
    m_onlineValue->setText(QString::number(m_onlineCount));
    m_onlineSource->setText(m_deviceCount == 0
                                ? QStringLiteral("等待设备接入")
                                : QStringLiteral("共 %1 台").arg(m_deviceCount));
    m_plantValue->setText(QString::number(m_plantCount));
    m_plantSource->setText(m_plantCount == 0 ? QStringLiteral("暂无档案")
                                             : QStringLiteral("已登记"));
}

void HomePage::updateMetricCard(const QString &field, const QList<DeviceState> &devices)
{
    MetricSnapshot snapshot;
    QString title;
    QString text;
    if (field == QLatin1String("temperature")) {
        snapshot = latestMetric(devices, SensorField::Temperature);
        text = formatTemperature(snapshot.available, snapshot.value);
        m_tempValue->setText(text);
        m_tempSource->setText(snapshot.available
            ? QStringLiteral("%1 · %2").arg(sourceShortLabel(snapshot.source), snapshot.deviceId)
            : QStringLiteral("等待遥测数据"));
    } else if (field == QLatin1String("air_humidity")) {
        snapshot = latestMetric(devices, SensorField::AirHumidity);
        text = formatAirHumidity(snapshot.available, snapshot.value);
        m_airValue->setText(text);
        m_airSource->setText(snapshot.available
            ? QStringLiteral("%1 · %2").arg(sourceShortLabel(snapshot.source), snapshot.deviceId)
            : QStringLiteral("等待遥测数据"));
    } else if (field == QLatin1String("light")) {
        snapshot = latestMetric(devices, SensorField::Light);
        text = formatLight(snapshot.available, snapshot.value);
        m_lightValue->setText(text);
        m_lightSource->setText(snapshot.available
            ? QStringLiteral("%1 · %2").arg(sourceShortLabel(snapshot.source), snapshot.deviceId)
            : QStringLiteral("等待遥测数据"));
    } else {
        snapshot = latestMetric(devices, SensorField::SoilMoisture);
        text = formatSoilMoisture(snapshot.available, snapshot.value);
        m_soilValue->setText(text);
        m_soilSource->setText(snapshot.available
            ? QStringLiteral("%1 · %2").arg(sourceShortLabel(snapshot.source), snapshot.deviceId)
            : QStringLiteral("等待遥测数据"));
    }
    Q_UNUSED(title)
}

void HomePage::refreshDeviceTable(const QList<DeviceState> &devices)
{
    m_deviceTable->setRowCount(devices.size());
    for (int row = 0; row < devices.size(); ++row) {
        const DeviceState &state = devices.at(row);
        const QString online = deviceOnlineLabel(state);
        const QStringList cells = {
            state.deviceId,
            sourceLabel(state.source),
            online,
            formatTemperature(state),
            formatAirHumidity(state),
            formatLight(state),
            formatSoilMoisture(state),
            formatUtc(state.lastMessageTimestamp, true)
        };
        for (int col = 0; col < cells.size(); ++col) {
            QTableWidgetItem *item = makeItem(
                cells.at(col), col == 0 ? (Qt::AlignLeft | Qt::AlignVCenter) : Qt::AlignCenter);
            if (col == 1) {
                item->setForeground(QColor(state.source == MqttSource::Hardware
                                               ? QStringLiteral("#1d4ed8")
                                               : QStringLiteral("#7c3aed")));
            } else if (col == 2) {
                item->setForeground(QColor(onlineColor(online)));
            } else if (col == 6 && !state.hasSoilMoisture) {
                item->setForeground(QColor(QStringLiteral("#6b7280")));
            }
            m_deviceTable->setItem(row, col, item);
        }
    }
    m_deviceSummaryLabel->setText(devices.isEmpty()
        ? QStringLiteral("尚未收到设备消息")
        : QStringLiteral("在线 %1 / 共 %2 台").arg(m_onlineCount).arg(devices.size()));
}

void HomePage::addAlarm(const QString &time, const QString &deviceId, const QString &level,
                        const QString &content)
{
    m_alarmTable->insertRow(0);
    m_alarmTable->setItem(0, 0, makeItem(time));
    m_alarmTable->setItem(0, 1, makeItem(deviceId));
    m_alarmTable->setItem(0, 2, makeItem(level));
    m_alarmTable->setItem(0, 3, makeItem(content, Qt::AlignLeft | Qt::AlignVCenter));
    while (m_alarmTable->rowCount() > 50) {
        m_alarmTable->removeRow(m_alarmTable->rowCount() - 1);
    }
    m_alarmEmptyLabel->setVisible(false);
}

void HomePage::setAlarmHistory(const QVector<AlarmRecord> &records)
{
    m_alarmTable->setRowCount(0);
    for (const AlarmRecord &record : records) {
        if (m_alarmTable->rowCount() >= 50) {
            break;
        }
        const int row = m_alarmTable->rowCount();
        m_alarmTable->insertRow(row);
        m_alarmTable->setItem(row, 0, makeItem(record.timestamp));
        m_alarmTable->setItem(row, 1, makeItem(record.deviceId));
        m_alarmTable->setItem(row, 2, makeItem(record.level));
        m_alarmTable->setItem(row, 3, makeItem(record.message, Qt::AlignLeft | Qt::AlignVCenter));
    }
    m_alarmEmptyLabel->setVisible(m_alarmTable->rowCount() == 0);
}

void HomePage::addIrrigationRecord(const QString &time, const QString &deviceId,
                                   const QString &mode, const QString &status)
{
    m_irrigationTable->insertRow(0);
    m_irrigationTable->setItem(0, 0, makeItem(time));
    m_irrigationTable->setItem(0, 1, makeItem(deviceId));
    m_irrigationTable->setItem(0, 2, makeItem(mode));
    m_irrigationTable->setItem(0, 3, makeItem(status));
    while (m_irrigationTable->rowCount() > 50) {
        m_irrigationTable->removeRow(m_irrigationTable->rowCount() - 1);
    }
    m_irrigationEmptyLabel->setVisible(false);
}

void HomePage::setIrrigationHistory(const QVector<IrrigationRecord> &records)
{
    m_irrigationTable->setRowCount(0);
    for (const IrrigationRecord &record : records) {
        if (m_irrigationTable->rowCount() >= 50) {
            break;
        }
        m_irrigationTable->insertRow(m_irrigationTable->rowCount());
        const int row = m_irrigationTable->rowCount() - 1;
        m_irrigationTable->setItem(row, 0, makeItem(record.timestamp));
        m_irrigationTable->setItem(row, 1, makeItem(
            record.deviceId.isEmpty() ? QStringLiteral("模拟设备") : record.deviceId));
        m_irrigationTable->setItem(row, 2, makeItem(
            QStringLiteral("%1（%2）").arg(
                record.triggerType,
                record.mode == QLatin1String("automatic") ? QStringLiteral("自动")
                                                          : QStringLiteral("手动"))));
        m_irrigationTable->setItem(row, 3, makeItem(record.result));
    }
    m_irrigationEmptyLabel->setVisible(m_irrigationTable->rowCount() == 0);
}

} // namespace PlantCare
