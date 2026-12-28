#include "mainwindow.h"

#include "devicepage.h"
#include "displayutils.h"
#include "environmentpage.h"
#include "homepage.h"
#include "irrigationpage.h"
#include "plantpage.h"
#include "settingspage.h"
#include "../database/alarmrepository.h"
#include "../database/databasemanager.h"
#include "../database/irrigationrepository.h"
#include "../database/plantrepository.h"
#include "../database/telemetryrepository.h"
#include "../database/thresholdrepository.h"
#include "../models/alarmrecord.h"
#include "../models/irrigationrecord.h"
#include "../models/plantprofilemodel.h"
#include "../models/telemetryrecord.h"
#include "../mqtt/mqttprotocol.h"
#include "../services/autoirrigationpolicy.h"
#include "../services/irrigationcontrolservice.h"
#include "../services/irrigationpublisher.h"
#include "../services/watershortagealarmmonitor.h"

#include <QAbstractItemModel>
#include <QButtonGroup>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFrame>
#include <QHBoxLayout>
#include <QJsonDocument>
#include <QLabel>
#include <QList>
#include <QPushButton>
#include <QScrollArea>
#include <QStackedWidget>
#include <QTimer>
#include <QVBoxLayout>

namespace PlantCare {

using namespace DisplayUtils;

namespace {

const char *const kNavigationNames[6] = {
    "首页", "环境监测", "智能灌溉", "设备管理", "植物管理", "系统设置"
};

const char *const kNavigationObjectNames[6] = {
    "navHome", "navEnvironment", "navIrrigation", "navDevices", "navPlants", "navSettings"
};

QString appStyleSheet()
{
    return QStringLiteral(R"QSS(
QWidget {
    font-family: "Microsoft YaHei", "Segoe UI", sans-serif;
    font-size: 13px;
    color: #1f2937;
}
QWidget#mainRoot, QWidget#rightPane {
    background: #f4faf6;
}
QWidget#sideBar {
    background: #ffffff;
    border-right: 1px solid #dcece1;
}
QLabel#brandTitle {
    color: #1f7a3f;
    font-size: 24px;
    font-weight: 700;
}
QLabel#brandSubtitle, QLabel#brandFooter {
    color: #6b7280;
    font-size: 12px;
}
QPushButton[nav="true"] {
    text-align: left;
    padding: 10px 14px;
    border: none;
    border-radius: 8px;
    background: transparent;
    color: #374151;
    font-size: 14px;
}
QPushButton[nav="true"]:hover {
    background: #f0f9f3;
}
QPushButton[nav="true"]:checked {
    background: #e3f4e8;
    color: #1f7a3f;
    font-weight: 700;
    border-left: 4px solid #2f8f4e;
    padding-left: 10px;
}
QWidget#topBar {
    background: #ffffff;
    border-bottom: 1px solid #dcece1;
}
QLabel#topBrand {
    color: #1f7a3f;
    font-size: 20px;
    font-weight: 700;
}
QFrame#statusPill {
    background: #f0f9f3;
    border: 1px solid #d7ebdd;
    border-radius: 14px;
}
QLabel#topMqttLabel {
    color: #245236;
    font-weight: 600;
}
QLabel#topOnlineLabel {
    background: #f7fbf8;
    border: 1px solid #d7ebdd;
    border-radius: 14px;
    padding: 6px 12px;
    color: #1f7a3f;
    font-weight: 600;
}
QLabel#topTimeLabel {
    color: #374151;
    padding: 6px 2px;
}
QStackedWidget#pageStack {
    background: transparent;
}
QScrollArea[pageScroll="true"] {
    background: #f4faf6;
    border: none;
}
QScrollArea[pageScroll="true"] > QWidget > QWidget {
    background: #f4faf6;
}
QLabel#pageTitle {
    font-size: 22px;
    font-weight: 700;
    color: #173d28;
}
QLabel#pageSubtitle {
    color: #5b6b60;
}
QFrame#card {
    background: #ffffff;
    border: 1px solid #dcece1;
    border-radius: 12px;
}
QFrame#simNotice {
    background: #fff8e6;
    border: 1px solid #f0d58a;
    border-radius: 12px;
}
QLabel#noticeTitle {
    color: #8a5a00;
    font-weight: 700;
    font-size: 14px;
}
QLabel#noticeBody {
    color: #6b4b00;
}
QLabel#sectionTitle {
    font-size: 15px;
    font-weight: 700;
    color: #1f3b2b;
}
QLabel#cardTitle {
    color: #5b6b60;
    font-size: 12px;
}
QLabel#cardValue, QLabel[role="cardValue"] {
    color: #1f7a3f;
    font-size: 21px;
    font-weight: 700;
}
QLabel#cardSource, QLabel[role="cardSource"] {
    color: #6b7280;
    font-size: 11px;
}
QLabel#mutedLabel, QLabel[role="mutedLabel"] {
    color: #6b7280;
    font-size: 12px;
}
QLabel#emptyHint, QLabel[role="emptyHint"] {
    color: #8a9a90;
    padding: 8px;
}
QLabel#overviewBanner, QLabel[role="overviewBanner"] {
    background: #eaf7ee;
    border: 1px solid #d3ebdb;
    border-radius: 10px;
    padding: 10px 12px;
    color: #245236;
}
QPushButton {
    background: #ffffff;
    border: 1px solid #cfe2d5;
    border-radius: 8px;
    padding: 7px 14px;
    color: #1f3b2b;
}
QPushButton:hover {
    background: #f0f9f3;
    border-color: #a9d2b8;
}
QPushButton:disabled {
    color: #9ca3af;
    border-color: #e5e7eb;
    background: #f9fafb;
}
QPushButton[primary="true"] {
    background: #2f8f4e;
    border-color: #2f8f4e;
    color: #ffffff;
    font-weight: 600;
}
QPushButton[primary="true"]:hover {
    background: #267a41;
}
QPushButton[primary="true"]:disabled {
    background: #b7d8c2;
    border-color: #b7d8c2;
    color: #ffffff;
}
QLineEdit, QSpinBox, QDoubleSpinBox, QComboBox, QPlainTextEdit {
    background: #ffffff;
    border: 1px solid #cfe2d5;
    border-radius: 7px;
    padding: 5px 8px;
    selection-background-color: #bfe5cc;
}
QLineEdit:focus, QSpinBox:focus, QDoubleSpinBox:focus, QComboBox:focus, QPlainTextEdit:focus {
    border: 1px solid #2f8f4e;
}
QTableWidget, QTableView {
    background: #ffffff;
    alternate-background-color: #f7fbf8;
    border: 1px solid #e3efe7;
    border-radius: 8px;
    selection-background-color: #dff2e5;
    selection-color: #173d28;
}
QHeaderView::section {
    background: #eef8f1;
    border: none;
    border-bottom: 1px solid #d7ebdd;
    padding: 6px 4px;
    color: #2f5a41;
    font-weight: 600;
}
)QSS");
}

} // namespace

MainWindow::MainWindow(const QString &databasePath, QWidget *parent)
    : QWidget(parent)
{
    setObjectName(QStringLiteral("mainRoot"));
    setAttribute(Qt::WA_StyledBackground, true);

    // Database objects exist before the pages so every repository can be
    // injected; the connection is opened after buildUi() so startup database
    // messages are also visible in the UI log view and replay into the file.
    m_database = new DatabaseManager(databasePath, QString(), this);
    m_plantRepository = new PlantRepository(m_database, this);
    m_thresholdRepository = new ThresholdRepository(m_database, this);
    m_telemetryRepository = new TelemetryRepository(m_database, this);
    m_irrigationRepository = new IrrigationRepository(m_database, this);
    m_alarmRepository = new AlarmRepository(m_database, this);

    // MQTT client, device state and irrigation control service exist before
    // buildUi() so the irrigation page can be wired to them.
    m_client = new MqttClient(this);
    m_deviceManager = new DeviceStatusManager(30, this);
    m_irrigationPublisher = new MqttIrrigationPublisher(m_client, this);
    m_irrigationService = new IrrigationControlService(m_irrigationPublisher, m_deviceManager,
                                                       m_irrigationRepository, this);
    m_autoPolicy = new AutoIrrigationPolicy(m_irrigationService, m_deviceManager, this);
    m_alarmMonitor = new WaterShortageAlarmMonitor(m_deviceManager, this);

    buildUi();

    QString dbError;
    m_databaseReady = m_database->open(&dbError);
    if (m_databaseReady) {
        appendLog(QStringLiteral("数据库"),
                  QStringLiteral("数据库已就绪：%1（schema v%2，SQLite WAL）")
                      .arg(QDir::toNativeSeparators(m_database->databasePath()))
                      .arg(m_database->schemaVersion()));
    } else {
        m_databaseInitError = dbError.isEmpty()
            ? QStringLiteral("未知数据库初始化错误") : dbError;
        appendLog(QStringLiteral("数据库"),
                  QStringLiteral("数据库初始化失败：%1（路径：%2）")
                      .arg(m_databaseInitError,
                           QDir::toNativeSeparators(m_database->databasePath())));
    }

    // ---- Load persisted state (never wipe an existing database) ----
    if (m_databaseReady) {
        QString loadError;
        if (m_plantModel->load(&loadError)) {
            m_homePage->setPlantCount(m_plantModel->plantCount());
            appendLog(QStringLiteral("数据库"),
                      QStringLiteral("已加载植物档案 %1 份").arg(m_plantModel->plantCount()));
        } else {
            appendLog(QStringLiteral("数据库"),
                      QStringLiteral("植物档案加载失败：%1").arg(loadError));
        }

        bool initializedDefaults = false;
        if (m_settingsPage->loadThresholds(&loadError, &initializedDefaults)) {
            appendLog(QStringLiteral("数据库"), m_settingsPage->databaseStatusMessage());
            m_alarmMonitor->setThresholds(m_settingsPage->thresholds());
        } else {
            appendLog(QStringLiteral("数据库"),
                      QStringLiteral("养护阈值加载失败：%1").arg(loadError));
        }

        if (m_irrigationPage->loadHistory(&loadError)) {
            appendLog(QStringLiteral("数据库"),
                      QStringLiteral("已加载灌溉记录 %1 条")
                          .arg(m_irrigationPage->historyRowCount()));
        } else {
            appendLog(QStringLiteral("数据库"),
                      QStringLiteral("灌溉记录加载失败：%1").arg(loadError));
        }
        QVector<IrrigationRecord> persistedIrrigation;
        QString homeHistoryError;
        if (m_irrigationRepository->loadRecent(50, &persistedIrrigation, &homeHistoryError)) {
            m_homePage->setIrrigationHistory(persistedIrrigation);
        } else {
            appendLog(QStringLiteral("数据库"),
                      QStringLiteral("首页灌溉记录加载失败：%1").arg(homeHistoryError));
        }

        QVector<AlarmRecord> persistedAlarms;
        QString alarmHistoryError;
        if (m_alarmRepository->loadRecent(50, &persistedAlarms, &alarmHistoryError)) {
            m_homePage->setAlarmHistory(persistedAlarms);
            m_alarmMonitor->restoreFromHistory(persistedAlarms);
            appendLog(QStringLiteral("数据库"),
                      QStringLiteral("已加载告警记录 %1 条").arg(persistedAlarms.size()));
        } else {
            appendLog(QStringLiteral("数据库"),
                      QStringLiteral("告警记录加载失败：%1").arg(alarmHistoryError));
        }

        if (m_environmentPage->reloadHistory()) {
            appendLog(QStringLiteral("数据库"),
                      QStringLiteral("已加载遥测历史总计 %1 条（表格按筛选分页显示，趋势最多 %2 点）")
                          .arg(m_environmentPage->historyTotalCount())
                          .arg(EnvironmentPage::kTrendLimit));
        } else {
            appendLog(QStringLiteral("数据库"),
                      QStringLiteral("遥测历史加载失败：%1")
                          .arg(m_environmentPage->historyStatusText()));
        }
    } else {
        // Surface the root cause on every data page instead of failing silently.
        QString ignored;
        m_settingsPage->loadThresholds(&ignored);
        m_irrigationPage->loadHistory();
        m_environmentPage->showDatabaseError(
            QStringLiteral("数据库初始化失败：%1").arg(m_databaseInitError));
        m_homePage->setPlantCount(0);
    }

    if (m_databaseReady) {
        m_autoPolicy->setThresholds(m_settingsPage->thresholds());
        m_alarmMonitor->setThresholds(m_settingsPage->thresholds());
        m_irrigationPage->refreshPolicyDisplay();
    }

    connect(m_irrigationService, &IrrigationControlService::logMessage,
            this, [this](const QString &level, const QString &text) {
                appendLog(level, text);
            });
    connect(m_autoPolicy, &AutoIrrigationPolicy::logMessage,
            this, [this](const QString &level, const QString &text) {
                appendLog(level, text);
            });
    connect(m_alarmMonitor, &WaterShortageAlarmMonitor::logMessage,
            this, [this](const QString &level, const QString &text) {
                appendLog(level, text);
            });
    connect(m_alarmMonitor, &WaterShortageAlarmMonitor::alarmRecordCreated,
            this, &MainWindow::handleAlarmRecord);
    connect(m_irrigationService, &IrrigationControlService::databaseError,
            this, [this](const QString &message) {
                appendLog(QStringLiteral("数据库"), message);
            });
    connect(m_irrigationService, &IrrigationControlService::ackIgnored,
            this, [this](const QString &deviceId, const QString &commandId,
                         const QString &reason) {
                appendLog(QStringLiteral("灌溉"),
                          QStringLiteral("忽略 ACK device=%1 command_id=%2 原因=%3")
                              .arg(deviceId,
                                   commandId.isEmpty() ? QStringLiteral("—") : commandId,
                                   reason));
            });
    connect(m_irrigationService, &IrrigationControlService::requestRejected,
            this, [this](const QString &deviceId, const QString &reason) {
                appendLog(QStringLiteral("灌溉"),
                          QStringLiteral("请求被拒绝 device=%1 原因=%2").arg(deviceId, reason));
            });
    connect(m_irrigationService, &IrrigationControlService::recordPersisted,
            this, [this](const IrrigationRecord &record, bool ok, const QString &) {
                if (!ok) {
                    return; // database error is logged by the service/page
                }
                m_homePage->addIrrigationRecord(
                    record.timestamp,
                    record.deviceId.isEmpty() ? QStringLiteral("模拟设备") : record.deviceId,
                    QStringLiteral("%1（%2）").arg(record.triggerType,
                                                   record.mode == QLatin1String("automatic")
                                                       ? QStringLiteral("自动")
                                                       : QStringLiteral("手动")),
                    record.result);
            });

    connect(m_client, &MqttClient::connectionStateChanged,
            this, &MainWindow::onConnectionStateChanged);
    connect(m_client, &MqttClient::subscribed, this, &MainWindow::onSubscribed);
    connect(m_client, &MqttClient::unsubscribed, this, &MainWindow::onUnsubscribed);
    connect(m_client, &MqttClient::publishStatusChanged,
            this, &MainWindow::onPublishStatusChanged);
    connect(m_client, &MqttClient::messageParsed, this, &MainWindow::onMessageParsed);
    connect(m_client, &MqttClient::messageRejected, this, &MainWindow::onMessageRejected);
    connect(m_client, &MqttClient::errorOccurred, this, &MainWindow::onErrorOccurred);

    connect(m_deviceManager, &DeviceStatusManager::deviceStateChanged,
            this, &MainWindow::onDeviceStateChanged);
    connect(m_deviceManager, &DeviceStatusManager::staleMessageIgnored,
            this, &MainWindow::onStaleMessageIgnored);

    // Register the default subscriptions. They are kept by MqttClient and
    // (re)applied automatically after every successful connection.
    const QStringList filters = MqttProtocol::defaultSubscriptionFilters();
    for (const QString &filter : filters) {
        m_client->subscribeTopic(filter, 1);
    }

    applyConnectionState(MqttClient::ConnectionState::Disconnected, QStringLiteral("尚未连接"));
    m_settingsPage->setSubscribedCount(0);
    appendLog(QStringLiteral("系统"),
              QStringLiteral("PlantCare 桌面端已启动，MQTT 基础模块就绪（Qt %1）").arg(qVersion()));
}

QString MainWindow::databasePath() const
{
    return m_database != nullptr ? m_database->databasePath() : QString();
}

MainWindow::~MainWindow()
{
    if (m_logFile != nullptr) {
        m_logFile->flush();
        m_logFile->close();
    }
}

void MainWindow::buildUi()
{
    setWindowTitle(QStringLiteral("PlantCare"));
    resize(1280, 840);
    setMinimumSize(1120, 720);

    QHBoxLayout *root = new QHBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(0);

    // ---- Fixed left navigation ----
    QWidget *sidebar = new QWidget(this);
    sidebar->setObjectName(QStringLiteral("sideBar"));
    sidebar->setFixedWidth(200);
    QVBoxLayout *sideLayout = new QVBoxLayout(sidebar);
    sideLayout->setContentsMargins(14, 20, 14, 18);
    sideLayout->setSpacing(6);

    QLabel *brand = new QLabel(QStringLiteral("PlantCare"), sidebar);
    brand->setObjectName(QStringLiteral("brandTitle"));
    QLabel *brandSubtitle = new QLabel(QStringLiteral("植物养护与自动灌溉"), sidebar);
    brandSubtitle->setObjectName(QStringLiteral("brandSubtitle"));
    sideLayout->addWidget(brand);
    sideLayout->addWidget(brandSubtitle);
    sideLayout->addSpacing(18);

    QButtonGroup *navGroup = new QButtonGroup(this);
    navGroup->setExclusive(true);
    for (int i = 0; i < 6; ++i) {
        QPushButton *button = new QPushButton(QString::fromUtf8(kNavigationNames[i]), sidebar);
        button->setObjectName(QString::fromLatin1(kNavigationObjectNames[i]));
        button->setProperty("nav", true);
        button->setCheckable(true);
        button->setCursor(Qt::PointingHandCursor);
        button->setMinimumHeight(42);
        navGroup->addButton(button, i);
        sideLayout->addWidget(button);
        m_navButtons[i] = button;
        connect(button, &QPushButton::clicked, this, [this, i]() {
            showPage(static_cast<Page>(i));
        });
    }
    sideLayout->addStretch();
    QLabel *footer = new QLabel(
        QStringLiteral("本地 SQLite 持久化\n植物档案 · 养护阈值 · 遥测历史 · 灌溉记录"), sidebar);
    footer->setObjectName(QStringLiteral("brandFooter"));
    footer->setWordWrap(true);
    sideLayout->addWidget(footer);
    root->addWidget(sidebar);

    // ---- Right side: top status bar + page stack ----
    QWidget *rightPane = new QWidget(this);
    rightPane->setObjectName(QStringLiteral("rightPane"));
    QVBoxLayout *rightLayout = new QVBoxLayout(rightPane);
    rightLayout->setContentsMargins(0, 0, 0, 0);
    rightLayout->setSpacing(0);

    QWidget *topBar = new QWidget(rightPane);
    topBar->setObjectName(QStringLiteral("topBar"));
    topBar->setFixedHeight(64);
    QHBoxLayout *topLayout = new QHBoxLayout(topBar);
    topLayout->setContentsMargins(24, 0, 24, 0);
    topLayout->setSpacing(14);

    QLabel *topBrand = new QLabel(QStringLiteral("PlantCare"), topBar);
    topBrand->setObjectName(QStringLiteral("topBrand"));
    topLayout->addWidget(topBrand);
    topLayout->addStretch();

    QFrame *statusPill = new QFrame(topBar);
    statusPill->setObjectName(QStringLiteral("statusPill"));
    QHBoxLayout *pillLayout = new QHBoxLayout(statusPill);
    pillLayout->setContentsMargins(10, 6, 12, 6);
    pillLayout->setSpacing(7);
    m_topMqttDot = new QLabel(statusPill);
    m_topMqttDot->setObjectName(QStringLiteral("topMqttDot"));
    m_topMqttDot->setFixedSize(10, 10);
    m_topMqttLabel = new QLabel(QStringLiteral("MQTT：未连接"), statusPill);
    m_topMqttLabel->setObjectName(QStringLiteral("topMqttLabel"));
    pillLayout->addWidget(m_topMqttDot);
    pillLayout->addWidget(m_topMqttLabel);
    topLayout->addWidget(statusPill);

    m_topOnlineLabel = new QLabel(QStringLiteral("在线设备：0"), topBar);
    m_topOnlineLabel->setObjectName(QStringLiteral("topOnlineLabel"));
    topLayout->addWidget(m_topOnlineLabel);

    m_topTimeLabel = new QLabel(topBar);
    m_topTimeLabel->setObjectName(QStringLiteral("topTimeLabel"));
    topLayout->addWidget(m_topTimeLabel);

    rightLayout->addWidget(topBar);

    m_stacked = new QStackedWidget(rightPane);
    m_stacked->setObjectName(QStringLiteral("pageStack"));

    m_plantModel = new PlantProfileModel(m_plantRepository, this);
    m_homePage = new HomePage(m_stacked);
    m_environmentPage = new EnvironmentPage(m_telemetryRepository, m_stacked);
    m_irrigationPage = new IrrigationPage(m_irrigationRepository, m_irrigationService,
                                          m_autoPolicy, m_alarmMonitor, m_stacked);
    m_devicePage = new DevicePage(m_stacked);
    m_plantPage = new PlantPage(m_plantModel, m_stacked);
    m_settingsPage = new SettingsPage(m_thresholdRepository, m_stacked);

    // Each page is hosted in a vertical-only scroll area so that pages remain
    // fully usable at the minimum window height (1120x720).
    const QList<QWidget *> pages = {
        m_homePage, m_environmentPage, m_irrigationPage,
        m_devicePage, m_plantPage, m_settingsPage
    };
    for (QWidget *page : pages) {
        QScrollArea *scroll = new QScrollArea(m_stacked);
        scroll->setObjectName(page->objectName() + QStringLiteral("Scroll"));
        scroll->setProperty("pageScroll", true);
        scroll->setWidgetResizable(true);
        scroll->setFrameShape(QFrame::NoFrame);
        scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        scroll->setWidget(page);
        m_stacked->addWidget(scroll);
    }
    rightLayout->addWidget(m_stacked, 1);
    root->addWidget(rightPane, 1);

    setStyleSheet(appStyleSheet());

    connect(m_plantPage, &PlantPage::plantCountChanged,
            m_homePage, &HomePage::setPlantCount);
    connect(m_plantPage, &PlantPage::databaseError, this, [this](const QString &message) {
        appendLog(QStringLiteral("数据库"), message);
    });
    connect(m_irrigationPage, &IrrigationPage::databaseError, this, [this](const QString &message) {
        appendLog(QStringLiteral("数据库"), message);
    });
    connect(m_settingsPage, &SettingsPage::databaseError, this, [this](const QString &message) {
        appendLog(QStringLiteral("数据库"), message);
    });
    connect(m_irrigationPage, &IrrigationPage::selectedDeviceChanged,
            m_autoPolicy, &AutoIrrigationPolicy::setTargetDeviceId);
    connect(m_irrigationPage, &IrrigationPage::selectedDeviceChanged,
            m_alarmMonitor, &WaterShortageAlarmMonitor::setTargetDeviceId);
    connect(m_settingsPage, &SettingsPage::connectRequested,
            this, &MainWindow::onConnectRequested);
    connect(m_settingsPage, &SettingsPage::disconnectRequested,
            this, &MainWindow::onDisconnectClicked);
    connect(m_settingsPage, &SettingsPage::inputError,
            this, [this](const QString &message) {
                appendLog(QStringLiteral("错误"), message);
            });
    connect(m_settingsPage, &SettingsPage::thresholdsSaved,
            this, [this](const CareThresholds &thresholds) {
                m_autoPolicy->setThresholds(thresholds);
                m_alarmMonitor->setThresholds(thresholds);
                m_irrigationPage->refreshPolicyDisplay();
                appendLog(QStringLiteral("设置"),
                          QStringLiteral("基础养护阈值已更新并保存到本地数据库（自动灌溉仅依据 soil_moisture）"));
            });
    m_irrigationPage->setBrokerConnected(false);

    m_homePage->setPlantCount(m_plantModel->plantCount());
    showPage(Page::Home);

    QTimer *clock = new QTimer(this);
    connect(clock, &QTimer::timeout, this, &MainWindow::updateClock);
    clock->start(1000);
    updateClock();
}

MainWindow::Page MainWindow::currentPage() const
{
    return static_cast<Page>(m_stacked->currentIndex());
}

void MainWindow::showPage(MainWindow::Page page)
{
    const int index = static_cast<int>(page);
    if (index < 0 || index >= pageCount() || m_stacked == nullptr) {
        return;
    }
    m_stacked->setCurrentIndex(index);
    if (m_navButtons[index] != nullptr) {
        m_navButtons[index]->setChecked(true);
    }
}

int MainWindow::pageCount() const
{
    return 6;
}

QString MainWindow::pageTitle(MainWindow::Page page) const
{
    const int index = static_cast<int>(page);
    if (index < 0 || index >= 6) {
        return QString();
    }
    return QString::fromUtf8(kNavigationNames[index]);
}

PlantProfileModel *MainWindow::plantModel() const
{
    return m_plantModel;
}

CareThresholds MainWindow::thresholds() const
{
    return m_settingsPage->thresholds();
}

void MainWindow::setIrrigationPublisherForTest(IrrigationCommandPublisher *publisher)
{
    if (m_irrigationService != nullptr) {
        m_irrigationService->setPublisher(publisher);
    }
}

void MainWindow::setIrrigationDevice(const QString &deviceId)
{
    if (m_irrigationPage != nullptr) {
        m_irrigationPage->selectDevice(deviceId);
    }
}

void MainWindow::setIrrigationDurationSec(int seconds)
{
    if (m_irrigationPage != nullptr) {
        m_irrigationPage->setDurationSec(seconds);
    }
}

bool MainWindow::startManualIrrigation(QString *error)
{
    return m_irrigationPage != nullptr && m_irrigationPage->startManualIrrigation(error);
}

bool MainWindow::stopManualIrrigation(QString *error)
{
    return m_irrigationPage != nullptr && m_irrigationPage->stopManualIrrigation(error);
}

void MainWindow::setAutoIrrigationEnabled(bool enabled)
{
    if (m_autoPolicy != nullptr) {
        m_autoPolicy->setEnabled(enabled);
    }
    if (m_irrigationPage != nullptr) {
        m_irrigationPage->refreshPolicyDisplay();
    }
}

void MainWindow::updateClock()
{
    m_topTimeLabel->setText(
        QDateTime::currentDateTime().toString(QStringLiteral("yyyy-MM-dd HH:mm:ss")));
}

void MainWindow::setBrokerDefaults(const QString &host, quint16 port, const QString &clientId)
{
    m_settingsPage->setBrokerDefaults(host, port, clientId);
}

void MainWindow::setHeartbeatTimeoutSec(int seconds)
{
    m_deviceManager->setHeartbeatTimeoutSec(seconds);
}

void MainWindow::setLogFilePath(const QString &path)
{
    if (m_logFile != nullptr) {
        m_logFile->flush();
        m_logFile->close();
        m_logFile->deleteLater();
        m_logFile = nullptr;
    }
    if (path.isEmpty()) {
        return;
    }
    m_logFile = new QFile(path, this);
    if (!m_logFile->open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text)) {
        const QString message = QStringLiteral("无法打开日志文件: %1（%2）")
                                    .arg(path, m_logFile->errorString());
        m_logFile->deleteLater();
        m_logFile = nullptr;
        appendLog(QStringLiteral("错误"), message);
        return;
    }
    // Replay startup lines (including database path/init result) that were
    // produced before the log file was configured.
    if (!m_logLines.isEmpty()) {
        m_logFile->write(m_logLines.join(QLatin1Char('\n')).toUtf8());
        m_logFile->write("\n");
        m_logFile->flush();
    }
}

bool MainWindow::autoConnect()
{
    onConnectRequested(m_settingsPage->brokerHost(), m_settingsPage->brokerPort(),
                       m_settingsPage->brokerClientId());
    return m_client->state() != MqttClient::ConnectionState::Disconnected;
}

void MainWindow::onConnectRequested(const QString &host, quint16 port, const QString &clientId)
{
    const QString trimmedHost = host.trimmed();
    const QString trimmedClientId = clientId.trimmed();
    if (trimmedHost.isEmpty()) {
        appendLog(QStringLiteral("错误"), QStringLiteral("Broker 地址不能为空"));
        return;
    }
    if (trimmedClientId.isEmpty()) {
        appendLog(QStringLiteral("错误"), QStringLiteral("Client ID 不能为空"));
        return;
    }
    appendLog(QStringLiteral("操作"),
              QStringLiteral("请求连接 Broker %1:%2（Client ID=%3）")
                  .arg(trimmedHost).arg(port).arg(trimmedClientId));
    m_client->connectToBroker(trimmedHost, port, trimmedClientId);
}

void MainWindow::onDisconnectClicked()
{
    appendLog(QStringLiteral("操作"), QStringLiteral("请求断开 Broker 连接"));
    m_client->disconnectFromBroker();
}

void MainWindow::onConnectionStateChanged(MqttClient::ConnectionState state,
                                          const QString &detail)
{
    if (state == MqttClient::ConnectionState::Connecting
        || state == MqttClient::ConnectionState::Reconnecting
        || state == MqttClient::ConnectionState::Disconnected) {
        m_subscribedCount = 0;
        m_settingsPage->setSubscribedCount(m_subscribedCount);
    }
    applyConnectionState(state, detail);
    appendLog(QStringLiteral("状态"),
              QStringLiteral("%1 — %2").arg(connectionLabel(state), detail));
}

void MainWindow::applyConnectionState(MqttClient::ConnectionState state, const QString &detail)
{
    m_settingsPage->setConnectionState(state, detail);
    const QString label = connectionLabel(state);
    m_topMqttLabel->setText(QStringLiteral("MQTT：%1").arg(label));
    m_topMqttDot->setStyleSheet(
        QStringLiteral("background-color:%1; border-radius:5px;").arg(connectionColor(state)));
    const bool connected = state == MqttClient::ConnectionState::Connected;
    if (m_irrigationPage != nullptr) {
        m_irrigationPage->setBrokerConnected(connected);
    }
    if (m_autoPolicy != nullptr) {
        m_autoPolicy->setBrokerConnected(connected);
    }
    if (m_alarmMonitor != nullptr) {
        m_alarmMonitor->setBrokerConnected(connected);
    }
}

void MainWindow::onSubscribed(const QString &filter, quint8 qos)
{
    ++m_subscribedCount;
    m_settingsPage->setSubscribedCount(m_subscribedCount);
    appendLog(QStringLiteral("订阅"),
              QStringLiteral("成功 filter=%1 grantedQos=%2").arg(filter).arg(qos));
}

void MainWindow::onUnsubscribed(const QString &filter)
{
    m_subscribedCount = qMax(0, m_subscribedCount - 1);
    m_settingsPage->setSubscribedCount(m_subscribedCount);
    appendLog(QStringLiteral("取消订阅"), QStringLiteral("filter=%1").arg(filter));
}

void MainWindow::onPublishStatusChanged(qint32 id, const QString &status)
{
    appendLog(QStringLiteral("发布"), QStringLiteral("id=%1 状态=%2").arg(id).arg(status));
}

void MainWindow::onMessageParsed(const MqttMessage &message)
{
    ++m_receivedCount;
    const QString payload = QString::fromUtf8(
        QJsonDocument(message.payload).toJson(QJsonDocument::Compact));
    appendLog(QStringLiteral("接收"),
              QStringLiteral("%1 device=%2 source=%3 seq=%4 timestamp=%5 payload=%6")
                  .arg(messageTypeToString(message.type), message.deviceId,
                       sourceToString(message.source))
                  .arg(message.seq)
                  .arg(message.timestamp)
                  .arg(payload));
    // The irrigation control service correlates ACK messages by command_id,
    // device_id and result. It ignores unrelated/duplicate/invalid ACKs and
    // never treats legacy or unmatched ACKs as irrigation success.
    if (m_irrigationService != nullptr) {
        m_irrigationService->handleParsedMessage(message);
    }
    // DeviceStatusManager rejects stale/duplicate seq and emits
    // staleMessageIgnored (logged as [忽略]) without changing stored state.
    const bool accepted = m_deviceManager->applyMessage(message);
    if (accepted && message.type == MqttMessageType::Alarm) {
        const QString rawLevel = message.payload.value(QStringLiteral("level"))
                                     .toString().trimmed().toLower();
        const QString content = message.payload.value(QStringLiteral("message"))
                                    .toString(QStringLiteral("（无告警内容）"));
        AlarmRecord record;
        const QDateTime now = QDateTime::currentDateTime();
        record.timestamp = now.toString(QStringLiteral("yyyy-MM-dd HH:mm:ss"));
        record.deviceId = message.deviceId;
        record.alarmType = QStringLiteral("mqtt_alarm");
        record.event = QStringLiteral("triggered");
        record.level = (rawLevel == QLatin1String("critical")
                        || rawLevel == QLatin1String("info"))
            ? rawLevel : QStringLiteral("warning");
        record.source = sourceToString(message.source);
        record.message = content.trimmed().isEmpty() ? QStringLiteral("（无告警内容）") : content;
        record.createdAt = now.toString(Qt::ISODateWithMs);
        handleAlarmRecord(record);
    }
}

void MainWindow::onMessageRejected(const QString &topic, const QByteArray &payload,
                                   const QString &error)
{
    ++m_rejectedCount;
    QString preview = QString::fromUtf8(payload.left(300));
    if (payload.size() > 300) {
        preview += QStringLiteral("…");
    }
    appendLog(QStringLiteral("拒绝"),
              QStringLiteral("topic=%1 原因=%2 payload=%3").arg(topic, error, preview));
}

void MainWindow::onErrorOccurred(const QString &error)
{
    appendLog(QStringLiteral("错误"), error);
}

void MainWindow::onStaleMessageIgnored(const QString &deviceId, qint64 seq, qint64 lastSeq)
{
    appendLog(QStringLiteral("忽略"),
              QStringLiteral("旧序号消息 device=%1 seq=%2 ≤ lastSeq=%3，未更新设备状态")
                  .arg(deviceId).arg(seq).arg(lastSeq));
}

void MainWindow::onDeviceStateChanged(const DeviceState &state, const QString &reason)
{
    QString text = QStringLiteral("%1 来源=%2 状态=%3 序号=%4 最近消息=%5 最近心跳=%6 原因=%7")
                       .arg(state.deviceId, sourceToString(state.source),
                            deviceOnlineLabel(state))
                       .arg(state.lastSeq)
                       .arg(formatUtc(state.lastMessageTimestamp))
                       .arg(state.hasHeartbeat ? formatUtc(state.lastHeartbeatTimestamp)
                                               : QStringLiteral("—"))
                       .arg(reason);
    if (reason == QLatin1String("telemetry")) {
        text += QStringLiteral(" 传感器[温度=%1 空气湿度=%2 光照=%3 土壤湿度=%4]")
                    .arg(formatTemperature(state), formatAirHumidity(state),
                         formatLight(state), formatSoilMoisture(state));
        // Only valid telemetry accepted by DeviceStatusManager reaches this
        // branch (invalid messages were rejected earlier and stale seq messages
        // never emit deviceStateChanged). Persist it before refreshing history.
        const TelemetryRecord record = telemetryRecordFromDeviceState(state);
        qint64 insertedId = -1;
        QString dbError;
        if (m_telemetryRepository != nullptr
            && m_telemetryRepository->insert(record, &insertedId, &dbError)) {
            appendLog(QStringLiteral("数据库"),
                      QStringLiteral("遥测已写入 SQLite：id=%1 device=%2 source=%3 seq=%4 timestamp=%5")
                          .arg(insertedId)
                          .arg(record.deviceId, sourceToString(record.source))
                          .arg(record.seq)
                          .arg(record.timestamp));
            if (!m_environmentPage->reloadHistory()) {
                appendLog(QStringLiteral("数据库"),
                          QStringLiteral("遥测历史刷新失败：%1")
                              .arg(m_environmentPage->historyStatusText()));
            }
        } else {
            const QString message = QStringLiteral("遥测记录写入数据库失败：%1")
                .arg(dbError.isEmpty() ? QStringLiteral("数据库尚未打开") : dbError);
            appendLog(QStringLiteral("数据库"), message);
            m_environmentPage->showDatabaseError(message);
        }
    }
    appendLog(QStringLiteral("设备"), text);
    refreshDeviceViews();
    if (m_autoPolicy != nullptr) {
        m_autoPolicy->evaluate();
    }
    if (m_alarmMonitor != nullptr) {
        m_alarmMonitor->evaluate();
    }
}

void MainWindow::handleAlarmRecord(const AlarmRecord &record)
{
    if (record.alarmType == QLatin1String("mqtt_alarm")) {
        appendLog(QStringLiteral("告警"),
                  QStringLiteral("外部 MQTT 告警 device=%1 level=%2 message=%3")
                      .arg(record.deviceId, record.level, record.message));
    }
    AlarmRecord stored = record;
    if (m_alarmRepository != nullptr) {
        QString error;
        if (m_alarmRepository->insert(&stored, &error)) {
            appendLog(QStringLiteral("数据库"),
                      QStringLiteral("告警记录已写入 SQLite：id=%1 type=%2 event=%3 device=%4 level=%5")
                          .arg(stored.id)
                          .arg(stored.alarmType, stored.event, stored.deviceId, stored.level));
        } else {
            appendLog(QStringLiteral("数据库"),
                      QStringLiteral("告警记录写入数据库失败：%1").arg(error));
        }
    }
    m_homePage->addAlarm(record.timestamp, record.deviceId, record.level, record.message);
}

void MainWindow::refreshDeviceViews()
{
    const QList<DeviceState> devices = m_deviceManager->devices();
    m_devicePage->updateDevices(devices);
    m_homePage->updateDevices(devices);
    m_environmentPage->updateLatestDevices(devices);
    m_irrigationPage->updateDevices(devices);
    refreshOnlineCount();
}

void MainWindow::refreshOnlineCount()
{
    const QList<DeviceState> devices = m_deviceManager->devices();
    int onlineCount = 0;
    for (const DeviceState &state : devices) {
        if (deviceOnlineLabel(state) == QStringLiteral("在线")) {
            ++onlineCount;
        }
    }
    m_topOnlineLabel->setText(QStringLiteral("在线设备：%1").arg(onlineCount));
}

void MainWindow::appendLog(const QString &level, const QString &text)
{
    const QString line = QStringLiteral("[%1] [%2] %3")
        .arg(QDateTime::currentDateTime().toString(QStringLiteral("HH:mm:ss.zzz")),
             level, text);
    m_logLines.append(line);
    while (m_logLines.size() > 5000) {
        m_logLines.removeFirst();
    }
    if (m_settingsPage != nullptr) {
        m_settingsPage->appendLogLine(line);
    }
    if (m_logFile != nullptr && m_logFile->isOpen()) {
        m_logFile->write(line.toUtf8());
        m_logFile->write("\n");
        m_logFile->flush();
    }
}

} // namespace PlantCare
