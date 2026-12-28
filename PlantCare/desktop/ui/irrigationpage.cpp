#include "irrigationpage.h"

#include "displayutils.h"
#include "../database/irrigationrepository.h"
#include "../services/autoirrigationpolicy.h"
#include "../services/watershortagealarmmonitor.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDateTime>
#include <QFrame>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QPushButton>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QTableWidget>
#include <QTableWidgetItem>
#include <QVBoxLayout>

namespace PlantCare {

using namespace DisplayUtils;

namespace {

const char *const kStatusNormal = "color:#1f7a3f;";
const char *const kStatusError = "color:#b91c1c;";
const char *const kStatusMuted = "color:#6b7280;";

QTableWidgetItem *makeItem(const QString &text,
                           Qt::Alignment alignment = Qt::AlignCenter)
{
    QTableWidgetItem *item = new QTableWidgetItem(text);
    item->setTextAlignment(static_cast<int>(alignment));
    return item;
}

QString stateColor(IrrigationCommandState state)
{
    switch (state) {
    case IrrigationCommandState::Succeeded: return QString::fromLatin1(kStatusNormal);
    case IrrigationCommandState::Failed:
    case IrrigationCommandState::TimedOut:
    case IrrigationCommandState::Cancelled: return QString::fromLatin1(kStatusError);
    default: return QStringLiteral("color:#1d4ed8;");
    }
}

} // namespace

IrrigationPage::IrrigationPage(IrrigationRepository *repository,
                               IrrigationControlService *control,
                               AutoIrrigationPolicy *policy,
                               WaterShortageAlarmMonitor *alarmMonitor, QWidget *parent)
    : QWidget(parent)
    , m_repository(repository)
    , m_control(control)
    , m_policy(policy)
    , m_alarmMonitor(alarmMonitor)
{
    setObjectName(QStringLiteral("irrigationPage"));
    QVBoxLayout *root = new QVBoxLayout(this);
    root->setContentsMargins(24, 20, 24, 20);
    root->setSpacing(12);

    QLabel *title = new QLabel(QStringLiteral("智能灌溉"), this);
    title->setObjectName(QStringLiteral("pageTitle"));
    QLabel *subtitle = new QLabel(
        QStringLiteral("通过 MQTT 灌溉命令控制独立模拟设备并等待 ACK 确认；仅模拟执行，不控制真实水泵。"
                       "命令发布成功不等于执行成功，只有 ACK 确认或计时完成后才记录为成功。"),
        this);
    subtitle->setObjectName(QStringLiteral("pageSubtitle"));
    subtitle->setWordWrap(true);
    root->addWidget(title);
    root->addWidget(subtitle);

    QFrame *notice = new QFrame(this);
    notice->setObjectName(QStringLiteral("simNotice"));
    QVBoxLayout *noticeLayout = new QVBoxLayout(notice);
    noticeLayout->setContentsMargins(16, 12, 16, 12);
    noticeLayout->setSpacing(4);
    QLabel *noticeTitle = new QLabel(
        QStringLiteral("当前能力：MQTT 命令 + ACK 闭环控制模拟灌溉设备（不代表真实硬件执行）"), notice);
    noticeTitle->setObjectName(QStringLiteral("noticeTitle"));
    QLabel *noticeBody = new QLabel(
        QStringLiteral("桌面端通过 plantcare/v1/device/{device_id}/command 下发 start/stop 命令（QoS 1），"
                       "由独立模拟灌溉设备（source=simulation）校验执行并通过 ACK Topic 返回结果；"
                       "仅允许模拟设备，不连接真实水泵。自动灌溉默认关闭，仅依据土壤湿度 soil_moisture 触发；"
                       "空气湿度 air_humidity 仅是空气相对湿度，不能当作土壤湿度使用。"), notice);
    noticeBody->setWordWrap(true);
    noticeBody->setObjectName(QStringLiteral("noticeBody"));
    noticeLayout->addWidget(noticeTitle);
    noticeLayout->addWidget(noticeBody);
    root->addWidget(notice);

    // ---- Row 1: soil moisture + manual control ----
    QHBoxLayout *topRow = new QHBoxLayout();
    topRow->setSpacing(12);

    QFrame *soilCard = new QFrame(this);
    soilCard->setObjectName(QStringLiteral("card"));
    QVBoxLayout *soilLayout = new QVBoxLayout(soilCard);
    soilLayout->setContentsMargins(18, 14, 18, 14);
    soilLayout->setSpacing(6);
    QLabel *soilTitle = new QLabel(QStringLiteral("当前土壤湿度（仅模拟数据）"), soilCard);
    soilTitle->setObjectName(QStringLiteral("sectionTitle"));
    m_soilValue = new QLabel(QStringLiteral("暂无数据"), soilCard);
    m_soilValue->setObjectName(QStringLiteral("cardValue"));
    m_soilSource = new QLabel(
        QStringLiteral("当前无真实土壤湿度传感器；缺少 soil_moisture 时显示暂无数据，不用空气湿度替代。"),
        soilCard);
    m_soilSource->setObjectName(QStringLiteral("cardSource"));
    m_soilSource->setWordWrap(true);
    m_soilValue->setObjectName(QStringLiteral("irrigationSoilValue"));
    m_soilSource->setObjectName(QStringLiteral("irrigationSoilSource"));
    m_soilValue->setProperty("role", QStringLiteral("cardValue"));
    m_soilSource->setProperty("role", QStringLiteral("cardSource"));
    m_droughtAlarmLabel = new QLabel(soilCard);
    m_droughtAlarmLabel->setObjectName(QStringLiteral("irrigationDroughtAlarmLabel"));
    m_droughtAlarmLabel->setWordWrap(true);
    m_droughtAlarmLabel->setStyleSheet(QString::fromLatin1(kStatusMuted));
    m_droughtAlarmLabel->setText(QStringLiteral("缺水告警：等待：尚未评估（仅依据 soil_moisture，迟滞：低于下限触发，达到上限恢复）"));
    soilLayout->addWidget(soilTitle);
    soilLayout->addWidget(m_soilValue);
    soilLayout->addWidget(m_soilSource);
    soilLayout->addWidget(m_droughtAlarmLabel);
    soilLayout->addStretch();
    topRow->addWidget(soilCard, 1);

    QFrame *controlCard = new QFrame(this);
    controlCard->setObjectName(QStringLiteral("card"));
    QVBoxLayout *controlLayout = new QVBoxLayout(controlCard);
    controlLayout->setContentsMargins(18, 14, 18, 14);
    controlLayout->setSpacing(8);
    QHBoxLayout *controlHeader = new QHBoxLayout();
    QLabel *controlTitle = new QLabel(QStringLiteral("手动灌溉控制（MQTT 命令 + ACK）"), controlCard);
    controlTitle->setObjectName(QStringLiteral("sectionTitle"));
    m_brokerLabel = new QLabel(QStringLiteral("MQTT：未连接"), controlCard);
    m_brokerLabel->setObjectName(QStringLiteral("irrigationBrokerLabel"));
    m_brokerLabel->setProperty("role", QStringLiteral("mutedLabel"));
    controlHeader->addWidget(controlTitle);
    controlHeader->addStretch();
    controlHeader->addWidget(m_brokerLabel);
    controlLayout->addLayout(controlHeader);

    QHBoxLayout *formRow = new QHBoxLayout();
    formRow->setSpacing(8);
    formRow->addWidget(new QLabel(QStringLiteral("模拟设备"), controlCard));
    m_deviceCombo = new QComboBox(controlCard);
    m_deviceCombo->setObjectName(QStringLiteral("irrigationDeviceCombo"));
    m_deviceCombo->setMinimumWidth(240);
    m_deviceCombo->addItem(QStringLiteral("暂无可用模拟设备"), QString());
    formRow->addWidget(m_deviceCombo, 1);
    formRow->addSpacing(8);
    formRow->addWidget(new QLabel(QStringLiteral("灌溉时长"), controlCard));
    m_durationSpin = new QSpinBox(controlCard);
    m_durationSpin->setObjectName(QStringLiteral("irrigationDurationSpin"));
    m_durationSpin->setRange(1, 3600);
    m_durationSpin->setValue(5);
    m_durationSpin->setSuffix(QStringLiteral(" 秒"));
    m_durationSpin->setMinimumWidth(96);
    formRow->addWidget(m_durationSpin);
    controlLayout->addLayout(formRow);

    QHBoxLayout *buttonRow = new QHBoxLayout();
    buttonRow->setSpacing(10);
    m_startButton = new QPushButton(QStringLiteral("启动模拟灌溉（MQTT）"), controlCard);
    m_startButton->setObjectName(QStringLiteral("irrigationStartButton"));
    m_startButton->setProperty("primary", true);
    m_startButton->setCursor(Qt::PointingHandCursor);
    m_startButton->setMinimumHeight(36);
    m_stopButton = new QPushButton(QStringLiteral("停止模拟灌溉（MQTT）"), controlCard);
    m_stopButton->setObjectName(QStringLiteral("irrigationStopButton"));
    m_stopButton->setCursor(Qt::PointingHandCursor);
    m_stopButton->setMinimumHeight(36);
    m_stopButton->setEnabled(false);
    buttonRow->addWidget(m_startButton);
    buttonRow->addWidget(m_stopButton);
    buttonRow->addStretch();
    controlLayout->addLayout(buttonRow);

    m_resultLabel = new QLabel(QStringLiteral("尚未下发灌溉命令"), controlCard);
    m_resultLabel->setObjectName(QStringLiteral("irrigationResultLabel"));
    m_resultLabel->setProperty("role", QStringLiteral("mutedLabel"));
    m_resultLabel->setWordWrap(true);
    controlLayout->addWidget(m_resultLabel);
    controlLayout->addStretch();
    topRow->addWidget(controlCard, 2);
    root->addLayout(topRow);

    // ---- Row 2: current state + auto irrigation policy ----
    QHBoxLayout *middleRow = new QHBoxLayout();
    middleRow->setSpacing(12);

    QFrame *stateCard = new QFrame(this);
    stateCard->setObjectName(QStringLiteral("card"));
    QVBoxLayout *stateLayout = new QVBoxLayout(stateCard);
    stateLayout->setContentsMargins(18, 14, 18, 14);
    stateLayout->setSpacing(6);
    QLabel *stateTitle = new QLabel(QStringLiteral("当前灌溉状态"), stateCard);
    stateTitle->setObjectName(QStringLiteral("sectionTitle"));
    m_stateLabel = new QLabel(QStringLiteral("当前状态：空闲"), stateCard);
    m_stateLabel->setObjectName(QStringLiteral("irrigationStateLabel"));
    m_stateLabel->setStyleSheet(QString::fromLatin1(kStatusNormal));
    m_stateLabel->setWordWrap(true);
    m_sessionDetailLabel = new QLabel(QStringLiteral("尚未下发灌溉命令"), stateCard);
    m_sessionDetailLabel->setObjectName(QStringLiteral("irrigationSessionDetailLabel"));
    m_sessionDetailLabel->setProperty("role", QStringLiteral("mutedLabel"));
    m_sessionDetailLabel->setWordWrap(true);
    m_deviceStatusLabel = new QLabel(QStringLiteral("当前设备：未选择"), stateCard);
    m_deviceStatusLabel->setObjectName(QStringLiteral("irrigationDeviceStatusLabel"));
    m_deviceStatusLabel->setProperty("role", QStringLiteral("mutedLabel"));
    m_deviceStatusLabel->setWordWrap(true);
    stateLayout->addWidget(stateTitle);
    stateLayout->addWidget(m_stateLabel);
    stateLayout->addWidget(m_sessionDetailLabel);
    stateLayout->addWidget(m_deviceStatusLabel);
    stateLayout->addStretch();
    middleRow->addWidget(stateCard, 1);

    QFrame *autoCard = new QFrame(this);
    autoCard->setObjectName(QStringLiteral("card"));
    QVBoxLayout *autoLayout = new QVBoxLayout(autoCard);
    autoLayout->setContentsMargins(18, 14, 18, 14);
    autoLayout->setSpacing(6);
    QLabel *autoTitle = new QLabel(QStringLiteral("自动灌溉策略（默认关闭）"), autoCard);
    autoTitle->setObjectName(QStringLiteral("sectionTitle"));
    m_autoCheck = new QCheckBox(
        QStringLiteral("启用自动灌溉（仅模拟设备，依据 soil_moisture）"), autoCard);
    m_autoCheck->setObjectName(QStringLiteral("autoIrrigationCheck"));
    m_autoCheck->setChecked(false);
    m_autoStateLabel = new QLabel(QStringLiteral("已停用（自动灌溉默认关闭）"), autoCard);
    m_autoStateLabel->setObjectName(QStringLiteral("autoIrrigationStateLabel"));
    m_autoStateLabel->setProperty("role", QStringLiteral("mutedLabel"));
    m_autoStateLabel->setWordWrap(true);
    m_autoConfigLabel = new QLabel(autoCard);
    m_autoConfigLabel->setObjectName(QStringLiteral("autoIrrigationConfigLabel"));
    m_autoConfigLabel->setProperty("role", QStringLiteral("mutedLabel"));
    m_autoConfigLabel->setWordWrap(true);
    autoLayout->addWidget(autoTitle);
    autoLayout->addWidget(m_autoCheck);
    autoLayout->addWidget(m_autoStateLabel);
    autoLayout->addWidget(m_autoConfigLabel);
    autoLayout->addStretch();
    middleRow->addWidget(autoCard, 1);
    root->addLayout(middleRow);

    // ---- Row 3: persisted irrigation records ----
    QFrame *recordsCard = new QFrame(this);
    recordsCard->setObjectName(QStringLiteral("card"));
    QVBoxLayout *recordsLayout = new QVBoxLayout(recordsCard);
    recordsLayout->setContentsMargins(16, 12, 16, 14);
    recordsLayout->setSpacing(8);
    QHBoxLayout *recordsHeader = new QHBoxLayout();
    QLabel *recordsTitle = new QLabel(QStringLiteral("灌溉执行记录（本地 SQLite 持久化）"), recordsCard);
    recordsTitle->setObjectName(QStringLiteral("sectionTitle"));
    m_recordCountLabel = new QLabel(QStringLiteral("已加载 0 条"), recordsCard);
    m_recordCountLabel->setObjectName(QStringLiteral("irrigationRecordCountLabel"));
    m_recordCountLabel->setProperty("role", QStringLiteral("mutedLabel"));
    recordsHeader->addWidget(recordsTitle);
    recordsHeader->addStretch();
    recordsHeader->addWidget(m_recordCountLabel);
    recordsLayout->addLayout(recordsHeader);

    m_historyStatusLabel = new QLabel(QStringLiteral("尚未从数据库加载灌溉记录"), recordsCard);
    m_historyStatusLabel->setObjectName(QStringLiteral("irrigationHistoryStatusLabel"));
    m_historyStatusLabel->setProperty("role", QStringLiteral("mutedLabel"));
    m_historyStatusLabel->setWordWrap(true);
    recordsLayout->addWidget(m_historyStatusLabel);

    m_emptyLabel = new QLabel(QStringLiteral("暂无灌溉执行记录"), recordsCard);
    m_emptyLabel->setObjectName(QStringLiteral("irrigationEmptyLabel"));
    m_emptyLabel->setProperty("role", QStringLiteral("emptyHint"));
    recordsLayout->addWidget(m_emptyLabel);
    m_recordTable = new QTableWidget(0, 8, recordsCard);
    m_recordTable->setObjectName(QStringLiteral("irrigationRecordTable"));
    m_recordTable->setHorizontalHeaderLabels(QStringList()
        << QStringLiteral("时间") << QStringLiteral("设备 ID") << QStringLiteral("命令 ID")
        << QStringLiteral("触发方式") << QStringLiteral("时长") << QStringLiteral("结果")
        << QStringLiteral("ACK") << QStringLiteral("来源"));
    m_recordTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_recordTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_recordTable->setAlternatingRowColors(true);
    m_recordTable->verticalHeader()->setVisible(false);
    m_recordTable->verticalHeader()->setDefaultSectionSize(30);
    m_recordTable->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    m_recordTable->setShowGrid(false);
    recordsLayout->addWidget(m_recordTable, 1);
    root->addWidget(recordsCard, 1);

    connect(m_startButton, &QPushButton::clicked, this, &IrrigationPage::onStartClicked);
    connect(m_stopButton, &QPushButton::clicked, this, &IrrigationPage::onStopClicked);
    connect(m_deviceCombo, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, &IrrigationPage::onDeviceChanged);
    connect(m_autoCheck, &QCheckBox::toggled, this, &IrrigationPage::onAutoCheckToggled);

    if (m_control != nullptr) {
        connect(m_control, &IrrigationControlService::sessionChanged,
                this, &IrrigationPage::onSessionChanged);
        connect(m_control, &IrrigationControlService::recordPersisted,
                this, &IrrigationPage::onRecordPersisted);
        connect(m_control, &IrrigationControlService::ackIgnored,
                this, &IrrigationPage::onAckIgnored);
        connect(m_control, &IrrigationControlService::requestRejected,
                this, &IrrigationPage::onRequestRejected);
    }
    if (m_policy != nullptr) {
        connect(m_policy, &AutoIrrigationPolicy::stateChanged,
                this, &IrrigationPage::onPolicyStateChanged);
        connect(m_policy, &AutoIrrigationPolicy::enabledChanged,
                this, &IrrigationPage::onPolicyEnabledChanged);
    }
    if (m_alarmMonitor != nullptr) {
        connect(m_alarmMonitor, &WaterShortageAlarmMonitor::statusChanged,
                this, &IrrigationPage::onDroughtAlarmStatusChanged);
        onDroughtAlarmStatusChanged(m_alarmMonitor->statusText());
    }

    refreshPolicyDisplay();
    updateDevices(QList<DeviceState>());
}

void IrrigationPage::updateDevices(const QList<DeviceState> &devices)
{
    const MetricSnapshot soil = latestMetric(devices, SensorField::SoilMoisture);
    if (soil.available && soil.source == MqttSource::Simulation) {
        m_soilValue->setText(formatSoilMoisture(true, soil.value));
        m_soilSource->setText(
            QStringLiteral("模拟数据（source=simulation）· 设备 %1；当前无真实土壤湿度传感器，"
                           "该值不来自空气湿度。")
                .arg(soil.deviceId));
    } else {
        m_soilValue->setText(QStringLiteral("暂无数据"));
        m_soilSource->setText(
            QStringLiteral("等待模拟设备提供 soil_moisture；硬件设备不提供土壤湿度，"
                           "不会用 air_humidity 填充。"));
    }

    m_devices = devices;
    m_deviceStates.clear();
    for (const DeviceState &state : devices) {
        m_deviceStates.insert(state.deviceId, state);
    }
    rebuildDeviceCombo();
    refreshDeviceStatusLabel();
    refreshActionAvailability();
}

void IrrigationPage::setBrokerConnected(bool connected)
{
    m_brokerConnected = connected;
    m_brokerLabel->setText(connected ? QStringLiteral("MQTT：已连接（QoS 1 命令）")
                                     : QStringLiteral("MQTT：未连接"));
    refreshActionAvailability();
}

void IrrigationPage::rebuildDeviceCombo()
{
    const QString previous = selectedDeviceId();
    const QSignalBlocker blocker(m_deviceCombo);
    m_deviceCombo->clear();
    for (const DeviceState &state : m_devices) {
        if (state.source != MqttSource::Simulation) {
            continue;
        }
        const QString onlineText = deviceOnlineLabel(state) == QStringLiteral("在线")
            ? QStringLiteral("在线") : deviceOnlineLabel(state);
        m_deviceCombo->addItem(
            QStringLiteral("%1（模拟设备 simulation · %2）").arg(state.deviceId, onlineText),
            state.deviceId);
    }
    if (m_deviceCombo->count() == 0) {
        m_deviceCombo->addItem(QStringLiteral("暂无可用模拟设备"), QString());
    }
    QString wanted = m_preferredDeviceId;
    if (wanted.isEmpty()) {
        wanted = previous;
    }
    int index = m_deviceCombo->findData(wanted);
    if (index < 0) {
        index = 0;
    }
    m_deviceCombo->setCurrentIndex(index);
    const QString nowSelected = selectedDeviceId();
    if (!nowSelected.isEmpty() && nowSelected != previous) {
        // This runs from updateDevices() inside deviceStateChanged handlers;
        // notify listeners (auto policy target) on the next event-loop turn to
        // avoid re-entrant evaluation while the device table is updating.
        const QString notifyId = nowSelected;
        QMetaObject::invokeMethod(this, [this, notifyId]() {
            emit selectedDeviceChanged(notifyId);
        }, Qt::QueuedConnection);
    }
}

void IrrigationPage::refreshDeviceStatusLabel()
{
    const QString deviceId = selectedDeviceId();
    if (deviceId.isEmpty()) {
        m_deviceStatusLabel->setText(
            QStringLiteral("当前设备：未选择（等待 source=simulation 的模拟灌溉设备上线）"));
        return;
    }
    const auto it = m_deviceStates.constFind(deviceId);
    if (it == m_deviceStates.constEnd()) {
        m_deviceStatusLabel->setText(
            QStringLiteral("当前设备：%1（模拟设备 simulation，暂无状态）").arg(deviceId));
        return;
    }
    m_deviceStatusLabel->setText(
        QStringLiteral("当前设备：%1（模拟设备 simulation，%2；支持模拟灌溉：是，仅模拟）")
            .arg(deviceId, deviceOnlineLabel(it.value())));
}

void IrrigationPage::refreshActionAvailability()
{
    const QString deviceId = selectedDeviceId();
    const bool hasDevice = !deviceId.isEmpty();
    m_startButton->setEnabled(hasDevice);
    bool canStop = false;
    if (hasDevice && m_control != nullptr) {
        IrrigationSession session;
        if (m_control->sessionForDevice(deviceId, &session)
            && session.state == IrrigationCommandState::Executing
            && session.activeAction == IrrigationAction::Start) {
            canStop = true;
        }
    }
    m_stopButton->setEnabled(canStop);
}

void IrrigationPage::refreshAutoConfigLabel()
{
    if (m_policy == nullptr) {
        m_autoConfigLabel->setText(QStringLiteral("自动灌溉策略未配置"));
        return;
    }
    m_autoConfigLabel->setText(
        QStringLiteral("迟滞控制：soil_moisture < 下限触发，≥ 上限恢复；单次自动时长 %1 秒"
                       "（单次最大 %2 秒）；冷却 %3 秒；数据过期阈值 %4 秒；"
                       "仅模拟设备；仅使用 soil_moisture（不使用空气湿度/温度/光照）")
            .arg(m_policy->autoDurationSec())
            .arg(m_policy->maxDurationSec())
            .arg(m_policy->cooldownSec())
            .arg(m_policy->soilMaxAgeSec()));
}

void IrrigationPage::refreshPolicyDisplay()
{
    if (m_policy == nullptr) {
        m_autoCheck->setEnabled(false);
        m_autoCheck->setChecked(false);
        m_autoStateLabel->setText(QStringLiteral("自动灌溉策略未配置"));
        refreshAutoConfigLabel();
        return;
    }
    m_autoCheck->setEnabled(true);
    {
        const QSignalBlocker blocker(m_autoCheck);
        m_autoCheck->setChecked(m_policy->isEnabled());
    }
    m_autoStateLabel->setText(m_policy->stateText());
    refreshAutoConfigLabel();
}

QString IrrigationPage::selectedDeviceId() const
{
    if (m_deviceCombo == nullptr) {
        return QString();
    }
    return m_deviceCombo->currentData().toString();
}

bool IrrigationPage::selectDevice(const QString &deviceId)
{
    m_preferredDeviceId = deviceId.trimmed();
    const int index = m_deviceCombo->findData(m_preferredDeviceId);
    if (index < 0) {
        return false;
    }
    m_deviceCombo->setCurrentIndex(index);
    return true;
}

void IrrigationPage::setDurationSec(int seconds)
{
    m_durationSpin->setValue(qBound(1, seconds, 3600));
}

int IrrigationPage::durationSec() const
{
    return m_durationSpin->value();
}

bool IrrigationPage::startManualIrrigation(QString *error)
{
    if (error != nullptr) {
        error->clear();
    }
    const QString deviceId = selectedDeviceId();
    if (deviceId.isEmpty()) {
        const QString message = QStringLiteral("未选择模拟设备，无法启动灌溉");
        m_resultLabel->setStyleSheet(QString::fromLatin1(kStatusError));
        m_resultLabel->setText(QStringLiteral("启动失败：%1").arg(message));
        if (error != nullptr) {
            *error = message;
        }
        return false;
    }
    if (m_control == nullptr) {
        const QString message = QStringLiteral("灌溉控制服务未配置");
        m_resultLabel->setStyleSheet(QString::fromLatin1(kStatusError));
        m_resultLabel->setText(QStringLiteral("启动失败：%1").arg(message));
        if (error != nullptr) {
            *error = message;
        }
        return false;
    }
    QString requestError;
    if (!m_control->requestStart(deviceId, m_durationSpin->value(),
                                 IrrigationMode::Manual, &requestError)) {
        // requestRejected/sessionChanged signals already updated the labels;
        // keep an explicit error result for tests and screen readers.
        m_resultLabel->setStyleSheet(QString::fromLatin1(kStatusError));
        m_resultLabel->setText(QStringLiteral("启动失败：%1").arg(requestError));
        if (error != nullptr) {
            *error = requestError;
        }
        return false;
    }
    m_resultLabel->setStyleSheet(QString());
    m_resultLabel->setText(QStringLiteral(
        "启动命令已发布（命令提交不等于执行成功），等待设备 ACK 确认…"));
    if (error != nullptr) {
        error->clear();
    }
    return true;
}

bool IrrigationPage::stopManualIrrigation(QString *error)
{
    if (error != nullptr) {
        error->clear();
    }
    const QString deviceId = selectedDeviceId();
    if (deviceId.isEmpty() || m_control == nullptr) {
        const QString message = QStringLiteral("当前没有可停止的模拟灌溉");
        m_resultLabel->setStyleSheet(QString::fromLatin1(kStatusError));
        m_resultLabel->setText(QStringLiteral("停止失败：%1").arg(message));
        if (error != nullptr) {
            *error = message;
        }
        return false;
    }
    QString requestError;
    if (!m_control->requestStop(deviceId, IrrigationMode::Manual, &requestError)) {
        m_resultLabel->setStyleSheet(QString::fromLatin1(kStatusError));
        m_resultLabel->setText(QStringLiteral("停止失败：%1").arg(requestError));
        if (error != nullptr) {
            *error = requestError;
        }
        return false;
    }
    m_resultLabel->setStyleSheet(QString());
    m_resultLabel->setText(QStringLiteral(
        "停止命令已发布，等待设备 ACK 确认（未确认前不视为已停止）…"));
    if (error != nullptr) {
        error->clear();
    }
    return true;
}

void IrrigationPage::onStartClicked()
{
    startManualIrrigation();
}

void IrrigationPage::onStopClicked()
{
    stopManualIrrigation();
}

void IrrigationPage::onDeviceChanged(int index)
{
    Q_UNUSED(index)
    m_preferredDeviceId = selectedDeviceId();
    refreshDeviceStatusLabel();
    refreshActionAvailability();
    emit selectedDeviceChanged(selectedDeviceId());
}

void IrrigationPage::onAutoCheckToggled(bool checked)
{
    if (m_policy != nullptr) {
        m_policy->setEnabled(checked);
    }
    refreshPolicyDisplay();
    emit autoToggled(checked);
}

void IrrigationPage::onPolicyEnabledChanged(bool enabled)
{
    if (m_autoCheck != nullptr) {
        const QSignalBlocker blocker(m_autoCheck);
        m_autoCheck->setChecked(enabled);
    }
    refreshPolicyDisplay();
}

void IrrigationPage::onDroughtAlarmStatusChanged(const QString &text)
{
    if (m_droughtAlarmLabel == nullptr) {
        return;
    }
    m_droughtAlarmLabel->setText(text);
    if (text.contains(QStringLiteral("缺水告警")) || text.contains(QStringLiteral("告警保持"))) {
        m_droughtAlarmLabel->setStyleSheet(QString::fromLatin1(kStatusError));
    } else if (text.startsWith(QStringLiteral("正常"))) {
        m_droughtAlarmLabel->setStyleSheet(QString::fromLatin1(kStatusNormal));
    } else {
        m_droughtAlarmLabel->setStyleSheet(QString::fromLatin1(kStatusMuted));
    }
}

void IrrigationPage::onPolicyStateChanged(const QString &text)
{
    if (m_autoStateLabel == nullptr) {
        return;
    }
    m_autoStateLabel->setText(text);
    const bool warning = text.contains(QStringLiteral("已锁定"))
        || text.contains(QStringLiteral("不可用")) || text.contains(QStringLiteral("触发失败"));
    m_autoStateLabel->setStyleSheet(warning
        ? QString::fromLatin1(kStatusError) : QString::fromLatin1(kStatusMuted));
}

void IrrigationPage::onSessionChanged(const IrrigationSession &session)
{
    m_stateLabel->setText(
        QStringLiteral("当前状态：%1").arg(irrigationCommandStateLabel(session.state)));
    m_stateLabel->setStyleSheet(stateColor(session.state));
    QString detail = QStringLiteral("设备 %1 · command_id=%2 · 动作=%3 · 模式=%4 · 时长=%5 秒 · ACK=%6")
        .arg(session.deviceId, session.activeCommandId,
             irrigationActionToString(session.activeAction) == QLatin1String("stop")
                 ? QStringLiteral("stop（停止）") : QStringLiteral("start（启动）"),
             irrigationModeLabel(session.mode))
        .arg(session.durationSeconds)
        .arg(session.ackResult.isEmpty() ? QStringLiteral("—") : session.ackResult);
    if (!session.message.isEmpty()) {
        detail += QStringLiteral("\n%1").arg(session.message);
    }
    if (session.state == IrrigationCommandState::Executing || !session.startCommandId.isEmpty()) {
        detail += QStringLiteral("\n启动命令 start_command_id=%1").arg(session.startCommandId);
    }
    m_sessionDetailLabel->setText(detail);

    const bool errorState = session.state == IrrigationCommandState::Failed
        || session.state == IrrigationCommandState::TimedOut
        || session.state == IrrigationCommandState::Cancelled;
    if (session.state == IrrigationCommandState::PendingSend
        || session.state == IrrigationCommandState::WaitingAck) {
        m_resultLabel->setStyleSheet(QString());
        m_resultLabel->setText(session.message);
    } else if (session.state == IrrigationCommandState::Executing) {
        m_resultLabel->setStyleSheet(QString::fromLatin1(kStatusNormal));
        m_resultLabel->setText(session.message);
    } else {
        m_resultLabel->setStyleSheet(errorState ? QString::fromLatin1(kStatusError)
                                                : QString::fromLatin1(kStatusNormal));
        m_resultLabel->setText(QStringLiteral("%1（%2）")
                                   .arg(session.message,
                                        irrigationCommandStateLabel(session.state)));
    }
    refreshActionAvailability();
    refreshDeviceStatusLabel();
}

void IrrigationPage::onRecordPersisted(const IrrigationRecord &record, bool ok, const QString &error)
{
    appendRecordRow(record);
    if (ok) {
        ++m_totalPersisted;
        refreshCounts();
        m_historyStatusLabel->setStyleSheet(QString::fromLatin1(kStatusNormal));
        m_historyStatusLabel->setText(
            QStringLiteral("最近一次灌溉记录已写入本地 SQLite（仅模拟执行，source=simulation）"));
    } else {
        refreshCounts();
        m_historyStatusLabel->setStyleSheet(QString::fromLatin1(kStatusError));
        m_historyStatusLabel->setText(
            QStringLiteral("灌溉记录写入数据库失败：%1（记录未持久化，重启后不会恢复）").arg(error));
        emit databaseError(QStringLiteral("灌溉记录写入数据库失败：%1").arg(error));
    }
}

void IrrigationPage::onAckIgnored(const QString &deviceId, const QString &commandId,
                                  const QString &reason)
{
    const QString selected = selectedDeviceId();
    if (!selected.isEmpty() && deviceId != selected) {
        return;
    }
    m_historyStatusLabel->setStyleSheet(QString::fromLatin1(kStatusMuted));
    m_historyStatusLabel->setText(
        QStringLiteral("已忽略 ACK（device=%1 command_id=%2）：%3")
            .arg(deviceId, commandId.isEmpty() ? QStringLiteral("—") : commandId, reason));
}

void IrrigationPage::onRequestRejected(const QString &deviceId, const QString &reason)
{
    const QString selected = selectedDeviceId();
    if (!selected.isEmpty() && !deviceId.isEmpty() && deviceId != selected) {
        return;
    }
    m_resultLabel->setStyleSheet(QString::fromLatin1(kStatusError));
    m_resultLabel->setText(QStringLiteral("操作被拒绝：%1").arg(reason));
}

QString IrrigationPage::formatDuration(const IrrigationRecord &record) const
{
    return record.hasDuration ? QStringLiteral("%1 秒").arg(record.durationSeconds)
                              : QStringLiteral("—");
}

void IrrigationPage::appendRecordRow(const IrrigationRecord &record)
{
    m_recordTable->insertRow(0);
    QString result = record.result;
    if (!record.failureReason.isEmpty()) {
        result += QStringLiteral("；原因：%1").arg(record.failureReason);
    }
    const QString source = record.source == QLatin1String("simulation")
        ? QStringLiteral("simulation（仅模拟）") : record.source;
    m_recordTable->setItem(0, 0, makeItem(record.timestamp));
    m_recordTable->setItem(0, 1, makeItem(record.deviceId.isEmpty()
                                              ? QStringLiteral("—") : record.deviceId));
    m_recordTable->setItem(0, 2, makeItem(record.commandId.isEmpty()
                                              ? QStringLiteral("—") : record.commandId));
    m_recordTable->setItem(0, 3, makeItem(
        QStringLiteral("%1（%2）").arg(record.triggerType,
                                       record.mode == QLatin1String("automatic")
                                           ? QStringLiteral("自动") : QStringLiteral("手动"))));
    m_recordTable->setItem(0, 4, makeItem(formatDuration(record)));
    m_recordTable->setItem(0, 5, makeItem(result, Qt::AlignLeft | Qt::AlignVCenter));
    m_recordTable->setItem(0, 6, makeItem(record.ackResult.isEmpty()
                                              ? QStringLiteral("—") : record.ackResult));
    m_recordTable->setItem(0, 7, makeItem(source));
    while (m_recordTable->rowCount() > kHistoryLimit) {
        m_recordTable->removeRow(m_recordTable->rowCount() - 1);
    }
    m_emptyLabel->setVisible(m_recordTable->rowCount() == 0);
    refreshCounts();
}

void IrrigationPage::refreshCounts()
{
    if (m_recordCountLabel != nullptr) {
        m_recordCountLabel->setText(QStringLiteral("已持久化 %1 条（本页显示最近 %2 条）")
            .arg(m_totalPersisted).arg(m_recordTable->rowCount()));
    }
}

bool IrrigationPage::loadHistory(QString *error)
{
    if (m_repository == nullptr) {
        m_historyStatusLabel->setStyleSheet(QString::fromLatin1(kStatusError));
        m_historyStatusLabel->setText(QStringLiteral("读取灌溉记录失败：数据库尚未打开"));
        if (error != nullptr) {
            *error = m_historyStatusLabel->text();
        }
        return false;
    }
    QVector<IrrigationRecord> records;
    QString repositoryError;
    if (!m_repository->loadRecent(kHistoryLimit, &records, &repositoryError)) {
        // Keep any existing rows visible; only report the explicit error.
        m_historyStatusLabel->setStyleSheet(QString::fromLatin1(kStatusError));
        m_historyStatusLabel->setText(QStringLiteral("读取灌溉记录失败：%1").arg(repositoryError));
        if (error != nullptr) {
            *error = repositoryError;
        }
        emit databaseError(QStringLiteral("读取灌溉记录失败：%1").arg(repositoryError));
        return false;
    }

    m_recordTable->setRowCount(0);
    // loadRecent returns newest first; appendRecordRow inserts at row 0, so
    // iterate oldest -> newest to preserve the newest-first display order.
    for (int i = records.size() - 1; i >= 0; --i) {
        appendRecordRow(records.at(i));
    }
    m_totalPersisted = records.size();
    m_emptyLabel->setVisible(records.isEmpty());
    refreshCounts();
    m_historyStatusLabel->setStyleSheet(QString::fromLatin1(kStatusNormal));
    m_historyStatusLabel->setText(records.isEmpty()
        ? QStringLiteral("本地数据库中暂无灌溉记录（仅模拟执行，不控制真实水泵）")
        : QStringLiteral("已从本地数据库加载 %1 条灌溉记录（source=simulation，仅模拟执行，不代表真实水泵执行）")
              .arg(records.size()));
    if (error != nullptr) {
        error->clear();
    }
    return true;
}

int IrrigationPage::historyRowCount() const
{
    return m_recordTable != nullptr ? m_recordTable->rowCount() : 0;
}

QString IrrigationPage::resultText() const
{
    return m_resultLabel != nullptr ? m_resultLabel->text() : QString();
}

QString IrrigationPage::historyStatusText() const
{
    return m_historyStatusLabel != nullptr ? m_historyStatusLabel->text() : QString();
}

QString IrrigationPage::stateText() const
{
    return m_stateLabel != nullptr ? m_stateLabel->text() : QString();
}

QString IrrigationPage::autoStateText() const
{
    return m_autoStateLabel != nullptr ? m_autoStateLabel->text() : QString();
}

QString IrrigationPage::droughtAlarmText() const
{
    return m_droughtAlarmLabel != nullptr ? m_droughtAlarmLabel->text() : QString();
}

QString IrrigationPage::deviceStatusText() const
{
    return m_deviceStatusLabel != nullptr ? m_deviceStatusLabel->text() : QString();
}

} // namespace PlantCare
