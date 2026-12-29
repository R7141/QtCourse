#include "uiscale.h"
#include "devicepage.h"

#include "displayutils.h"

#include <QColor>
#include <QFont>
#include <QFrame>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QTableWidget>
#include <QTableWidgetItem>
#include <QVBoxLayout>

namespace PlantCare {

using namespace DisplayUtils;

DevicePage::DevicePage(QWidget *parent)
    : QWidget(parent)
{
    setObjectName(QStringLiteral("devicePage"));
    QVBoxLayout *root = new QVBoxLayout(this);
    root->setContentsMargins(UiScale::px(24), UiScale::px(20), UiScale::px(24), UiScale::px(20));
    root->setSpacing(UiScale::px(12));

    QLabel *title = new QLabel(QStringLiteral("设备管理"), this);
    title->setObjectName(QStringLiteral("pageTitle"));
    QLabel *subtitle = new QLabel(
        QStringLiteral("按 device_id 展示已接收消息的设备类型、在线状态、来源、最新遥测与通信信息。"
                       "设备类型由消息 source 区分：hardware 为真实硬件，simulation 为模拟设备。"), this);
    subtitle->setObjectName(QStringLiteral("pageSubtitle"));
    subtitle->setWordWrap(true);
    root->addWidget(title);
    root->addWidget(subtitle);

    QFrame *card = new QFrame(this);
    card->setObjectName(QStringLiteral("card"));
    QVBoxLayout *cardLayout = new QVBoxLayout(card);
    cardLayout->setContentsMargins(UiScale::px(16), UiScale::px(12), UiScale::px(16), UiScale::px(14));
    cardLayout->setSpacing(UiScale::px(8));

    QHBoxLayout *header = new QHBoxLayout();
    QLabel *sectionTitle = new QLabel(QStringLiteral("设备列表与最新遥测"), card);
    sectionTitle->setObjectName(QStringLiteral("sectionTitle"));
    m_summaryLabel = new QLabel(QStringLiteral("尚未收到设备消息"), card);
    m_summaryLabel->setObjectName(QStringLiteral("deviceSummaryLabel"));
    m_summaryLabel->setProperty("role", QStringLiteral("mutedLabel"));
    header->addWidget(sectionTitle);
    header->addStretch();
    header->addWidget(m_summaryLabel);
    cardLayout->addLayout(header);

    m_deviceTable = new QTableWidget(0, 11, card);
    m_deviceTable->setObjectName(QStringLiteral("deviceTable"));
    m_deviceTable->setHorizontalHeaderLabels(QStringList()
        << QStringLiteral("设备 ID") << QStringLiteral("设备类型") << QStringLiteral("在线状态")
        << QStringLiteral("温度") << QStringLiteral("空气湿度") << QStringLiteral("光照")
        << QStringLiteral("土壤湿度") << QStringLiteral("序号")
        << QStringLiteral("最近消息") << QStringLiteral("最近心跳")
        << QStringLiteral("最近类型"));
    m_deviceTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_deviceTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_deviceTable->setSelectionMode(QAbstractItemView::SingleSelection);
    m_deviceTable->verticalHeader()->setVisible(false);
    m_deviceTable->verticalHeader()->setDefaultSectionSize(UiScale::px(30));
    QFont tableFont = m_deviceTable->font();
    tableFont.setPixelSize(UiScale::px(12));
    m_deviceTable->setFont(tableFont);
    m_deviceTable->horizontalHeader()->setFont(tableFont);
    m_deviceTable->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    m_deviceTable->horizontalHeader()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    m_deviceTable->horizontalHeader()->setSectionResizeMode(7, QHeaderView::ResizeToContents);
    m_deviceTable->horizontalHeader()->setSectionResizeMode(10, QHeaderView::ResizeToContents);
    m_deviceTable->horizontalHeader()->setDefaultAlignment(Qt::AlignCenter);
    m_deviceTable->horizontalHeader()->setMinimumSectionSize(UiScale::px(40));
    m_deviceTable->setHorizontalScrollMode(QAbstractItemView::ScrollPerPixel);
    m_deviceTable->setAlternatingRowColors(true);
    m_deviceTable->setShowGrid(false);
    m_deviceTable->setMinimumHeight(UiScale::px(240));
    cardLayout->addWidget(m_deviceTable, 1);

    root->addWidget(card, 1);
}

void DevicePage::updateDevices(const QList<DeviceState> &devices)
{
    int onlineCount = 0;
    for (const DeviceState &state : devices) {
        if (deviceOnlineLabel(state) == QStringLiteral("在线")) {
            ++onlineCount;
        }
    }
    m_summaryLabel->setText(devices.isEmpty()
        ? QStringLiteral("尚未收到设备消息")
        : QStringLiteral("在线 %1 / 共 %2 台").arg(onlineCount).arg(devices.size()));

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
            QString::number(state.lastSeq),
            formatUtc(state.lastMessageTimestamp, true),
            state.hasHeartbeat ? formatUtc(state.lastHeartbeatTimestamp, true) : QStringLiteral("—"),
            state.lastMsgType.isEmpty() ? QStringLiteral("—") : state.lastMsgType
        };
        for (int col = 0; col < cells.size(); ++col) {
            QTableWidgetItem *item = new QTableWidgetItem(cells.at(col));
            item->setTextAlignment(static_cast<int>(
                col == 0 ? (Qt::AlignLeft | Qt::AlignVCenter) : Qt::AlignCenter));
            if (col == 1) {
                item->setForeground(QColor(state.source == MqttSource::Hardware
                                               ? QStringLiteral("#1d4ed8")
                                               : QStringLiteral("#7c3aed")));
            } else if (col == 2) {
                item->setForeground(QColor(onlineColor(online)));
            } else if (col == 6) {
                item->setForeground(QColor(state.hasSoilMoisture
                                               ? QStringLiteral("#7c3aed")
                                               : QStringLiteral("#6b7280")));
            }
            if (col == 0) {
                item->setToolTip(state.deviceId);
            } else if (col == 3) {
                item->setToolTip(QStringLiteral("环境温度（temperature），来自最新遥测"));
            } else if (col == 4) {
                item->setToolTip(QStringLiteral("空气相对湿度（air_humidity），与土壤湿度 soil_moisture 独立"));
            } else if (col == 5) {
                item->setToolTip(QStringLiteral("环境光照（light），来自最新遥测"));
            } else if (col == 6) {
                item->setToolTip(state.hasSoilMoisture
                    ? QStringLiteral("土壤湿度（soil_moisture），独立字段；当前仅模拟设备提供")
                    : QStringLiteral("暂无数据：该设备最新遥测未提供土壤湿度（不代表 0%，不使用空气湿度替代）"));
            }
            m_deviceTable->setItem(row, col, item);
        }
    }
}

} // namespace PlantCare
