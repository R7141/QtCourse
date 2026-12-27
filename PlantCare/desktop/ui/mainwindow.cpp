#include "mainwindow.h"

#include "../mqtt/mqttprotocol.h"

#include <QColor>
#include <QCoreApplication>
#include <QDateTime>
#include <QFile>
#include <QFont>
#include <QFontDatabase>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QJsonDocument>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSpinBox>
#include <QTableWidget>
#include <QTableWidgetItem>
#include <QVBoxLayout>

namespace PlantCare {

namespace {

QString connectionLabel(MqttClient::ConnectionState state)
{
    switch (state) {
    case MqttClient::ConnectionState::Disconnected: return QStringLiteral("未连接");
    case MqttClient::ConnectionState::Connecting: return QStringLiteral("连接中");
    case MqttClient::ConnectionState::Connected: return QStringLiteral("已连接");
    case MqttClient::ConnectionState::Reconnecting: return QStringLiteral("连接异常，等待重连");
    case MqttClient::ConnectionState::Error: return QStringLiteral("连接错误");
    }
    return QStringLiteral("未知");
}

QString connectionColor(MqttClient::ConnectionState state)
{
    switch (state) {
    case MqttClient::ConnectionState::Disconnected: return QStringLiteral("#6b7280");
    case MqttClient::ConnectionState::Connecting: return QStringLiteral("#d97706");
    case MqttClient::ConnectionState::Connected: return QStringLiteral("#16a34a");
    case MqttClient::ConnectionState::Reconnecting: return QStringLiteral("#dc2626");
    case MqttClient::ConnectionState::Error: return QStringLiteral("#dc2626");
    }
    return QStringLiteral("#6b7280");
}

QString formatUtc(qint64 epochSec, bool dateOnlyTime = false)
{
    if (epochSec <= 0) {
        return QStringLiteral("—");
    }
    const QDateTime dt = QDateTime::fromSecsSinceEpoch(epochSec, Qt::UTC);
    return dt.toString(dateOnlyTime ? QStringLiteral("MM-dd HH:mm")
                                    : QStringLiteral("yyyy-MM-dd HH:mm:ss 'UTC'"));
}

QString onlineColor(const QString &label)
{
    if (label == QLatin1String("在线")) {
        return QStringLiteral("#15803d");
    }
    if (label == QLatin1String("超时")) {
        return QStringLiteral("#dc2626");
    }
    return QStringLiteral("#6b7280");
}

// P1-R: missing sensor data is shown as "暂无数据", never 0% and never filled
// from another sensor field (for example air_humidity must not become soil_moisture).
QString formatSensor(bool available, double value, int decimals, const QString &unit)
{
    if (!available) {
        return QStringLiteral("暂无数据");
    }
    return QStringLiteral("%1 %2").arg(QString::number(value, 'f', decimals), unit);
}

QString formatTemperature(const DeviceState &state)
{
    return formatSensor(state.hasTemperature, state.temperature, 1, QStringLiteral("℃"));
}

QString formatAirHumidity(const DeviceState &state)
{
    return formatSensor(state.hasAirHumidity, state.airHumidity, 1, QStringLiteral("%RH"));
}

QString formatLight(const DeviceState &state)
{
    return formatSensor(state.hasLight, state.light, 0, QStringLiteral("lx"));
}

QString formatSoilMoisture(const DeviceState &state)
{
    return formatSensor(state.hasSoilMoisture, state.soilMoisture, 1, QStringLiteral("%"));
}

} // namespace

MainWindow::MainWindow(QWidget *parent)
    : QWidget(parent)
{
    buildUi();

    m_client = new MqttClient(this);
    m_deviceManager = new DeviceStatusManager(30, this);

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

    // Register the P1 default subscriptions. They are kept by MqttClient and
    // (re)applied automatically after every successful connection.
    const QStringList filters = MqttProtocol::defaultSubscriptionFilters();
    for (const QString &filter : filters) {
        m_client->subscribeTopic(filter, 1);
    }

    applyConnectionState(MqttClient::ConnectionState::Disconnected, QStringLiteral("尚未连接"));
    appendLog(QStringLiteral("系统"),
              QStringLiteral("PlantCare 桌面端已启动，MQTT 基础模块就绪（Qt %1）").arg(qVersion()));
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
    resize(1240, 840);
    setMinimumSize(1120, 700);

    QVBoxLayout *root = new QVBoxLayout(this);
    root->setContentsMargins(16, 14, 16, 14);
    root->setSpacing(10);

    QLabel *title = new QLabel(QStringLiteral("PlantCare"), this);
    QFont titleFont = title->font();
    titleFont.setPointSize(22);
    titleFont.setBold(true);
    title->setFont(titleFont);
    QLabel *subtitle = new QLabel(
        QStringLiteral("智能植物养护与自动灌溉系统 · MQTT 通信基础（P1-R）"), this);
    subtitle->setStyleSheet(QStringLiteral("color:#4b5563;"));
    root->addWidget(title);
    root->addWidget(subtitle);

    // ---- Broker connection ----
    QGroupBox *connBox = new QGroupBox(QStringLiteral("Broker 连接"), this);
    QVBoxLayout *connLayout = new QVBoxLayout(connBox);
    connLayout->setSpacing(8);

    QHBoxLayout *fieldsRow = new QHBoxLayout();
    m_hostEdit = new QLineEdit(QStringLiteral("127.0.0.1"), connBox);
    m_hostEdit->setPlaceholderText(QStringLiteral("Broker 地址，例如 127.0.0.1"));
    m_hostEdit->setMinimumWidth(160);
    m_portSpin = new QSpinBox(connBox);
    m_portSpin->setRange(1, 65535);
    m_portSpin->setValue(1883);
    m_portSpin->setMinimumWidth(80);
    m_clientIdEdit = new QLineEdit(connBox);
    m_clientIdEdit->setPlaceholderText(QStringLiteral("Client ID"));
    m_clientIdEdit->setMinimumWidth(200);
    m_clientIdEdit->setText(
        QStringLiteral("plantcare-desktop-%1").arg(QCoreApplication::applicationPid()));

    fieldsRow->addWidget(new QLabel(QStringLiteral("Broker 地址"), connBox));
    fieldsRow->addWidget(m_hostEdit, 2);
    fieldsRow->addSpacing(8);
    fieldsRow->addWidget(new QLabel(QStringLiteral("端口"), connBox));
    fieldsRow->addWidget(m_portSpin);
    fieldsRow->addSpacing(8);
    fieldsRow->addWidget(new QLabel(QStringLiteral("Client ID"), connBox));
    fieldsRow->addWidget(m_clientIdEdit, 3);
    connLayout->addLayout(fieldsRow);

    QHBoxLayout *actionRow = new QHBoxLayout();
    m_connectButton = new QPushButton(QStringLiteral("连接"), connBox);
    m_disconnectButton = new QPushButton(QStringLiteral("断开"), connBox);
    m_connectButton->setDefault(true);
    m_disconnectButton->setEnabled(false);
    m_statusDot = new QLabel(connBox);
    m_statusDot->setFixedSize(12, 12);
    m_statusLabel = new QLabel(QStringLiteral("状态：未连接"), connBox);
    QFont statusFont = m_statusLabel->font();
    statusFont.setBold(true);
    m_statusLabel->setFont(statusFont);
    m_statusDetailLabel = new QLabel(QStringLiteral("—"), connBox);
    m_statusDetailLabel->setStyleSheet(QStringLiteral("color:#4b5563;"));
    m_statusDetailLabel->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    m_subscriptionLabel = new QLabel(connBox);
    m_subscriptionLabel->setStyleSheet(QStringLiteral("color:#374151;"));

    actionRow->addWidget(m_connectButton);
    actionRow->addWidget(m_disconnectButton);
    actionRow->addSpacing(12);
    actionRow->addWidget(m_statusDot);
    actionRow->addWidget(m_statusLabel);
    actionRow->addSpacing(6);
    actionRow->addWidget(m_statusDetailLabel, 1);
    actionRow->addWidget(m_subscriptionLabel);
    connLayout->addLayout(actionRow);
    root->addWidget(connBox);

    // ---- Device status and latest telemetry ----
    QGroupBox *deviceBox = new QGroupBox(
        QStringLiteral("设备基础状态与最新遥测（按 device_id）"), this);
    QVBoxLayout *deviceLayout = new QVBoxLayout(deviceBox);
    m_deviceTable = new QTableWidget(0, 10, deviceBox);
    m_deviceTable->setHorizontalHeaderLabels(QStringList()
        << QStringLiteral("设备 ID") << QStringLiteral("来源")
        << QStringLiteral("在线状态") << QStringLiteral("温度")
        << QStringLiteral("空气湿度") << QStringLiteral("光照")
        << QStringLiteral("土壤湿度") << QStringLiteral("序号")
        << QStringLiteral("最近消息") << QStringLiteral("最近类型"));
    m_deviceTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_deviceTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_deviceTable->setSelectionMode(QAbstractItemView::SingleSelection);
    m_deviceTable->verticalHeader()->setVisible(false);
    // Ten columns: a slightly smaller font + equal-width stretch avoids both
    // truncation and a horizontal scrollbar at 100%/125% Windows scaling.
    QFont tableFont = m_deviceTable->font();
    tableFont.setPixelSize(13);
    m_deviceTable->setFont(tableFont);
    m_deviceTable->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    m_deviceTable->setAlternatingRowColors(true);
    m_deviceTable->setMinimumHeight(150);
    deviceLayout->addWidget(m_deviceTable);

    QLabel *sensorNote = new QLabel(
        QStringLiteral("说明：SHT30 实测环境温度与空气湿度（air_humidity），BH1750 实测环境光照（light）；"
                       "当前无真实土壤湿度传感器，土壤湿度（soil_moisture）仅来自独立模拟数据（source=simulation）。"
                       "缺失字段显示「暂无数据」，不以 0% 或空气湿度替代。"),
        deviceBox);
    sensorNote->setWordWrap(true);
    sensorNote->setStyleSheet(QStringLiteral("color:#4b5563;"));
    deviceLayout->addWidget(sensorNote);
    root->addWidget(deviceBox);

    // ---- Log ----
    QGroupBox *logBox = new QGroupBox(QStringLiteral("消息日志"), this);
    QVBoxLayout *logLayout = new QVBoxLayout(logBox);
    m_logView = new QPlainTextEdit(logBox);
    m_logView->setReadOnly(true);
    m_logView->setMaximumBlockCount(3000);
    m_logView->setPlaceholderText(QStringLiteral("MQTT 连接状态与消息日志将显示在这里…"));
    QFont mono = QFontDatabase::systemFont(QFontDatabase::FixedFont);
    mono.setPointSize(9);
    m_logView->setFont(mono);
    m_logView->setStyleSheet(QStringLiteral("QPlainTextEdit { background:#0f172a; color:#e2e8f0; }"));
    logLayout->addWidget(m_logView);
    root->addWidget(logBox, 1);

    connect(m_connectButton, &QPushButton::clicked, this, &MainWindow::onConnectClicked);
    connect(m_disconnectButton, &QPushButton::clicked, this, &MainWindow::onDisconnectClicked);
    connect(m_hostEdit, &QLineEdit::returnPressed, this, &MainWindow::onConnectClicked);
    connect(m_clientIdEdit, &QLineEdit::returnPressed, this, &MainWindow::onConnectClicked);
}

void MainWindow::setBrokerDefaults(const QString &host, quint16 port, const QString &clientId)
{
    m_hostEdit->setText(host);
    m_portSpin->setValue(static_cast<int>(port));
    m_clientIdEdit->setText(clientId);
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
}

bool MainWindow::autoConnect()
{
    onConnectClicked();
    return m_client->state() != MqttClient::ConnectionState::Disconnected;
}

void MainWindow::onConnectClicked()
{
    const QString host = m_hostEdit->text().trimmed();
    const QString clientId = m_clientIdEdit->text().trimmed();
    if (host.isEmpty()) {
        appendLog(QStringLiteral("错误"), QStringLiteral("Broker 地址不能为空"));
        return;
    }
    if (clientId.isEmpty()) {
        appendLog(QStringLiteral("错误"), QStringLiteral("Client ID 不能为空"));
        return;
    }
    const quint16 port = static_cast<quint16>(m_portSpin->value());
    appendLog(QStringLiteral("操作"),
              QStringLiteral("请求连接 Broker %1:%2（Client ID=%3）").arg(host).arg(port).arg(clientId));
    m_client->connectToBroker(host, port, clientId);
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
    }
    applyConnectionState(state, detail);
    appendLog(QStringLiteral("状态"),
              QStringLiteral("%1 — %2").arg(connectionLabel(state), detail));
}

void MainWindow::applyConnectionState(MqttClient::ConnectionState state, const QString &detail)
{
    const QString label = connectionLabel(state);
    m_statusLabel->setText(QStringLiteral("状态：%1").arg(label));
    m_statusDetailLabel->setText(detail);
    m_statusDot->setStyleSheet(
        QStringLiteral("background-color:%1; border-radius:6px;").arg(connectionColor(state)));

    const bool editable = (state == MqttClient::ConnectionState::Disconnected);
    m_hostEdit->setEnabled(editable);
    m_portSpin->setEnabled(editable);
    m_clientIdEdit->setEnabled(editable);
    m_connectButton->setEnabled(editable);
    m_disconnectButton->setEnabled(state == MqttClient::ConnectionState::Connecting
                                   || state == MqttClient::ConnectionState::Connected
                                   || state == MqttClient::ConnectionState::Reconnecting);
    updateSubscriptionLabel();
}

void MainWindow::updateSubscriptionLabel()
{
    const int total = MqttProtocol::defaultSubscriptionFilters().size();
    m_subscriptionLabel->setText(
        QStringLiteral("已确认订阅 %1/%2").arg(m_subscribedCount).arg(total));
}

void MainWindow::onSubscribed(const QString &filter, quint8 qos)
{
    ++m_subscribedCount;
    updateSubscriptionLabel();
    appendLog(QStringLiteral("订阅"),
              QStringLiteral("成功 filter=%1 grantedQos=%2").arg(filter).arg(qos));
}

void MainWindow::onUnsubscribed(const QString &filter)
{
    m_subscribedCount = qMax(0, m_subscribedCount - 1);
    updateSubscriptionLabel();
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
    // DeviceStatusManager rejects stale/duplicate seq and emits
    // staleMessageIgnored (logged as [忽略]) without changing stored state.
    m_deviceManager->applyMessage(message);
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
    }
    appendLog(QStringLiteral("设备"), text);
    refreshDeviceTable();
}

void MainWindow::refreshDeviceTable()
{
    const QList<DeviceState> devices = m_deviceManager->devices();
    m_deviceTable->setRowCount(devices.size());
    for (int row = 0; row < devices.size(); ++row) {
        const DeviceState &state = devices.at(row);
        const QString online = deviceOnlineLabel(state);
        const QStringList cells = {
            state.deviceId,                    // 0
            sourceToString(state.source),      // 1
            online,                            // 2
            formatTemperature(state),          // 3
            formatAirHumidity(state),          // 4
            formatLight(state),                // 5
            formatSoilMoisture(state),         // 6
            QString::number(state.lastSeq),    // 7
            formatUtc(state.lastMessageTimestamp, true), // 8 (UTC, compact)
            state.lastMsgType                  // 9
        };
        for (int col = 0; col < cells.size(); ++col) {
            QTableWidgetItem *item = new QTableWidgetItem(cells.at(col));
            item->setTextAlignment(Qt::AlignCenter);
            if (col == 0) {
                item->setTextAlignment(Qt::AlignLeft | Qt::AlignVCenter);
            } else if (col == 1) {
                item->setForeground(QColor(state.source == MqttSource::Hardware
                                               ? QStringLiteral("#1d4ed8")
                                               : QStringLiteral("#7c3aed")));
            } else if (col == 2) {
                item->setForeground(QColor(onlineColor(online)));
            } else if (col == 6) {
                // Soil moisture is an independent field; missing data is grey
                // "暂无数据", never 0% and never derived from air humidity.
                item->setForeground(QColor(state.hasSoilMoisture
                                               ? QStringLiteral("#7c3aed")
                                               : QStringLiteral("#6b7280")));
            }
            if (col == 3) {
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

void MainWindow::appendLog(const QString &level, const QString &text)
{
    const QString line = QStringLiteral("[%1] [%2] %3")
        .arg(QDateTime::currentDateTime().toString(QStringLiteral("HH:mm:ss.zzz")),
             level, text);
    m_logView->appendPlainText(line);
    if (m_logFile != nullptr && m_logFile->isOpen()) {
        m_logFile->write(line.toUtf8());
        m_logFile->write("\n");
        m_logFile->flush();
    }
}

} // namespace PlantCare
