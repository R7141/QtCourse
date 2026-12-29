#include "uiscale.h"
#include "settingspage.h"

#include "displayutils.h"
#include "../database/thresholdrepository.h"
#include "../mqtt/mqttprotocol.h"

#include <QCoreApplication>
#include <QDoubleSpinBox>
#include <QFont>
#include <QFontDatabase>
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSpinBox>
#include <QVBoxLayout>

namespace PlantCare {

namespace {

QString thresholdStatusColor(bool error)
{
    return error ? QStringLiteral("color:#b91c1c;") : QStringLiteral("color:#1f7a3f;");
}

} // namespace

SettingsPage::SettingsPage(ThresholdRepository *repository, QWidget *parent)
    : QWidget(parent)
    , m_repository(repository)
    , m_thresholds(CareThresholds::defaults())
{
    setObjectName(QStringLiteral("settingsPage"));
    QVBoxLayout *root = new QVBoxLayout(this);
    root->setContentsMargins(UiScale::px(24), UiScale::px(20), UiScale::px(24), UiScale::px(20));
    root->setSpacing(UiScale::px(12));

    QLabel *title = new QLabel(QStringLiteral("系统设置"), this);
    title->setObjectName(QStringLiteral("pageTitle"));
    QLabel *subtitle = new QLabel(
        QStringLiteral("基础养护阈值配置与 MQTT 配置展示。点击“保存阈值”并通过校验后写入本地 SQLite 数据库，重启后自动加载。"),
        this);
    subtitle->setObjectName(QStringLiteral("pageSubtitle"));
    subtitle->setWordWrap(true);
    root->addWidget(title);
    root->addWidget(subtitle);

    // ---- Threshold configuration ----
    QFrame *thresholdCard = new QFrame(this);
    thresholdCard->setObjectName(QStringLiteral("card"));
    QVBoxLayout *thresholdLayout = new QVBoxLayout(thresholdCard);
    thresholdLayout->setContentsMargins(UiScale::px(16), UiScale::px(12), UiScale::px(16), UiScale::px(12));
    thresholdLayout->setSpacing(UiScale::px(8));

    QHBoxLayout *thresholdHeader = new QHBoxLayout();
    QLabel *thresholdTitle = new QLabel(QStringLiteral("基础养护阈值"), thresholdCard);
    thresholdTitle->setObjectName(QStringLiteral("sectionTitle"));
    thresholdHeader->addWidget(thresholdTitle);
    thresholdHeader->addStretch();
    thresholdLayout->addLayout(thresholdHeader);

    QGridLayout *thresholdGrid = new QGridLayout();
    thresholdGrid->setHorizontalSpacing(8);
    thresholdGrid->setVerticalSpacing(7);
    const QStringList metricNames = QStringList()
        << QStringLiteral("温度") << QStringLiteral("空气湿度")
        << QStringLiteral("土壤湿度") << QStringLiteral("光照");
    for (int row = 0; row < metricNames.size(); ++row) {
        QLabel *metricLabel = new QLabel(metricNames.at(row), thresholdCard);
        metricLabel->setMinimumWidth(UiScale::px(70));
        thresholdGrid->addWidget(metricLabel, row, 0);
        QLabel *minLabel = new QLabel(QStringLiteral("下限"), thresholdCard);
        minLabel->setObjectName(QStringLiteral("mutedLabel"));
        thresholdGrid->addWidget(minLabel, row, 1);

        QDoubleSpinBox *minSpin = nullptr;
        QDoubleSpinBox *maxSpin = nullptr;
        if (row == 0) {
            minSpin = createThresholdSpin(QStringLiteral("thresholdTempMin"), -40.0, 125.0, 1.0,
                                          QStringLiteral(" ℃"));
            maxSpin = createThresholdSpin(QStringLiteral("thresholdTempMax"), -40.0, 125.0, 1.0,
                                          QStringLiteral(" ℃"));
            m_tempMinSpin = minSpin;
            m_tempMaxSpin = maxSpin;
        } else if (row == 1) {
            minSpin = createThresholdSpin(QStringLiteral("thresholdAirMin"), 0.0, 100.0, 1.0,
                                          QStringLiteral(" %RH"));
            maxSpin = createThresholdSpin(QStringLiteral("thresholdAirMax"), 0.0, 100.0, 1.0,
                                          QStringLiteral(" %RH"));
            m_airMinSpin = minSpin;
            m_airMaxSpin = maxSpin;
        } else if (row == 2) {
            minSpin = createThresholdSpin(QStringLiteral("thresholdSoilMin"), 0.0, 100.0, 1.0,
                                          QStringLiteral(" %"));
            maxSpin = createThresholdSpin(QStringLiteral("thresholdSoilMax"), 0.0, 100.0, 1.0,
                                          QStringLiteral(" %"));
            m_soilMinSpin = minSpin;
            m_soilMaxSpin = maxSpin;
        } else {
            minSpin = createThresholdSpin(QStringLiteral("thresholdLightMin"), 0.0, 65535.0, 0.0,
                                          QStringLiteral(" lx"));
            maxSpin = createThresholdSpin(QStringLiteral("thresholdLightMax"), 0.0, 65535.0, 0.0,
                                          QStringLiteral(" lx"));
            m_lightMinSpin = minSpin;
            m_lightMaxSpin = maxSpin;
        }
        minSpin->setParent(thresholdCard);
        maxSpin->setParent(thresholdCard);
        thresholdGrid->addWidget(minSpin, row, 2);
        QLabel *separator = new QLabel(QStringLiteral("至"), thresholdCard);
        separator->setAlignment(Qt::AlignCenter);
        thresholdGrid->addWidget(separator, row, 3);
        thresholdGrid->addWidget(maxSpin, row, 4);
        thresholdGrid->setColumnStretch(2, 1);
        thresholdGrid->setColumnStretch(4, 1);
    }
    thresholdLayout->addLayout(thresholdGrid);

    QHBoxLayout *thresholdActions = new QHBoxLayout();
    QPushButton *resetButton = new QPushButton(QStringLiteral("恢复默认"), thresholdCard);
    resetButton->setObjectName(QStringLiteral("resetThresholdsButton"));
    resetButton->setCursor(Qt::PointingHandCursor);
    QPushButton *saveButton = new QPushButton(QStringLiteral("保存阈值"), thresholdCard);
    saveButton->setObjectName(QStringLiteral("saveThresholdsButton"));
    saveButton->setProperty("primary", true);
    saveButton->setCursor(Qt::PointingHandCursor);
    m_thresholdStatusLabel = new QLabel(
        QStringLiteral("当前为默认阈值（尚未保存修改）"), thresholdCard);
    m_thresholdStatusLabel->setObjectName(QStringLiteral("thresholdStatusLabel"));
    m_thresholdStatusLabel->setWordWrap(true);
    m_thresholdStatusLabel->setStyleSheet(thresholdStatusColor(false));
    thresholdActions->addWidget(resetButton);
    thresholdActions->addWidget(saveButton);
    thresholdActions->addSpacing(UiScale::px(8));
    thresholdActions->addWidget(m_thresholdStatusLabel, 1);
    thresholdLayout->addLayout(thresholdActions);
    root->addWidget(thresholdCard);

    // ---- MQTT configuration ----
    QFrame *mqttCard = new QFrame(this);
    mqttCard->setObjectName(QStringLiteral("card"));
    QVBoxLayout *mqttLayout = new QVBoxLayout(mqttCard);
    mqttLayout->setContentsMargins(UiScale::px(16), UiScale::px(12), UiScale::px(16), UiScale::px(12));
    mqttLayout->setSpacing(UiScale::px(8));

    QLabel *mqttTitle = new QLabel(QStringLiteral("MQTT 配置与消息日志"), mqttCard);
    mqttTitle->setObjectName(QStringLiteral("sectionTitle"));
    mqttLayout->addWidget(mqttTitle);

    QHBoxLayout *fieldsRow = new QHBoxLayout();
    fieldsRow->setSpacing(UiScale::px(8));
    m_hostEdit = new QLineEdit(QStringLiteral("127.0.0.1"), mqttCard);
    m_hostEdit->setObjectName(QStringLiteral("mqttHostEdit"));
    m_hostEdit->setPlaceholderText(QStringLiteral("Broker 地址，例如 127.0.0.1"));
    m_hostEdit->setMinimumWidth(UiScale::px(140));
    m_portSpin = new QSpinBox(mqttCard);
    m_portSpin->setObjectName(QStringLiteral("mqttPortSpin"));
    m_portSpin->setRange(1, 65535);
    m_portSpin->setValue(1883);
    m_portSpin->setMinimumWidth(UiScale::px(80));
    m_clientIdEdit = new QLineEdit(mqttCard);
    m_clientIdEdit->setObjectName(QStringLiteral("mqttClientIdEdit"));
    m_clientIdEdit->setPlaceholderText(QStringLiteral("Client ID"));
    m_clientIdEdit->setMinimumWidth(UiScale::px(180));
    m_clientIdEdit->setText(
        QStringLiteral("plantcare-desktop-%1").arg(QCoreApplication::applicationPid()));
    fieldsRow->addWidget(new QLabel(QStringLiteral("Broker 地址"), mqttCard));
    fieldsRow->addWidget(m_hostEdit, 2);
    fieldsRow->addWidget(new QLabel(QStringLiteral("端口"), mqttCard));
    fieldsRow->addWidget(m_portSpin);
    fieldsRow->addWidget(new QLabel(QStringLiteral("Client ID"), mqttCard));
    fieldsRow->addWidget(m_clientIdEdit, 3);
    mqttLayout->addLayout(fieldsRow);

    QHBoxLayout *actionRow = new QHBoxLayout();
    actionRow->setSpacing(UiScale::px(8));
    m_connectButton = new QPushButton(QStringLiteral("连接"), mqttCard);
    m_connectButton->setObjectName(QStringLiteral("mqttConnectButton"));
    m_connectButton->setProperty("primary", true);
    m_connectButton->setCursor(Qt::PointingHandCursor);
    m_disconnectButton = new QPushButton(QStringLiteral("断开"), mqttCard);
    m_disconnectButton->setObjectName(QStringLiteral("mqttDisconnectButton"));
    m_disconnectButton->setCursor(Qt::PointingHandCursor);
    m_disconnectButton->setEnabled(false);
    m_statusDot = new QLabel(mqttCard);
    m_statusDot->setObjectName(QStringLiteral("mqttStatusDot"));
    m_statusDot->setFixedSize(UiScale::px(12), UiScale::px(12));
    m_statusLabel = new QLabel(QStringLiteral("MQTT 状态：未连接"), mqttCard);
    m_statusLabel->setObjectName(QStringLiteral("mqttStatusLabel"));
    QFont statusFont = m_statusLabel->font();
    statusFont.setBold(true);
    m_statusLabel->setFont(statusFont);
    m_statusDetailLabel = new QLabel(QStringLiteral("—"), mqttCard);
    m_statusDetailLabel->setObjectName(QStringLiteral("mqttStatusDetail"));
    m_statusDetailLabel->setStyleSheet(QStringLiteral("color:#4b5563;"));
    m_statusDetailLabel->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    m_subscriptionLabel = new QLabel(mqttCard);
    m_subscriptionLabel->setObjectName(QStringLiteral("mqttSubscriptionLabel"));
    m_subscriptionLabel->setStyleSheet(QStringLiteral("color:#374151;"));
    actionRow->addWidget(m_connectButton);
    actionRow->addWidget(m_disconnectButton);
    actionRow->addSpacing(UiScale::px(6));
    actionRow->addWidget(m_statusDot);
    actionRow->addWidget(m_statusLabel);
    actionRow->addSpacing(UiScale::px(4));
    actionRow->addWidget(m_statusDetailLabel, 1);
    actionRow->addWidget(m_subscriptionLabel);
    mqttLayout->addLayout(actionRow);

    m_logView = new QPlainTextEdit(mqttCard);
    m_logView->setObjectName(QStringLiteral("mqttLogView"));
    m_logView->setReadOnly(true);
    m_logView->setMaximumBlockCount(3000);
    m_logView->setPlaceholderText(QStringLiteral("MQTT 连接状态与消息日志将显示在这里…"));
    QFont mono = QFontDatabase::systemFont(QFontDatabase::FixedFont);
    mono.setPointSizeF(9.0 * UiScale::factor());
    m_logView->setFont(mono);
    m_logView->setStyleSheet(
        QStringLiteral("QPlainTextEdit { background:#0f2a1b; color:#e6f4ea; border:1px solid #cfe5d5; }"));
    m_logView->setMinimumHeight(UiScale::px(120));
    mqttLayout->addWidget(m_logView, 1);
    root->addWidget(mqttCard, 1);

    updateThresholdsUi();
    updateSubscriptionLabel();

    connect(m_connectButton, &QPushButton::clicked,
            this, &SettingsPage::onConnectButtonClicked);
    connect(m_disconnectButton, &QPushButton::clicked,
            this, &SettingsPage::onDisconnectButtonClicked);
    connect(saveButton, &QPushButton::clicked, this, &SettingsPage::onSaveThresholds);
    connect(resetButton, &QPushButton::clicked, this, &SettingsPage::onResetThresholds);
}

QDoubleSpinBox *SettingsPage::createThresholdSpin(const QString &objectName, double minimum,
                                                  double maximum, double decimals,
                                                  const QString &suffix)
{
    QDoubleSpinBox *spin = new QDoubleSpinBox(this);
    spin->setObjectName(objectName);
    spin->setDecimals(static_cast<int>(decimals));
    spin->setRange(minimum, maximum);
    spin->setSingleStep(decimals > 0.0 ? 0.5 : 100.0);
    spin->setSuffix(suffix);
    spin->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    return spin;
}

void SettingsPage::setBrokerDefaults(const QString &host, quint16 port, const QString &clientId)
{
    m_hostEdit->setText(host);
    m_portSpin->setValue(static_cast<int>(port));
    m_clientIdEdit->setText(clientId);
}

QString SettingsPage::brokerHost() const
{
    return m_hostEdit->text().trimmed();
}

quint16 SettingsPage::brokerPort() const
{
    return static_cast<quint16>(m_portSpin->value());
}

QString SettingsPage::brokerClientId() const
{
    return m_clientIdEdit->text().trimmed();
}

void SettingsPage::setConnectionState(MqttClient::ConnectionState state, const QString &detail)
{
    using namespace DisplayUtils;
    m_statusLabel->setText(QStringLiteral("MQTT 状态：%1").arg(connectionLabel(state)));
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
}

void SettingsPage::setSubscribedCount(int count)
{
    m_subscribedCount = count;
    updateSubscriptionLabel();
}

void SettingsPage::updateSubscriptionLabel()
{
    const int total = MqttProtocol::defaultSubscriptionFilters().size();
    m_subscriptionLabel->setText(
        QStringLiteral("已确认订阅 %1/%2").arg(m_subscribedCount).arg(total));
}

void SettingsPage::appendLogLine(const QString &line)
{
    m_logView->appendPlainText(line);
}

void SettingsPage::onConnectButtonClicked()
{
    const QString host = brokerHost();
    const QString clientId = brokerClientId();
    if (host.isEmpty()) {
        emit inputError(QStringLiteral("Broker 地址不能为空"));
        return;
    }
    if (clientId.isEmpty()) {
        emit inputError(QStringLiteral("Client ID 不能为空"));
        return;
    }
    emit connectRequested(host, brokerPort(), clientId);
}

void SettingsPage::onDisconnectButtonClicked()
{
    emit disconnectRequested();
}

bool SettingsPage::loadThresholds(QString *error, bool *initializedDefaults)
{
    if (initializedDefaults != nullptr) {
        *initializedDefaults = false;
    }
    if (m_repository == nullptr) {
        m_thresholds = CareThresholds::defaults();
        updateThresholdsUi();
        m_databaseStatusMessage = QStringLiteral("未配置数据库，当前为默认阈值");
        m_thresholdStatusLabel->setStyleSheet(thresholdStatusColor(false));
        m_thresholdStatusLabel->setText(m_databaseStatusMessage);
        if (error != nullptr) {
            error->clear();
        }
        return true;
    }

    CareThresholds loaded;
    bool initialized = false;
    QString repositoryError;
    if (!m_repository->loadOrInitializeDefaults(CareThresholds::defaults(), &loaded,
                                                &initialized, &repositoryError)) {
        if (error != nullptr) {
            *error = repositoryError;
        }
        m_databaseStatusMessage = QStringLiteral("养护阈值加载失败：%1").arg(repositoryError);
        m_thresholdStatusLabel->setStyleSheet(thresholdStatusColor(true));
        m_thresholdStatusLabel->setText(
            QStringLiteral("数据库读取失败，当前保留原有配置：%1").arg(repositoryError));
        emit databaseError(m_databaseStatusMessage);
        return false;
    }

    m_thresholds = loaded;
    updateThresholdsUi();
    if (initializedDefaults != nullptr) {
        *initializedDefaults = initialized;
    }
    m_databaseStatusMessage = initialized
        ? QStringLiteral("首次启动：已写入并加载默认养护阈值")
        : QStringLiteral("已从本地数据库加载已保存的养护阈值");
    m_thresholdStatusLabel->setStyleSheet(thresholdStatusColor(false));
    m_thresholdStatusLabel->setText(m_databaseStatusMessage);
    if (error != nullptr) {
        error->clear();
    }
    return true;
}

void SettingsPage::onSaveThresholds()
{
    const CareThresholds candidate = readThresholdsFromUi();
    const QString error = validateThresholds(candidate);
    if (!error.isEmpty()) {
        m_thresholdStatusLabel->setStyleSheet(thresholdStatusColor(true));
        m_thresholdStatusLabel->setText(QStringLiteral("保存失败：%1").arg(error));
        return;
    }

    if (m_repository != nullptr) {
        QString repositoryError;
        if (!m_repository->save(candidate, &repositoryError)) {
            // Keep m_thresholds and every persisted value unchanged. The user's
            // editors may be corrected and saved again later.
            m_thresholdStatusLabel->setStyleSheet(thresholdStatusColor(true));
            m_thresholdStatusLabel->setText(
                QStringLiteral("保存失败：%1").arg(repositoryError));
            emit databaseError(QStringLiteral("保存养护阈值失败：%1").arg(repositoryError));
            return;
        }
    }

    m_thresholds = candidate;
    m_databaseStatusMessage = m_repository != nullptr
        ? QStringLiteral("阈值已保存到本地数据库")
        : QStringLiteral("阈值已保存（当前为内存模式）");
    m_thresholdStatusLabel->setStyleSheet(thresholdStatusColor(false));
    m_thresholdStatusLabel->setText(
        QStringLiteral("%1；自动灌溉仅可依据 soil_moisture").arg(m_databaseStatusMessage));
    emit thresholdsSaved(m_thresholds);
}

void SettingsPage::onResetThresholds()
{
    // Only refill the editors; the saved thresholds in m_thresholds and the
    // database change when the user explicitly clicks "保存阈值".
    applyThresholdsToUi(CareThresholds::defaults());
    m_thresholdStatusLabel->setStyleSheet(thresholdStatusColor(false));
    m_thresholdStatusLabel->setText(
        QStringLiteral("已填入默认阈值，点击“保存阈值”后生效并写入本地数据库"));
}

CareThresholds SettingsPage::readThresholdsFromUi() const
{
    CareThresholds thresholds;
    thresholds.tempMin = m_tempMinSpin->value();
    thresholds.tempMax = m_tempMaxSpin->value();
    thresholds.airHumidityMin = m_airMinSpin->value();
    thresholds.airHumidityMax = m_airMaxSpin->value();
    thresholds.soilMoistureMin = m_soilMinSpin->value();
    thresholds.soilMoistureMax = m_soilMaxSpin->value();
    thresholds.lightMin = m_lightMinSpin->value();
    thresholds.lightMax = m_lightMaxSpin->value();
    return thresholds;
}

void SettingsPage::setThresholds(const CareThresholds &thresholds)
{
    m_thresholds = thresholds;
    updateThresholdsUi();
}

void SettingsPage::applyThresholdsToUi(const CareThresholds &thresholds)
{
    m_tempMinSpin->setValue(thresholds.tempMin);
    m_tempMaxSpin->setValue(thresholds.tempMax);
    m_airMinSpin->setValue(thresholds.airHumidityMin);
    m_airMaxSpin->setValue(thresholds.airHumidityMax);
    m_soilMinSpin->setValue(thresholds.soilMoistureMin);
    m_soilMaxSpin->setValue(thresholds.soilMoistureMax);
    m_lightMinSpin->setValue(thresholds.lightMin);
    m_lightMaxSpin->setValue(thresholds.lightMax);
}

void SettingsPage::updateThresholdsUi()
{
    applyThresholdsToUi(m_thresholds);
}

} // namespace PlantCare
