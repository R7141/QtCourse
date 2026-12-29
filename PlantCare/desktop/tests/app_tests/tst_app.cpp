#include <QtTest>

#include "../../database/alarmrepository.h"
#include "../../database/databasemanager.h"
#include "../../database/irrigationrepository.h"
#include "../../database/plantrepository.h"
#include "../../database/telemetryrepository.h"
#include "../../database/thresholdrepository.h"
#include "../../models/alarmrecord.h"
#include "../../models/devicestatusmanager.h"
#include "../../models/irrigationrecord.h"
#include "../../models/plantprofile.h"
#include "../../models/plantprofilemodel.h"
#include "../../models/telemetryrecord.h"
#include "../../models/thresholdconfig.h"
#include "../../mqtt/mqttclient.h"
#include "../../mqtt/mqttmessage.h"
#include "../../mqtt/mqttprotocol.h"
#include "../../services/autoirrigationpolicy.h"
#include "../../services/irrigationcontrolservice.h"
#include "../../services/watershortagealarmmonitor.h"
#include "../../services/irrigationpublisher.h"
#include "../../ui/environmentpage.h"
#include "../../ui/homepage.h"
#include "../../ui/irrigationpage.h"
#include "../../ui/mainwindow.h"
#include "../../ui/planteditordialog.h"
#include "../../ui/plantpage.h"
#include "../../ui/settingspage.h"
#include "../../ui/uiscale.h"

#include <QAbstractButton>
#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QDateTime>
#include <QDateTimeEdit>
#include <QDialogButtonBox>
#include <QDir>
#include <QDoubleSpinBox>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QRegularExpression>
#include <QSignalSpy>
#include <QSpinBox>
#include <QStackedWidget>
#include <QTableView>
#include <QTableWidget>
#include <QTemporaryDir>
#include <QTimer>

#include <cmath>
#include <limits>

using namespace PlantCare;

namespace {

PlantProfile validPlant(const QString &name = QStringLiteral("龟背竹"))
{
    PlantProfile profile;
    profile.name = name;
    profile.type = QStringLiteral("观叶植物");
    profile.tempMin = 18.0;
    profile.tempMax = 28.0;
    profile.airHumidityMin = 40.0;
    profile.airHumidityMax = 70.0;
    profile.soilMoistureMin = 30.0;
    profile.soilMoistureMax = 60.0;
    profile.lightRequirement = QStringLiteral("明亮散射光");
    profile.notes = QStringLiteral("散射光，见干见湿");
    return profile;
}

TelemetryRecord makeSimTelemetryRecord(const QString &deviceId, qint64 seq, qint64 timestamp,
                                       double temperature = 25.0, double soil = 32.5)
{
    TelemetryRecord record;
    record.deviceId = deviceId;
    record.source = MqttSource::Simulation;
    record.timestamp = timestamp;
    record.seq = seq;
    record.hasTemperature = true;
    record.temperature = temperature;
    record.hasAirHumidity = true;
    record.airHumidity = 60.0;
    record.hasLight = true;
    record.light = 500.0;
    record.hasSoilMoisture = true;
    record.soilMoisture = soil;
    return record;
}

TelemetryRecord makeHardwareTelemetryRecord(const QString &deviceId, qint64 seq, qint64 timestamp,
                                            double temperature = 26.5)
{
    TelemetryRecord record;
    record.deviceId = deviceId;
    record.source = MqttSource::Hardware;
    record.timestamp = timestamp;
    record.seq = seq;
    record.hasTemperature = true;
    record.temperature = temperature;
    record.hasAirHumidity = true;
    record.airHumidity = 65.2;
    record.hasLight = true;
    record.light = 720.0;
    record.hasSoilMoisture = false; // hardware has no soil moisture sensor -> SQL NULL
    return record;
}

MqttMessage makeTelemetry(const QString &deviceId, MqttSource source, qint64 seq,
                          qint64 timestamp, const QJsonObject &payload)
{
    MqttMessage message;
    message.deviceId = deviceId;
    message.type = MqttMessageType::Telemetry;
    message.source = source;
    message.seq = seq;
    message.timestamp = timestamp;
    message.payload = payload;
    return message;
}

MqttMessage makeStatus(const QString &deviceId, MqttSource source, qint64 seq,
                       qint64 timestamp, bool online)
{
    MqttMessage message;
    message.deviceId = deviceId;
    message.type = MqttMessageType::Status;
    message.source = source;
    message.seq = seq;
    message.timestamp = timestamp;
    QJsonObject payload;
    payload.insert(QStringLiteral("online"), online);
    message.payload = payload;
    return message;
}

MqttMessage makeHeartbeat(const QString &deviceId, MqttSource source, qint64 seq,
                          qint64 timestamp)
{
    MqttMessage message;
    message.deviceId = deviceId;
    message.type = MqttMessageType::Heartbeat;
    message.source = source;
    message.seq = seq;
    message.timestamp = timestamp;
    QJsonObject payload;
    payload.insert(QStringLiteral("uptime_s"), 120);
    message.payload = payload;
    return message;
}

QString cellText(QTableWidget *table, int row, int column)
{
    if (table == nullptr || table->item(row, column) == nullptr) {
        return QString();
    }
    return table->item(row, column)->text();
}

QString labelText(QWidget *root, const QString &objectName)
{
    QLabel *label = root != nullptr ? root->findChild<QLabel *>(objectName) : nullptr;
    return label != nullptr ? label->text() : QString();
}

bool fillPlantEditor(PlantEditorDialog *dialog, const PlantProfile &profile)
{
    QLineEdit *name = dialog->findChild<QLineEdit *>(QStringLiteral("plantNameEdit"));
    QComboBox *type = dialog->findChild<QComboBox *>(QStringLiteral("plantTypeCombo"));
    QDoubleSpinBox *tempMin = dialog->findChild<QDoubleSpinBox *>(QStringLiteral("plantTempMinSpin"));
    QDoubleSpinBox *tempMax = dialog->findChild<QDoubleSpinBox *>(QStringLiteral("plantTempMaxSpin"));
    QDoubleSpinBox *airMin = dialog->findChild<QDoubleSpinBox *>(QStringLiteral("plantAirMinSpin"));
    QDoubleSpinBox *airMax = dialog->findChild<QDoubleSpinBox *>(QStringLiteral("plantAirMaxSpin"));
    QDoubleSpinBox *soilMin = dialog->findChild<QDoubleSpinBox *>(QStringLiteral("plantSoilMinSpin"));
    QDoubleSpinBox *soilMax = dialog->findChild<QDoubleSpinBox *>(QStringLiteral("plantSoilMaxSpin"));
    QComboBox *light = dialog->findChild<QComboBox *>(QStringLiteral("plantLightCombo"));
    QPlainTextEdit *notes = dialog->findChild<QPlainTextEdit *>(QStringLiteral("plantNotesEdit"));
    if (name == nullptr || type == nullptr || tempMin == nullptr || tempMax == nullptr
        || airMin == nullptr || airMax == nullptr || soilMin == nullptr || soilMax == nullptr
        || light == nullptr || notes == nullptr) {
        return false;
    }
    name->setText(profile.name);
    type->setCurrentText(profile.type);
    tempMin->setValue(profile.tempMin);
    tempMax->setValue(profile.tempMax);
    airMin->setValue(profile.airHumidityMin);
    airMax->setValue(profile.airHumidityMax);
    soilMin->setValue(profile.soilMoistureMin);
    soilMax->setValue(profile.soilMoistureMax);
    light->setCurrentText(profile.lightRequirement);
    notes->setPlainText(profile.notes);
    return true;
}

struct FakePublishedCommand
{
    QString topic;
    QByteArray payload;
    quint8 qos = 0;
    qint32 id = -1;
};

class FakeIrrigationPublisher : public IrrigationCommandPublisher
{
public:
    explicit FakeIrrigationPublisher(QObject *parent = nullptr)
        : IrrigationCommandPublisher(parent) {}

    bool connected = true;
    qint32 nextId = 1;
    QVector<FakePublishedCommand> published;

    bool isConnected() const override { return connected; }
    qint32 publishCommand(const QString &topic, const QByteArray &payload,
                          quint8 qos) override
    {
        if (!connected) {
            return -1;
        }
        FakePublishedCommand command;
        command.topic = topic;
        command.payload = payload;
        command.qos = qos;
        command.id = nextId++;
        published.append(command);
        return command.id;
    }
};

MqttMessage makeAckMessage(const QString &deviceId, const QString &commandId,
                           const QString &result, const QString &message, qint64 seq,
                           qint64 timestamp)
{
    MqttMessage ack;
    ack.deviceId = deviceId;
    ack.type = MqttMessageType::Ack;
    ack.source = MqttSource::Simulation;
    ack.seq = seq;
    ack.timestamp = timestamp;
    ack.topic = MqttProtocol::ackTopic(deviceId);
    ack.payload.insert(QStringLiteral("command_id"), commandId);
    ack.payload.insert(QStringLiteral("result"), result);
    ack.payload.insert(QStringLiteral("message"), message);
    return ack;
}

void injectParsedMessage(MainWindow *window, const MqttMessage &message)
{
    QVERIFY(QMetaObject::invokeMethod(window, "onMessageParsed", Qt::DirectConnection,
                                      Q_ARG(PlantCare::MqttMessage, message)));
}

bool parsePublishedCommand(const FakePublishedCommand &published,
                           PlantCare::CommandParseResult *result)
{
    *result = PlantCare::MqttProtocol::parseCommandMessage(published.topic, published.payload);
    return result->ok;
}

bool clickDialogButton(QWidget *dialog, QDialogButtonBox::StandardButton which)
{
    QDialogButtonBox *box = dialog != nullptr
        ? dialog->findChild<QDialogButtonBox *>() : nullptr;
    if (box == nullptr || box->button(which) == nullptr) {
        return false;
    }
    box->button(which)->click();
    return true;
}

} // namespace

class TestApp : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase();

    // ---- plant management: business layer ----
    void cleanup();
    void uiScaleAdjustsLayoutMetrics();
    void plantProfileValidation();
    void plantModelCrud();
    void plantEditorDialogModes();

    // ---- plant management: UI interaction ----
    void plantPageAddEditViewDelete();

    // ---- care thresholds ----
    void thresholdValidation();
    void settingsPageThresholdsAndMqttDisplay();

    // ---- environment history page (SQLite-backed filters/paging/trend) ----
    void environmentPageFiltersAndPaging();

    // ---- main window navigation and live views ----
    void mainWindowNavigation();
    void mainWindowDeviceUpdatesAndSimulation();
    void mainWindowRestartRecovery();
    void irrigationAutoPolicyUiDefaults();
    void waterShortageAlarmUiPersistenceAndRecovery();
    void mainWindowDatabaseFailureVisible();
};

void TestApp::initTestCase()
{
    qRegisterMetaType<PlantCare::MqttMessage>("PlantCare::MqttMessage");
    qRegisterMetaType<PlantCare::MqttClient::ConnectionState>(
        "PlantCare::MqttClient::ConnectionState");
    qRegisterMetaType<PlantCare::DeviceState>("PlantCare::DeviceState");
}

void TestApp::cleanup()
{
    UiScale::reset();
}

void TestApp::uiScaleAdjustsLayoutMetrics()
{
    QCOMPARE(UiScale::factor(), 1.0);
    QCOMPARE(UiScale::px(200), 200);
    QCOMPARE(UiScale::scaleStyleSheet(QStringLiteral("font-size: 13px;")),
             QStringLiteral("font-size: 13px;"));

    UiScale::setFactor(1.0);
    QCOMPARE(UiScale::factor(), 1.0);
    UiScale::setFactor(9.0); // rejected, stays 1.0
    QCOMPARE(UiScale::factor(), 1.0);

    UiScale::setFactor(1.25);
    QCOMPARE(UiScale::factor(), 1.25);
    QCOMPARE(UiScale::px(200), 250);
    const QString scaled = UiScale::scaleStyleSheet(
        QStringLiteral("QWidget { font-size: 13px; padding: 10px 14px; }"));
    QVERIFY(scaled.contains(QStringLiteral("font-size: 16px;")));
    QVERIFY(scaled.contains(QStringLiteral("padding: 13px 18px;")));

    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    MainWindow window(dir.filePath(QStringLiteral("ui-scale.db")));
    window.show();
    QTest::qWait(30);
    QVERIFY2(window.databaseReady(), qPrintable(window.databaseInitError()));

    // Scaled chrome and QSS, and removed redundant chrome labels.
    QWidget *sidebar = window.findChild<QWidget *>(QStringLiteral("sideBar"));
    QVERIFY(sidebar != nullptr);
    QCOMPARE(sidebar->minimumWidth(), 250);
    QCOMPARE(sidebar->maximumWidth(), 250);
    QWidget *topBar = window.findChild<QWidget *>(QStringLiteral("topBar"));
    QVERIFY(topBar != nullptr);
    QCOMPARE(topBar->maximumHeight(), 80);
    QPushButton *homeNav = window.findChild<QPushButton *>(QStringLiteral("navHome"));
    QVERIFY(homeNav != nullptr);
    QCOMPARE(homeNav->minimumHeight(), 53); // qRound(42 * 1.25)
    QVERIFY(window.styleSheet().contains(QStringLiteral("font-size: 16px;")));
    QVERIFY(window.findChild<QLabel *>(QStringLiteral("topBrand")) == nullptr);
    QVERIFY(window.findChild<QLabel *>(QStringLiteral("brandFooter")) == nullptr);
    QVERIFY(window.findChild<QLabel *>(QStringLiteral("homeOverviewLabel")) == nullptr);
    QVERIFY(window.findChild<QLabel *>(QStringLiteral("brandTitle")) != nullptr);
    QVERIFY(window.findChild<QLabel *>(QStringLiteral("pageSubtitle")) != nullptr);
}

void TestApp::plantProfileValidation()
{
    QVERIFY(validatePlantProfile(validPlant()).isEmpty());

    PlantProfile profile = validPlant();
    profile.name = QStringLiteral("   ");
    QVERIFY(validatePlantProfile(profile).contains(QStringLiteral("植物名称不能为空")));

    profile = validPlant();
    profile.name = QString(41, QLatin1Char('a'));
    QVERIFY(validatePlantProfile(profile).contains(QStringLiteral("40")));

    profile = validPlant();
    profile.type.clear();
    QVERIFY(validatePlantProfile(profile).contains(QStringLiteral("植物类型不能为空")));

    profile = validPlant();
    profile.lightRequirement = QStringLiteral(" ");
    QVERIFY(validatePlantProfile(profile).contains(QStringLiteral("光照需求不能为空")));

    profile = validPlant();
    profile.notes = QStringLiteral("注").repeated(501);
    QVERIFY(validatePlantProfile(profile).contains(QStringLiteral("备注不能超过 500")));

    // Inverted lower/upper ranges must be rejected for every range.
    profile = validPlant();
    profile.tempMin = 29.0;
    profile.tempMax = 28.0;
    QVERIFY(validatePlantProfile(profile).contains(QStringLiteral("适宜温度范围下限不能大于上限")));

    profile = validPlant();
    profile.airHumidityMin = 71.0;
    profile.airHumidityMax = 70.0;
    QVERIFY(validatePlantProfile(profile).contains(QStringLiteral("适宜空气湿度范围下限不能大于上限")));

    profile = validPlant();
    profile.soilMoistureMin = 61.0;
    profile.soilMoistureMax = 60.0;
    QVERIFY(validatePlantProfile(profile).contains(QStringLiteral("土壤湿度目标范围下限不能大于上限")));

    // Equal bounds are not inverted and stay valid.
    profile = validPlant();
    profile.tempMin = profile.tempMax = 22.0;
    profile.airHumidityMin = profile.airHumidityMax = 55.0;
    profile.soilMoistureMin = profile.soilMoistureMax = 45.0;
    QVERIFY(validatePlantProfile(profile).isEmpty());

    // Physically nonsensical values are rejected.
    profile = validPlant();
    profile.tempMin = -41.0;
    QVERIFY(validatePlantProfile(profile).contains(QStringLiteral("适宜温度范围超出允许范围")));
    profile = validPlant();
    profile.tempMax = 126.0;
    QVERIFY(validatePlantProfile(profile).contains(QStringLiteral("超出允许范围")));
    profile = validPlant();
    profile.airHumidityMin = -0.1;
    QVERIFY(validatePlantProfile(profile).contains(QStringLiteral("超出允许范围")));
    profile = validPlant();
    profile.airHumidityMax = 100.1;
    QVERIFY(validatePlantProfile(profile).contains(QStringLiteral("超出允许范围")));
    profile = validPlant();
    profile.soilMoistureMin = -1.0;
    QVERIFY(validatePlantProfile(profile).contains(QStringLiteral("超出允许范围")));
    profile = validPlant();
    profile.soilMoistureMax = 101.0;
    QVERIFY(validatePlantProfile(profile).contains(QStringLiteral("超出允许范围")));

    profile = validPlant();
    profile.tempMin = std::numeric_limits<double>::quiet_NaN();
    QVERIFY(validatePlantProfile(profile).contains(QStringLiteral("必须为有效数值")));
    profile = validPlant();
    profile.soilMoistureMax = std::numeric_limits<double>::infinity();
    QVERIFY(validatePlantProfile(profile).contains(QStringLiteral("必须为有效数值")));
}

void TestApp::plantModelCrud()
{
    PlantProfileModel model;
    QCOMPARE(model.rowCount(), 0);
    QCOMPARE(model.columnCount(), int(PlantProfileModel::ColumnCount));
    QCOMPARE(model.columnCount(), 7);

    const QStringList expectedHeaders = QStringList()
        << QStringLiteral("植物名称") << QStringLiteral("植物类型")
        << QStringLiteral("适宜温度范围") << QStringLiteral("适宜空气湿度范围")
        << QStringLiteral("土壤湿度目标范围") << QStringLiteral("光照需求")
        << QStringLiteral("备注");
    for (int col = 0; col < expectedHeaders.size(); ++col) {
        QCOMPARE(model.headerData(col, Qt::Horizontal, Qt::DisplayRole).toString(),
                 expectedHeaders.at(col));
    }

    // Invalid data is rejected without changing the model.
    QString error;
    PlantProfile invalid = validPlant();
    invalid.name.clear();
    QVERIFY(!model.addPlant(invalid, &error));
    QVERIFY(error.contains(QStringLiteral("植物名称不能为空")));
    QCOMPARE(model.rowCount(), 0);

    QSignalSpy insertSpy(&model, &QAbstractItemModel::rowsInserted);
    const PlantProfile plant = validPlant();
    QVERIFY(model.addPlant(plant, &error));
    QVERIFY(error.isEmpty());
    QCOMPARE(model.rowCount(), 1);
    QCOMPARE(insertSpy.count(), 1);

    QCOMPARE(model.index(0, PlantProfileModel::NameColumn).data().toString(),
             QStringLiteral("龟背竹"));
    QCOMPARE(model.index(0, PlantProfileModel::TypeColumn).data().toString(),
             QStringLiteral("观叶植物"));
    QCOMPARE(model.index(0, PlantProfileModel::TempRangeColumn).data().toString(),
             QStringLiteral("18.0 ~ 28.0 ℃"));
    QCOMPARE(model.index(0, PlantProfileModel::AirHumidityRangeColumn).data().toString(),
             QStringLiteral("40.0 ~ 70.0 %RH"));
    QCOMPARE(model.index(0, PlantProfileModel::SoilMoistureRangeColumn).data().toString(),
             QStringLiteral("30.0 ~ 60.0 %"));
    QCOMPARE(model.index(0, PlantProfileModel::LightColumn).data().toString(),
             QStringLiteral("明亮散射光"));
    QCOMPARE(model.index(0, PlantProfileModel::NotesColumn).data().toString(),
             QStringLiteral("散射光，见干见湿"));

    const QString soilTip = model.index(0, PlantProfileModel::SoilMoistureRangeColumn)
                                .data(Qt::ToolTipRole).toString();
    QVERIFY(soilTip.contains(QStringLiteral("soil_moisture")));
    QVERIFY(soilTip.contains(QStringLiteral("模拟")));
    const QString airTip = model.index(0, PlantProfileModel::AirHumidityRangeColumn)
                               .data(Qt::ToolTipRole).toString();
    QVERIFY(airTip.contains(QStringLiteral("air_humidity")));
    QVERIFY(airTip.contains(QStringLiteral("空气相对湿度")));
    QVERIFY(!(model.flags(model.index(0, 0)) & Qt::ItemIsEditable));

    // View returns the full stored record.
    const PlantProfile viewed = model.plantAt(0);
    QCOMPARE(viewed.name, plant.name);
    QCOMPARE(viewed.type, plant.type);
    QCOMPARE(viewed.tempMin, plant.tempMin);
    QCOMPARE(viewed.tempMax, plant.tempMax);
    QCOMPARE(viewed.airHumidityMin, plant.airHumidityMin);
    QCOMPARE(viewed.airHumidityMax, plant.airHumidityMax);
    QCOMPARE(viewed.soilMoistureMin, plant.soilMoistureMin);
    QCOMPARE(viewed.soilMoistureMax, plant.soilMoistureMax);
    QCOMPARE(viewed.lightRequirement, plant.lightRequirement);
    QCOMPARE(viewed.notes, plant.notes);

    // Invalid update leaves the row untouched; valid update replaces all fields.
    QSignalSpy changeSpy(&model, &QAbstractItemModel::dataChanged);
    PlantProfile badUpdate = validPlant(QStringLiteral("不应写入"));
    badUpdate.soilMoistureMin = 90.0;
    badUpdate.soilMoistureMax = 20.0;
    QVERIFY(!model.updatePlant(0, badUpdate, &error));
    QVERIFY(error.contains(QStringLiteral("下限不能大于上限")));
    QCOMPARE(model.plantAt(0).name, QStringLiteral("龟背竹"));
    QVERIFY(!model.updatePlant(-1, plant, &error));
    QVERIFY(!model.updatePlant(5, plant, &error));

    PlantProfile updated = validPlant(QStringLiteral("龟背竹（更新）"));
    updated.type = QStringLiteral("开花植物");
    updated.tempMin = 20.0;
    updated.tempMax = 30.0;
    updated.airHumidityMin = 45.0;
    updated.airHumidityMax = 75.0;
    updated.soilMoistureMin = 35.0;
    updated.soilMoistureMax = 65.0;
    updated.lightRequirement = QStringLiteral("半阴");
    updated.notes = QStringLiteral("已更新");
    QVERIFY(model.updatePlant(0, updated, &error));
    QCOMPARE(changeSpy.count(), 1);
    QCOMPARE(model.plantAt(0).name, QStringLiteral("龟背竹（更新）"));
    QCOMPARE(model.plantAt(0).type, QStringLiteral("开花植物"));
    QCOMPARE(model.index(0, PlantProfileModel::TempRangeColumn).data().toString(),
             QStringLiteral("20.0 ~ 30.0 ℃"));
    QCOMPARE(model.index(0, PlantProfileModel::AirHumidityRangeColumn).data().toString(),
             QStringLiteral("45.0 ~ 75.0 %RH"));
    QCOMPARE(model.index(0, PlantProfileModel::SoilMoistureRangeColumn).data().toString(),
             QStringLiteral("35.0 ~ 65.0 %"));
    QCOMPARE(model.index(0, PlantProfileModel::NotesColumn).data().toString(),
             QStringLiteral("已更新"));

    QVERIFY(!model.removePlant(-1));
    QVERIFY(!model.removePlant(3));
    QVERIFY(model.removePlant(0));
    QCOMPARE(model.rowCount(), 0);
    QVERIFY(model.addPlant(validPlant(QStringLiteral("一号"))));
    QVERIFY(model.addPlant(validPlant(QStringLiteral("二号"))));
    QCOMPARE(model.rowCount(), 2);
    model.clear();
    QCOMPARE(model.rowCount(), 0);
}

void TestApp::plantEditorDialogModes()
{
    // Add mode: collect all seven fields.
    PlantEditorDialog addDialog(PlantEditorDialog::Mode::Add);
    QCOMPARE(addDialog.windowTitle(), QStringLiteral("新增植物档案"));
    const PlantProfile input = validPlant(QStringLiteral("虎尾兰"));
    QVERIFY(fillPlantEditor(&addDialog, input));
    addDialog.accept();
    QCOMPARE(addDialog.result(), int(QDialog::Accepted));
    const PlantProfile added = addDialog.profile();
    QCOMPARE(added.name, input.name);
    QCOMPARE(added.type, input.type);
    QCOMPARE(added.tempMin, input.tempMin);
    QCOMPARE(added.tempMax, input.tempMax);
    QCOMPARE(added.airHumidityMin, input.airHumidityMin);
    QCOMPARE(added.airHumidityMax, input.airHumidityMax);
    QCOMPARE(added.soilMoistureMin, input.soilMoistureMin);
    QCOMPARE(added.soilMoistureMax, input.soilMoistureMax);
    QCOMPARE(added.lightRequirement, input.lightRequirement);
    QCOMPARE(added.notes, input.notes);

    // Inverted bounds keep the dialog open with an explanatory error.
    PlantEditorDialog invalidDialog(PlantEditorDialog::Mode::Add);
    QVERIFY(fillPlantEditor(&invalidDialog, validPlant()));
    invalidDialog.findChild<QDoubleSpinBox *>(QStringLiteral("plantAirMinSpin"))->setValue(80.0);
    invalidDialog.findChild<QDoubleSpinBox *>(QStringLiteral("plantAirMaxSpin"))->setValue(70.0);
    invalidDialog.accept();
    QVERIFY(invalidDialog.result() != int(QDialog::Accepted));
    QVERIFY(invalidDialog.errorText().contains(QStringLiteral("下限不能大于上限")));
    QVERIFY(invalidDialog.profile().name.isEmpty());

    // Edit mode starts from the current profile.
    PlantEditorDialog editDialog(PlantEditorDialog::Mode::Edit, validPlant(QStringLiteral("编辑前")));
    QCOMPARE(editDialog.windowTitle(), QStringLiteral("编辑植物档案"));
    QCOMPARE(editDialog.findChild<QLineEdit *>(QStringLiteral("plantNameEdit"))->text(),
             QStringLiteral("编辑前"));
    QCOMPARE(editDialog.findChild<QDoubleSpinBox *>(QStringLiteral("plantSoilMinSpin"))->value(),
             30.0);
    editDialog.findChild<QLineEdit *>(QStringLiteral("plantNameEdit"))
        ->setText(QStringLiteral("编辑后"));
    editDialog.accept();
    QCOMPARE(editDialog.result(), int(QDialog::Accepted));
    QCOMPARE(editDialog.profile().name, QStringLiteral("编辑后"));

    // View mode is read-only and does not alter the profile.
    PlantEditorDialog viewDialog(PlantEditorDialog::Mode::View, validPlant(QStringLiteral("只读档案")));
    QCOMPARE(viewDialog.windowTitle(), QStringLiteral("查看植物档案"));
    QVERIFY(viewDialog.findChild<QLineEdit *>(QStringLiteral("plantNameEdit"))->isReadOnly());
    QVERIFY(!viewDialog.findChild<QComboBox *>(QStringLiteral("plantTypeCombo"))->isEnabled());
    QVERIFY(!viewDialog.findChild<QDoubleSpinBox *>(QStringLiteral("plantTempMinSpin"))->isEnabled());
    QVERIFY(!viewDialog.findChild<QComboBox *>(QStringLiteral("plantLightCombo"))->isEnabled());
    QVERIFY(viewDialog.findChild<QPlainTextEdit *>(QStringLiteral("plantNotesEdit"))->isReadOnly());
    QCOMPARE(viewDialog.profile().name, QStringLiteral("只读档案"));
}

void TestApp::plantPageAddEditViewDelete()
{
    PlantProfileModel model;
    PlantPage page(&model);
    page.show();
    QTest::qWait(20);

    QTableView *table = page.findChild<QTableView *>(QStringLiteral("plantTableView"));
    QPushButton *addButton = page.findChild<QPushButton *>(QStringLiteral("addPlantButton"));
    QPushButton *editButton = page.findChild<QPushButton *>(QStringLiteral("editPlantButton"));
    QPushButton *deleteButton = page.findChild<QPushButton *>(QStringLiteral("deletePlantButton"));
    QPushButton *viewButton = page.findChild<QPushButton *>(QStringLiteral("viewPlantButton"));
    QLabel *countLabel = page.findChild<QLabel *>(QStringLiteral("plantCountLabel"));
    QLabel *emptyLabel = page.findChild<QLabel *>(QStringLiteral("plantEmptyLabel"));
    QVERIFY(table != nullptr);
    QVERIFY(addButton != nullptr);
    QVERIFY(editButton != nullptr);
    QVERIFY(deleteButton != nullptr);
    QVERIFY(viewButton != nullptr);
    QVERIFY(countLabel != nullptr);
    QVERIFY(emptyLabel != nullptr);
    QVERIFY(emptyLabel->isVisible());
    QVERIFY(!editButton->isEnabled());
    QVERIFY(!deleteButton->isEnabled());
    QVERIFY(!viewButton->isEnabled());

    QSignalSpy countSpy(&page, &PlantPage::plantCountChanged);

    // Add through the real modal dialog. First try an inverted range and verify
    // the dialog stays open with an error, then correct it and confirm.
    bool invalidRejected = false;
    bool addDialogHandled = false;
    QTimer::singleShot(20, &page, [&]() {
        PlantEditorDialog *dialog = qobject_cast<PlantEditorDialog *>(
            QApplication::activeModalWidget());
        if (dialog == nullptr) {
            return;
        }
        if (!fillPlantEditor(dialog, validPlant())) {
            dialog->reject();
            return;
        }
        dialog->findChild<QDoubleSpinBox *>(QStringLiteral("plantTempMinSpin"))->setValue(30.0);
        dialog->findChild<QDoubleSpinBox *>(QStringLiteral("plantTempMaxSpin"))->setValue(20.0);
        clickDialogButton(dialog, QDialogButtonBox::Ok);
        invalidRejected = dialog->isVisible()
            && dialog->errorText().contains(QStringLiteral("下限不能大于上限"));
        if (invalidRejected) {
            dialog->findChild<QDoubleSpinBox *>(QStringLiteral("plantTempMinSpin"))->setValue(18.0);
            dialog->findChild<QDoubleSpinBox *>(QStringLiteral("plantTempMaxSpin"))->setValue(28.0);
            addDialogHandled = clickDialogButton(dialog, QDialogButtonBox::Ok);
        } else {
            dialog->reject();
        }
    });
    QTest::mouseClick(addButton, Qt::LeftButton);
    QVERIFY(invalidRejected);
    QVERIFY(addDialogHandled);
    QCOMPARE(model.rowCount(), 1);
    QCOMPARE(model.plantAt(0).name, QStringLiteral("龟背竹"));
    QCOMPARE(countSpy.count(), 1);
    QCOMPARE(countSpy.takeFirst().at(0).toInt(), 1);
    QCOMPARE(countLabel->text(), QStringLiteral("共 1 份植物档案"));
    QVERIFY(emptyLabel->isHidden());
    QVERIFY(table->isVisible());
    QVERIFY(table->selectionModel()->selectedRows().size() == 1);
    QVERIFY(editButton->isEnabled());
    QVERIFY(deleteButton->isEnabled());
    QVERIFY(viewButton->isEnabled());

    // View selected row in a read-only dialog.
    bool viewHandled = false;
    bool viewReadOnly = false;
    QString viewName;
    QTimer::singleShot(20, &page, [&]() {
        PlantEditorDialog *dialog = qobject_cast<PlantEditorDialog *>(
            QApplication::activeModalWidget());
        if (dialog == nullptr) {
            return;
        }
        viewName = dialog->findChild<QLineEdit *>(QStringLiteral("plantNameEdit"))->text();
        viewReadOnly = dialog->findChild<QLineEdit *>(QStringLiteral("plantNameEdit"))->isReadOnly()
            && !dialog->findChild<QDoubleSpinBox *>(QStringLiteral("plantTempMaxSpin"))->isEnabled()
            && dialog->findChild<QPlainTextEdit *>(QStringLiteral("plantNotesEdit"))->isReadOnly();
        viewHandled = clickDialogButton(dialog, QDialogButtonBox::Close);
        if (!viewHandled) {
            dialog->reject();
        }
    });
    QTest::mouseClick(viewButton, Qt::LeftButton);
    QVERIFY(viewHandled);
    QVERIFY(viewReadOnly);
    QCOMPARE(viewName, QStringLiteral("龟背竹"));
    QCOMPARE(model.rowCount(), 1);

    // Edit selected row: change name, type and ranges, then save.
    bool editHandled = false;
    QTimer::singleShot(20, &page, [&]() {
        PlantEditorDialog *dialog = qobject_cast<PlantEditorDialog *>(
            QApplication::activeModalWidget());
        if (dialog == nullptr) {
            return;
        }
        PlantProfile changed = validPlant(QStringLiteral("龟背竹（已编辑）"));
        changed.type = QStringLiteral("多肉植物");
        changed.tempMin = 19.0;
        changed.tempMax = 31.0;
        changed.airHumidityMin = 35.0;
        changed.airHumidityMax = 65.0;
        changed.soilMoistureMin = 25.0;
        changed.soilMoistureMax = 55.0;
        changed.lightRequirement = QStringLiteral("喜光");
        changed.notes = QStringLiteral("编辑后的备注");
        editHandled = fillPlantEditor(dialog, changed)
            && clickDialogButton(dialog, QDialogButtonBox::Ok);
        if (!editHandled) {
            dialog->reject();
        }
    });
    QTest::mouseClick(editButton, Qt::LeftButton);
    QVERIFY(editHandled);
    QCOMPARE(model.rowCount(), 1);
    const PlantProfile edited = model.plantAt(0);
    QCOMPARE(edited.name, QStringLiteral("龟背竹（已编辑）"));
    QCOMPARE(edited.type, QStringLiteral("多肉植物"));
    QCOMPARE(edited.tempMin, 19.0);
    QCOMPARE(edited.tempMax, 31.0);
    QCOMPARE(edited.airHumidityMin, 35.0);
    QCOMPARE(edited.airHumidityMax, 65.0);
    QCOMPARE(edited.soilMoistureMin, 25.0);
    QCOMPARE(edited.soilMoistureMax, 55.0);
    QCOMPARE(edited.lightRequirement, QStringLiteral("喜光"));
    QCOMPARE(edited.notes, QStringLiteral("编辑后的备注"));
    QCOMPARE(countSpy.count(), 0);

    // Look at the row in the table view (data comes from the model).
    QCOMPARE(table->model()->index(0, PlantProfileModel::NameColumn).data().toString(),
             QStringLiteral("龟背竹（已编辑）"));
    QCOMPARE(table->model()->index(0, PlantProfileModel::TempRangeColumn).data().toString(),
             QStringLiteral("19.0 ~ 31.0 ℃"));

    // Delete: cancel first, then confirm.
    table->selectRow(0);
    QCoreApplication::processEvents();
    bool cancelHandled = false;
    QTimer::singleShot(20, &page, [&]() {
        QMessageBox *box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget());
        if (box == nullptr) {
            return;
        }
        cancelHandled = true;
        box->button(QMessageBox::No)->click();
    });
    QTest::mouseClick(deleteButton, Qt::LeftButton);
    QVERIFY(cancelHandled);
    QCOMPARE(model.rowCount(), 1);

    table->selectRow(0);
    QCoreApplication::processEvents();
    bool deleteHandled = false;
    QTimer::singleShot(20, &page, [&]() {
        QMessageBox *box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget());
        if (box == nullptr) {
            return;
        }
        if (box->button(QMessageBox::Yes) != nullptr) {
            deleteHandled = true;
            box->button(QMessageBox::Yes)->click();
        } else {
            box->reject();
        }
    });
    QTest::mouseClick(deleteButton, Qt::LeftButton);
    QVERIFY(deleteHandled);
    QCOMPARE(model.rowCount(), 0);
    QCOMPARE(countSpy.count(), 1);
    QCOMPARE(countSpy.takeFirst().at(0).toInt(), 0);
    QCOMPARE(countLabel->text(), QStringLiteral("共 0 份植物档案"));
    QVERIFY(emptyLabel->isVisible());
    QVERIFY(!editButton->isEnabled());
}

void TestApp::thresholdValidation()
{
    const CareThresholds defaults = CareThresholds::defaults();
    QVERIFY(validateThresholds(defaults).isEmpty());
    QCOMPARE(defaults.tempMin, 15.0);
    QCOMPARE(defaults.tempMax, 30.0);
    QCOMPARE(defaults.airHumidityMin, 40.0);
    QCOMPARE(defaults.airHumidityMax, 80.0);
    QCOMPARE(defaults.soilMoistureMin, 25.0);
    QCOMPARE(defaults.soilMoistureMax, 70.0);
    QCOMPARE(defaults.lightMin, 1000.0);
    QCOMPARE(defaults.lightMax, 20000.0);

    // Inverted bounds for each metric.
    CareThresholds value = defaults;
    value.tempMin = 31.0;
    value.tempMax = 30.0;
    QVERIFY(validateThresholds(value).contains(QStringLiteral("温度下限不能大于上限")));

    value = defaults;
    value.airHumidityMin = 81.0;
    value.airHumidityMax = 80.0;
    QVERIFY(validateThresholds(value).contains(QStringLiteral("空气湿度下限不能大于上限")));

    value = defaults;
    value.soilMoistureMin = 71.0;
    value.soilMoistureMax = 70.0;
    QVERIFY(validateThresholds(value).contains(QStringLiteral("土壤湿度下限不能大于上限")));

    value = defaults;
    value.lightMin = 20001.0;
    value.lightMax = 20000.0;
    QVERIFY(validateThresholds(value).contains(QStringLiteral("光照下限不能大于上限")));

    // Equal bounds are allowed (a single target value is not inverted).
    value = defaults;
    value.tempMin = value.tempMax = 22.0;
    value.airHumidityMin = value.airHumidityMax = 55.0;
    value.soilMoistureMin = value.soilMoistureMax = 45.0;
    value.lightMin = value.lightMax = 5000.0;
    QVERIFY(validateThresholds(value).isEmpty());

    // Obvious invalid values / nonsensical ranges.
    value = defaults;
    value.tempMin = -40.1;
    QVERIFY(validateThresholds(value).contains(QStringLiteral("温度下限超出允许范围")));
    value = defaults;
    value.tempMax = 125.1;
    QVERIFY(validateThresholds(value).contains(QStringLiteral("温度上限超出允许范围")));
    value = defaults;
    value.airHumidityMin = -1.0;
    QVERIFY(validateThresholds(value).contains(QStringLiteral("空气湿度下限超出允许范围")));
    value = defaults;
    value.airHumidityMax = 100.1;
    QVERIFY(validateThresholds(value).contains(QStringLiteral("空气湿度上限超出允许范围")));
    value = defaults;
    value.soilMoistureMin = -0.1;
    QVERIFY(validateThresholds(value).contains(QStringLiteral("土壤湿度下限超出允许范围")));
    value = defaults;
    value.soilMoistureMax = 100.5;
    QVERIFY(validateThresholds(value).contains(QStringLiteral("土壤湿度上限超出允许范围")));
    value = defaults;
    value.lightMin = -1.0;
    QVERIFY(validateThresholds(value).contains(QStringLiteral("光照下限超出允许范围")));
    value = defaults;
    value.lightMax = 65536.0;
    QVERIFY(validateThresholds(value).contains(QStringLiteral("光照上限超出允许范围")));

    // Non-finite input.
    value = defaults;
    value.tempMin = std::numeric_limits<double>::quiet_NaN();
    QVERIFY(validateThresholds(value).contains(QStringLiteral("必须为有效数值")));
    value = defaults;
    value.lightMax = std::numeric_limits<double>::infinity();
    QVERIFY(validateThresholds(value).contains(QStringLiteral("必须为有效数值")));

    // Boundary values at the accepted limits remain valid.
    value = defaults;
    value.tempMin = -40.0;
    value.tempMax = 125.0;
    value.airHumidityMin = 0.0;
    value.airHumidityMax = 100.0;
    value.soilMoistureMin = 0.0;
    value.soilMoistureMax = 100.0;
    value.lightMin = 0.0;
    value.lightMax = 65535.0;
    QVERIFY(validateThresholds(value).isEmpty());
}

void TestApp::settingsPageThresholdsAndMqttDisplay()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString dbPath = dir.filePath(QStringLiteral("settings.db"));
    DatabaseManager database(dbPath);
    QString dbError;
    QVERIFY2(database.open(&dbError), qPrintable(dbError));
    ThresholdRepository repository(&database);
    SettingsPage page(&repository);
    page.show();
    QTest::qWait(20);

    // First launch writes project defaults to SQLite; a later load reuses them.
    bool initializedDefaults = false;
    QVERIFY2(page.loadThresholds(&dbError, &initializedDefaults), qPrintable(dbError));
    QVERIFY(initializedDefaults);
    QVERIFY(page.databaseStatusMessage().contains(QStringLiteral("首次启动")));
    CareThresholds persisted;
    bool found = false;
    QVERIFY2(repository.load(&persisted, &found, &dbError), qPrintable(dbError));
    QVERIFY(found);
    QVERIFY2(page.loadThresholds(&dbError, &initializedDefaults), qPrintable(dbError));
    QVERIFY(!initializedDefaults);
    QVERIFY(page.databaseStatusMessage().contains(QStringLiteral("已从本地数据库加载")));

    QDoubleSpinBox *tempMin = page.findChild<QDoubleSpinBox *>(QStringLiteral("thresholdTempMin"));
    QDoubleSpinBox *tempMax = page.findChild<QDoubleSpinBox *>(QStringLiteral("thresholdTempMax"));
    QDoubleSpinBox *airMin = page.findChild<QDoubleSpinBox *>(QStringLiteral("thresholdAirMin"));
    QDoubleSpinBox *airMax = page.findChild<QDoubleSpinBox *>(QStringLiteral("thresholdAirMax"));
    QDoubleSpinBox *soilMin = page.findChild<QDoubleSpinBox *>(QStringLiteral("thresholdSoilMin"));
    QDoubleSpinBox *soilMax = page.findChild<QDoubleSpinBox *>(QStringLiteral("thresholdSoilMax"));
    QDoubleSpinBox *lightMin = page.findChild<QDoubleSpinBox *>(QStringLiteral("thresholdLightMin"));
    QDoubleSpinBox *lightMax = page.findChild<QDoubleSpinBox *>(QStringLiteral("thresholdLightMax"));
    QPushButton *saveButton = page.findChild<QPushButton *>(QStringLiteral("saveThresholdsButton"));
    QPushButton *resetButton = page.findChild<QPushButton *>(QStringLiteral("resetThresholdsButton"));
    QLabel *statusLabel = page.findChild<QLabel *>(QStringLiteral("thresholdStatusLabel"));
    QVERIFY(tempMin != nullptr && tempMax != nullptr);
    QVERIFY(airMin != nullptr && airMax != nullptr);
    QVERIFY(soilMin != nullptr && soilMax != nullptr);
    QVERIFY(lightMin != nullptr && lightMax != nullptr);
    QVERIFY(saveButton != nullptr && resetButton != nullptr && statusLabel != nullptr);

    const CareThresholds defaults = CareThresholds::defaults();
    QCOMPARE(tempMin->value(), defaults.tempMin);
    QCOMPARE(tempMax->value(), defaults.tempMax);
    QCOMPARE(airMin->value(), defaults.airHumidityMin);
    QCOMPARE(airMax->value(), defaults.airHumidityMax);
    QCOMPARE(soilMin->value(), defaults.soilMoistureMin);
    QCOMPARE(soilMax->value(), defaults.soilMoistureMax);
    QCOMPARE(lightMin->value(), defaults.lightMin);
    QCOMPARE(lightMax->value(), defaults.lightMax);

    int savedCount = 0;
    connect(&page, &SettingsPage::thresholdsSaved,
            this, [&savedCount](const CareThresholds &) { ++savedCount; });

    // Inverted/invalid input is rejected and never replaces the saved values.
    tempMin->setValue(35.0);
    tempMax->setValue(20.0);
    QTest::mouseClick(saveButton, Qt::LeftButton);
    QCOMPARE(savedCount, 0);
    QVERIFY(statusLabel->text().contains(QStringLiteral("保存失败")));
    QVERIFY(statusLabel->text().contains(QStringLiteral("温度下限不能大于上限")));
    QCOMPARE(page.thresholds().tempMin, defaults.tempMin);
    QCOMPARE(page.thresholds().tempMax, defaults.tempMax);
    QVERIFY2(repository.load(&persisted, &found, &dbError), qPrintable(dbError));
    QCOMPARE(persisted.tempMin, defaults.tempMin);

    tempMin->setValue(15.0);
    tempMax->setValue(30.0);
    airMin->setValue(81.0);
    airMax->setValue(70.0);
    QTest::mouseClick(saveButton, Qt::LeftButton);
    QCOMPARE(savedCount, 0);
    QVERIFY(statusLabel->text().contains(QStringLiteral("空气湿度下限不能大于上限")));
    QCOMPARE(page.thresholds().airHumidityMin, defaults.airHumidityMin);

    airMin->setValue(40.0);
    airMax->setValue(80.0);
    soilMin->setValue(75.0);
    soilMax->setValue(60.0);
    QTest::mouseClick(saveButton, Qt::LeftButton);
    QCOMPARE(savedCount, 0);
    QVERIFY(statusLabel->text().contains(QStringLiteral("土壤湿度下限不能大于上限")));

    soilMin->setValue(25.0);
    soilMax->setValue(70.0);
    lightMin->setValue(25000.0);
    lightMax->setValue(20000.0);
    QTest::mouseClick(saveButton, Qt::LeftButton);
    QCOMPARE(savedCount, 0);
    QVERIFY(statusLabel->text().contains(QStringLiteral("光照下限不能大于上限")));

    // Valid custom values are saved.
    tempMin->setValue(16.0);
    tempMax->setValue(29.0);
    airMin->setValue(45.0);
    airMax->setValue(75.0);
    soilMin->setValue(28.0);
    soilMax->setValue(65.0);
    lightMin->setValue(800.0);
    lightMax->setValue(15000.0);
    QTest::mouseClick(saveButton, Qt::LeftButton);
    QCOMPARE(savedCount, 1);
    QVERIFY(statusLabel->text().contains(QStringLiteral("阈值已保存到本地数据库")));
    QVERIFY(statusLabel->text().contains(QStringLiteral("soil_moisture")));
    const CareThresholds saved = page.thresholds();
    QCOMPARE(saved.tempMin, 16.0);
    QCOMPARE(saved.tempMax, 29.0);
    QCOMPARE(saved.airHumidityMin, 45.0);
    QCOMPARE(saved.airHumidityMax, 75.0);
    QCOMPARE(saved.soilMoistureMin, 28.0);
    QCOMPARE(saved.soilMoistureMax, 65.0);
    QCOMPARE(saved.lightMin, 800.0);
    QCOMPARE(saved.lightMax, 15000.0);
    QVERIFY2(repository.load(&persisted, &found, &dbError), qPrintable(dbError));
    QCOMPARE(persisted.tempMin, 16.0);
    QCOMPARE(persisted.tempMax, 29.0);
    QCOMPARE(persisted.airHumidityMax, 75.0);
    QCOMPARE(persisted.soilMoistureMin, 28.0);
    QCOMPARE(persisted.lightMax, 15000.0);

    // Reset only refills the editor; saved thresholds change after Save.
    QTest::mouseClick(resetButton, Qt::LeftButton);
    QCOMPARE(tempMin->value(), defaults.tempMin);
    QCOMPARE(soilMax->value(), defaults.soilMoistureMax);
    QCOMPARE(lightMax->value(), defaults.lightMax);
    QCOMPARE(page.thresholds().tempMin, 16.0);
    QCOMPARE(savedCount, 1);
    QVERIFY(statusLabel->text().contains(QStringLiteral("点击“保存阈值”后生效")));

    QTest::mouseClick(saveButton, Qt::LeftButton);
    QCOMPARE(savedCount, 2);
    QCOMPARE(page.thresholds().tempMin, defaults.tempMin);
    QCOMPARE(page.thresholds().lightMax, defaults.lightMax);
    QVERIFY2(repository.load(&persisted, &found, &dbError), qPrintable(dbError));
    QCOMPARE(persisted.tempMin, defaults.tempMin);
    QCOMPARE(persisted.lightMax, defaults.lightMax);

    // Database failure on save: no success is shown, no signal is emitted and
    // both the page state and the persisted configuration stay unchanged.
    const CareThresholds savedBeforeFailure = page.thresholds();
    database.close();
    tempMin->setValue(15.5);
    tempMax->setValue(28.5);
    QTest::mouseClick(saveButton, Qt::LeftButton);
    QCOMPARE(savedCount, 2);
    QVERIFY(statusLabel->text().contains(QStringLiteral("保存失败")));
    QVERIFY(statusLabel->text().contains(QStringLiteral("数据库尚未打开")));
    QVERIFY(!statusLabel->text().contains(QStringLiteral("已保存")));
    QCOMPARE(page.thresholds().tempMin, savedBeforeFailure.tempMin);
    QCOMPARE(page.thresholds().tempMax, savedBeforeFailure.tempMax);
    QVERIFY2(database.open(&dbError), qPrintable(dbError));
    QVERIFY2(repository.load(&persisted, &found, &dbError), qPrintable(dbError));
    QCOMPARE(persisted.tempMin, defaults.tempMin);
    QCOMPARE(persisted.tempMax, defaults.tempMax);
    // Reload the page from the database before continuing with MQTT checks.
    QVERIFY2(page.loadThresholds(&dbError), qPrintable(dbError));
    QCOMPARE(tempMin->value(), defaults.tempMin);

    // MQTT configuration display and connection-state driven controls.
    QLineEdit *hostEdit = page.findChild<QLineEdit *>(QStringLiteral("mqttHostEdit"));
    QSpinBox *portSpin = page.findChild<QSpinBox *>(QStringLiteral("mqttPortSpin"));
    QLineEdit *clientIdEdit = page.findChild<QLineEdit *>(QStringLiteral("mqttClientIdEdit"));
    QPushButton *connectButton = page.findChild<QPushButton *>(QStringLiteral("mqttConnectButton"));
    QPushButton *disconnectButton = page.findChild<QPushButton *>(QStringLiteral("mqttDisconnectButton"));
    QLabel *mqttStatus = page.findChild<QLabel *>(QStringLiteral("mqttStatusLabel"));
    QLabel *subscriptions = page.findChild<QLabel *>(QStringLiteral("mqttSubscriptionLabel"));
    QVERIFY(hostEdit != nullptr && portSpin != nullptr && clientIdEdit != nullptr);
    QVERIFY(connectButton != nullptr && disconnectButton != nullptr);
    QVERIFY(mqttStatus != nullptr && subscriptions != nullptr);

    page.setBrokerDefaults(QStringLiteral("192.168.1.20"), 1884, QStringLiteral("plantcare-test"));
    QCOMPARE(page.brokerHost(), QStringLiteral("192.168.1.20"));
    QCOMPARE(page.brokerPort(), quint16(1884));
    QCOMPARE(page.brokerClientId(), QStringLiteral("plantcare-test"));
    QCOMPARE(hostEdit->text(), QStringLiteral("192.168.1.20"));
    QCOMPARE(portSpin->value(), 1884);
    QCOMPARE(clientIdEdit->text(), QStringLiteral("plantcare-test"));
    QVERIFY(subscriptions->text().contains(QStringLiteral("0/5")));
    page.setSubscribedCount(5);
    QVERIFY(subscriptions->text().contains(QStringLiteral("5/5")));

    page.setConnectionState(MqttClient::ConnectionState::Connected,
                            QStringLiteral("已连接 · 127.0.0.1:1883"));
    QVERIFY(mqttStatus->text().contains(QStringLiteral("已连接")));
    QVERIFY(!connectButton->isEnabled());
    QVERIFY(disconnectButton->isEnabled());
    QVERIFY(!hostEdit->isEnabled());
    QVERIFY(!portSpin->isEnabled());
    QVERIFY(!clientIdEdit->isEnabled());

    page.setConnectionState(MqttClient::ConnectionState::Disconnected, QStringLiteral("尚未连接"));
    QVERIFY(mqttStatus->text().contains(QStringLiteral("未连接")));
    QVERIFY(connectButton->isEnabled());
    QVERIFY(!disconnectButton->isEnabled());
    QVERIFY(hostEdit->isEnabled());
    QVERIFY(portSpin->isEnabled());
    QVERIFY(clientIdEdit->isEnabled());

    page.appendLogLine(QStringLiteral("[12:00:00.000] [系统] 测试日志"));
    QPlainTextEdit *logView = page.findChild<QPlainTextEdit *>(QStringLiteral("mqttLogView"));
    QVERIFY(logView != nullptr);
    QVERIFY(logView->toPlainText().contains(QStringLiteral("测试日志")));
}

void TestApp::mainWindowNavigation()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString dbPath = dir.filePath(QStringLiteral("navigation.db"));
    const QString logPath = dir.filePath(QStringLiteral("navigation.log"));
    QVERIFY(!QFileInfo::exists(dbPath));
    MainWindow window(dbPath);
    window.setLogFilePath(logPath);
    window.show();
    QTest::qWait(30);

    QVERIFY2(window.databaseReady(), qPrintable(window.databaseInitError()));
    QCOMPARE(QDir::cleanPath(window.databasePath()), QDir::cleanPath(dbPath));
    QVERIFY(QFileInfo::exists(dbPath));
    QCOMPARE(window.databaseManager()->schemaVersion(), DatabaseManager::kSchemaVersion);
    QVERIFY(window.databaseManager()->isOpen());

    QCOMPARE(window.windowTitle(), QStringLiteral("PlantCare"));
    QCOMPARE(window.pageCount(), 6);
    QCOMPARE(window.currentPage(), MainWindow::Page::Home);

    const QStringList navNames = QStringList()
        << QStringLiteral("首页") << QStringLiteral("环境监测")
        << QStringLiteral("智能灌溉") << QStringLiteral("设备管理")
        << QStringLiteral("植物管理") << QStringLiteral("系统设置");
    const QStringList navObjectNames = QStringList()
        << QStringLiteral("navHome") << QStringLiteral("navEnvironment")
        << QStringLiteral("navIrrigation") << QStringLiteral("navDevices")
        << QStringLiteral("navPlants") << QStringLiteral("navSettings");
    const QStringList pageObjectNames = QStringList()
        << QStringLiteral("homePage") << QStringLiteral("environmentPage")
        << QStringLiteral("irrigationPage") << QStringLiteral("devicePage")
        << QStringLiteral("plantPage") << QStringLiteral("settingsPage");

    // Fixed left navigation with the six entries in the required order.
    QWidget *sidebar = window.findChild<QWidget *>(QStringLiteral("sideBar"));
    QVERIFY(sidebar != nullptr);
    QCOMPARE(sidebar->minimumWidth(), 200);
    QCOMPARE(sidebar->maximumWidth(), 200);
    QCOMPARE(sidebar->width(), 200);
    int previousY = -1;
    for (int i = 0; i < navNames.size(); ++i) {
        QPushButton *button = window.findChild<QPushButton *>(navObjectNames.at(i));
        QVERIFY2(button != nullptr, qPrintable(navObjectNames.at(i)));
        QCOMPARE(button->text(), navNames.at(i));
        QVERIFY(button->isCheckable());
        const int y = button->mapTo(&window, QPoint(0, 0)).y();
        QVERIFY2(y > previousY, qPrintable(navNames.at(i)));
        previousY = y;
        QVERIFY(window.findChild<QWidget *>(pageObjectNames.at(i)) != nullptr);
        QCOMPARE(window.pageTitle(static_cast<MainWindow::Page>(i)), navNames.at(i));
    }

    // Top status bar: MQTT status, online device count, clock. The product
    // name lives in the sidebar only (duplicate top-bar brand was removed).
    QLabel *topMqtt = window.findChild<QLabel *>(QStringLiteral("topMqttLabel"));
    QLabel *topOnline = window.findChild<QLabel *>(QStringLiteral("topOnlineLabel"));
    QLabel *topTime = window.findChild<QLabel *>(QStringLiteral("topTimeLabel"));
    QVERIFY(topMqtt != nullptr && topOnline != nullptr && topTime != nullptr);
    QVERIFY(window.findChild<QLabel *>(QStringLiteral("topBrand")) == nullptr);
    QCOMPARE(topMqtt->text(), QStringLiteral("MQTT：未连接"));
    QCOMPARE(topOnline->text(), QStringLiteral("在线设备：0"));
    const QRegularExpression timePattern(QStringLiteral("^\\d{4}-\\d{2}-\\d{2} \\d{2}:\\d{2}:\\d{2}$"));
    QVERIFY2(timePattern.match(topTime->text()).hasMatch(), qPrintable(topTime->text()));
    QVERIFY(window.findChild<QWidget *>(QStringLiteral("topBar")) != nullptr);
    QVERIFY(window.findChild<QStackedWidget *>(QStringLiteral("pageStack")) != nullptr);

    QStackedWidget *stack = window.findChild<QStackedWidget *>(QStringLiteral("pageStack"));
    for (int i = 0; i < navNames.size(); ++i) {
        QPushButton *button = window.findChild<QPushButton *>(navObjectNames.at(i));
        QVERIFY(button != nullptr);
        QTest::mouseClick(button, Qt::LeftButton);
        QCoreApplication::processEvents();
        QCOMPARE(window.currentPage(), static_cast<MainWindow::Page>(i));
        QCOMPARE(stack->currentIndex(), i);
        QVERIFY(button->isChecked());
        QWidget *page = window.findChild<QWidget *>(pageObjectNames.at(i));
        QVERIFY(page != nullptr);
        QLabel *pageTitle = page->findChild<QLabel *>(QStringLiteral("pageTitle"));
        QVERIFY(pageTitle != nullptr);
        QCOMPARE(pageTitle->text(), navNames.at(i));
        for (int j = 0; j < navNames.size(); ++j) {
            if (j != i) {
                QPushButton *other = window.findChild<QPushButton *>(navObjectNames.at(j));
                QVERIFY(other != nullptr);
                QVERIFY(!other->isChecked());
            }
        }
    }

    // Direct navigation and invalid index handling.
    window.showPage(MainWindow::Page::Plants);
    QCOMPARE(window.currentPage(), MainWindow::Page::Plants);
    window.showPage(static_cast<MainWindow::Page>(99));
    QCOMPARE(window.currentPage(), MainWindow::Page::Plants);

    // System settings page exposes broker configuration fields.
    window.showPage(MainWindow::Page::Settings);
    QCOMPARE(window.findChild<QLineEdit *>(QStringLiteral("mqttHostEdit"))->text(),
             QStringLiteral("127.0.0.1"));
    window.setBrokerDefaults(QStringLiteral("10.0.0.8"), 1884, QStringLiteral("plantcare-ui-test"));
    QCOMPARE(window.findChild<QLineEdit *>(QStringLiteral("mqttHostEdit"))->text(),
             QStringLiteral("10.0.0.8"));
    QCOMPARE(window.findChild<QSpinBox *>(QStringLiteral("mqttPortSpin"))->value(), 1884);
    QCOMPARE(window.findChild<QLineEdit *>(QStringLiteral("mqttClientIdEdit"))->text(),
             QStringLiteral("plantcare-ui-test"));
    QVERIFY(window.findChild<QWidget *>(QStringLiteral("mqttLogView")) != nullptr);

    // Startup database lines were buffered and replayed into the log file so
    // the database path and initialization result are locatable on disk.
    QFile logFile(logPath);
    QVERIFY(logFile.open(QIODevice::ReadOnly | QIODevice::Text));
    const QString logText = QString::fromUtf8(logFile.readAll());
    logFile.close();
    QVERIFY2(logText.contains(QStringLiteral("数据库已就绪")), qPrintable(logText.left(400)));
    QVERIFY(logText.contains(QFileInfo(dbPath).fileName()));
    QVERIFY(logText.contains(QStringLiteral("schema v3")));
    QVERIFY(logText.contains(QStringLiteral("已加载植物档案 0 份")));
}

void TestApp::mainWindowDeviceUpdatesAndSimulation()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString dbPath = dir.filePath(QStringLiteral("simulation.db"));
    MainWindow window(dbPath);
    window.show();
    QTest::qWait(30);
    QVERIFY2(window.databaseReady(), qPrintable(window.databaseInitError()));
    DeviceStatusManager *manager = window.deviceStatusManager();
    QVERIFY(manager != nullptr);
    QVERIFY(window.mqttClient() != nullptr);
    QVERIFY(window.telemetryRepository() != nullptr);
    FakeIrrigationPublisher fakePublisher;
    window.setIrrigationPublisherForTest(&fakePublisher);

    // Simulation telemetry: all four fields; soil moisture is explicitly simulated.
    QJsonObject simPayload;
    simPayload.insert(QStringLiteral("temperature"), 25.0);
    simPayload.insert(QStringLiteral("air_humidity"), 60.0);
    simPayload.insert(QStringLiteral("light"), 500);
    simPayload.insert(QStringLiteral("soil_moisture"), 32.5);
    QVERIFY(manager->applyMessage(makeTelemetry(QStringLiteral("PLANT_SIM_001"),
                                                MqttSource::Simulation, 1, 1798272000,
                                                simPayload)));
    QCoreApplication::processEvents();

    QCOMPARE(labelText(&window, QStringLiteral("homeTempValue")), QStringLiteral("25.0 ℃"));
    QCOMPARE(labelText(&window, QStringLiteral("homeAirValue")), QStringLiteral("60.0 %RH"));
    QCOMPARE(labelText(&window, QStringLiteral("homeLightValue")), QStringLiteral("500 lx"));
    QCOMPARE(labelText(&window, QStringLiteral("homeSoilValue")), QStringLiteral("32.5 %"));
    QVERIFY(labelText(&window, QStringLiteral("homeSoilSource")).contains(QStringLiteral("模拟数据")));
    QVERIFY(labelText(&window, QStringLiteral("homeSoilSource")).contains(QStringLiteral("PLANT_SIM_001")));
    QVERIFY(!labelText(&window, QStringLiteral("homeSoilSource")).contains(QStringLiteral("无真实土壤湿度传感器")));
    QVERIFY(labelText(&window, QStringLiteral("homeTempSource")).contains(QStringLiteral("模拟数据")));

    QCOMPARE(labelText(&window, QStringLiteral("envTempValue")), QStringLiteral("25.0 ℃"));
    QCOMPARE(labelText(&window, QStringLiteral("envAirValue")), QStringLiteral("60.0 %RH"));
    QCOMPARE(labelText(&window, QStringLiteral("envLightValue")), QStringLiteral("500 lx"));
    QCOMPARE(labelText(&window, QStringLiteral("envSoilValue")), QStringLiteral("32.5 %"));
    QVERIFY(labelText(&window, QStringLiteral("envSoilSource")).contains(QStringLiteral("模拟数据")));

    QTableWidget *recordTable = window.findChild<QTableWidget *>(QStringLiteral("environmentRecordTable"));
    QVERIFY(recordTable != nullptr);
    QCOMPARE(recordTable->rowCount(), 1);
    QVERIFY(cellText(recordTable, 0, 2).contains(QStringLiteral("simulation")));
    QVERIFY(cellText(recordTable, 0, 2).contains(QStringLiteral("模拟")));
    QCOMPARE(cellText(recordTable, 0, 6), QStringLiteral("32.5 %"));
    QVERIFY(window.findChild<QLabel *>(QStringLiteral("environmentRecordCount"))->text()
                .contains(QStringLiteral("共 1 条")));

    // The accepted telemetry was written to SQLite with original identity.
    {
        const TelemetryQueryResult stored =
            window.telemetryRepository()->query(TelemetryQuery());
        QVERIFY2(stored.ok, qPrintable(stored.error));
        QCOMPARE(stored.totalCount, 1);
        QCOMPARE(stored.records.size(), 1);
        const TelemetryRecord &record = stored.records.at(0);
        QCOMPARE(record.deviceId, QStringLiteral("PLANT_SIM_001"));
        QVERIFY(record.source == MqttSource::Simulation);
        QCOMPARE(record.seq, qint64(1));
        QCOMPARE(record.timestamp, qint64(1798272000));
        QVERIFY(record.hasTemperature && record.hasAirHumidity && record.hasLight
                && record.hasSoilMoisture);
        QCOMPARE(record.temperature, 25.0);
        QCOMPARE(record.soilMoisture, 32.5);
    }

    QCOMPARE(labelText(&window, QStringLiteral("irrigationSoilValue")), QStringLiteral("32.5 %"));
    QVERIFY(labelText(&window, QStringLiteral("irrigationSoilSource")).contains(QStringLiteral("模拟数据")));
    QVERIFY(!labelText(&window, QStringLiteral("irrigationSoilValue")).contains(QStringLiteral("%RH")));

    // Online status only comes from status/heartbeat; soil stays simulated.
    QVERIFY(manager->applyMessage(makeStatus(QStringLiteral("PLANT_SIM_001"),
                                             MqttSource::Simulation, 2, 1798272065, true)));
    QCoreApplication::processEvents();
    QCOMPARE(labelText(&window, QStringLiteral("topOnlineLabel")), QStringLiteral("在线设备：1"));

    // Hardware telemetry: temperature/air_humidity/light only, no soil_moisture.
    QJsonObject hardwarePayload;
    hardwarePayload.insert(QStringLiteral("temperature"), 26.5);
    hardwarePayload.insert(QStringLiteral("air_humidity"), 65.2);
    hardwarePayload.insert(QStringLiteral("light"), 720);
    QVERIFY(manager->applyMessage(makeTelemetry(QStringLiteral("PLANT_HW_001"),
                                                MqttSource::Hardware, 1, 1798272100,
                                                hardwarePayload)));
    QVERIFY(manager->applyMessage(makeHeartbeat(QStringLiteral("PLANT_HW_001"),
                                                MqttSource::Hardware, 2, 1798272101)));
    QCoreApplication::processEvents();
    QCOMPARE(labelText(&window, QStringLiteral("topOnlineLabel")), QStringLiteral("在线设备：2"));

    // Hardware telemetry is persisted with soil_moisture as SQL NULL; the
    // history table reloads newest-first and shows a separate placeholder.
    QCOMPARE(recordTable->rowCount(), 2);
    QCOMPARE(cellText(recordTable, 0, 1), QStringLiteral("PLANT_HW_001"));
    QVERIFY(cellText(recordTable, 0, 2).contains(QStringLiteral("hardware")));
    QCOMPARE(cellText(recordTable, 0, 6), QStringLiteral("—"));
    QCOMPARE(cellText(recordTable, 1, 1), QStringLiteral("PLANT_SIM_001"));
    QCOMPARE(cellText(recordTable, 1, 6), QStringLiteral("32.5 %"));
    QVERIFY(window.findChild<QLabel *>(QStringLiteral("environmentRecordCount"))->text()
                .contains(QStringLiteral("共 2 条")));
    {
        const TelemetryQueryResult stored =
            window.telemetryRepository()->query(TelemetryQuery());
        QVERIFY2(stored.ok, qPrintable(stored.error));
        QCOMPARE(stored.totalCount, 2);
        bool sawHardware = false;
        bool sawSimulation = false;
        for (const TelemetryRecord &record : stored.records) {
            if (record.deviceId == QStringLiteral("PLANT_HW_001")) {
                sawHardware = true;
                QVERIFY(record.source == MqttSource::Hardware);
                QCOMPARE(record.seq, qint64(1));
                QCOMPARE(record.timestamp, qint64(1798272100));
                QVERIFY(!record.hasSoilMoisture);
            } else if (record.deviceId == QStringLiteral("PLANT_SIM_001")) {
                sawSimulation = true;
                QVERIFY(record.source == MqttSource::Simulation);
                QVERIFY(record.hasSoilMoisture);
            }
        }
        QVERIFY(sawHardware && sawSimulation);
    }

    // Latest per-field values never cross sensor fields: hardware has no soil
    // moisture, so soil moisture remains the independent simulated 32.5 %.
    QCOMPARE(labelText(&window, QStringLiteral("envTempValue")), QStringLiteral("26.5 ℃"));
    QCOMPARE(labelText(&window, QStringLiteral("envAirValue")), QStringLiteral("65.2 %RH"));
    QCOMPARE(labelText(&window, QStringLiteral("envLightValue")), QStringLiteral("720 lx"));
    QCOMPARE(labelText(&window, QStringLiteral("envSoilValue")), QStringLiteral("32.5 %"));
    QVERIFY(labelText(&window, QStringLiteral("envTempSource")).contains(QStringLiteral("实测硬件")));
    QVERIFY(labelText(&window, QStringLiteral("envSoilSource")).contains(QStringLiteral("PLANT_SIM_001")));

    QTableWidget *deviceTable = window.findChild<QTableWidget *>(QStringLiteral("deviceTable"));
    QVERIFY(deviceTable != nullptr);
    QCOMPARE(deviceTable->rowCount(), 2);
    // Sorted by device_id: PLANT_HW_001 first.
    QCOMPARE(cellText(deviceTable, 0, 0), QStringLiteral("PLANT_HW_001"));
    QCOMPARE(cellText(deviceTable, 0, 1), QStringLiteral("真实硬件"));
    QCOMPARE(cellText(deviceTable, 0, 2), QStringLiteral("在线"));
    QCOMPARE(cellText(deviceTable, 0, 3), QStringLiteral("26.5 ℃"));
    QCOMPARE(cellText(deviceTable, 0, 4), QStringLiteral("65.2 %RH"));
    QCOMPARE(cellText(deviceTable, 0, 5), QStringLiteral("720 lx"));
    QCOMPARE(cellText(deviceTable, 0, 6), QStringLiteral("暂无数据"));
    QVERIFY(!cellText(deviceTable, 0, 6).contains(QStringLiteral("65.2")));
    QCOMPARE(cellText(deviceTable, 0, 7), QStringLiteral("2"));
    QCOMPARE(cellText(deviceTable, 0, 10), QStringLiteral("heartbeat"));
    QCOMPARE(cellText(deviceTable, 1, 0), QStringLiteral("PLANT_SIM_001"));
    QCOMPARE(cellText(deviceTable, 1, 1), QStringLiteral("模拟设备"));
    QCOMPARE(cellText(deviceTable, 1, 2), QStringLiteral("在线"));
    QCOMPARE(cellText(deviceTable, 1, 6), QStringLiteral("32.5 %"));
    QCOMPARE(cellText(deviceTable, 1, 10), QStringLiteral("status"));
    QVERIFY(window.findChild<QLabel *>(QStringLiteral("deviceSummaryLabel"))->text()
                .contains(QStringLiteral("在线 2 / 共 2 台")));
    QVERIFY(deviceTable->rowCount() == 2);

    QTableWidget *homeDeviceTable = window.findChild<QTableWidget *>(QStringLiteral("homeDeviceTable"));
    QVERIFY(homeDeviceTable != nullptr);
    QCOMPARE(homeDeviceTable->rowCount(), 2);
    QCOMPARE(labelText(&window, QStringLiteral("homeOnlineValue")), QStringLiteral("2"));

    // A message routed through the parsed-message slot records recent alarms
    // and still uses DeviceStatusManager for state.
    MqttMessage alarm;
    alarm.deviceId = QStringLiteral("PLANT_SIM_001");
    alarm.type = MqttMessageType::Alarm;
    alarm.source = MqttSource::Simulation;
    alarm.seq = 3;
    alarm.timestamp = 1798272200;
    QJsonObject alarmPayload;
    alarmPayload.insert(QStringLiteral("level"), QStringLiteral("warning"));
    alarmPayload.insert(QStringLiteral("message"), QStringLiteral("模拟土壤湿度过低"));
    alarm.payload = alarmPayload;
    QVERIFY(QMetaObject::invokeMethod(&window, "onMessageParsed", Qt::DirectConnection,
                                      Q_ARG(PlantCare::MqttMessage, alarm)));
    QCoreApplication::processEvents();
    QTableWidget *alarmTable = window.findChild<QTableWidget *>(QStringLiteral("homeAlarmTable"));
    QVERIFY(alarmTable != nullptr);
    QCOMPARE(alarmTable->rowCount(), 1);
    QCOMPARE(cellText(alarmTable, 0, 1), QStringLiteral("PLANT_SIM_001"));
    QCOMPARE(cellText(alarmTable, 0, 2), QStringLiteral("warning"));
    QCOMPARE(cellText(alarmTable, 0, 3), QStringLiteral("模拟土壤湿度过低"));
    QVERIFY(window.findChild<QLabel *>(QStringLiteral("homeAlarmEmptyLabel"))->isHidden());
    QCOMPARE(cellText(deviceTable, 1, 10), QStringLiteral("alarm"));
    QVERIFY(window.findChild<QPlainTextEdit *>(QStringLiteral("mqttLogView"))
                ->toPlainText().contains(QStringLiteral("外部 MQTT 告警")));
    QVERIFY(window.findChild<QPlainTextEdit *>(QStringLiteral("mqttLogView"))
                ->toPlainText().contains(QStringLiteral("模拟土壤湿度过低")));
    QVERIFY(window.findChild<QPlainTextEdit *>(QStringLiteral("mqttLogView"))
                ->toPlainText().contains(QStringLiteral("告警记录已写入 SQLite")));
    {
        QVector<AlarmRecord> persistedAlarms;
        QString alarmError;
        QVERIFY2(window.alarmRepository()->loadRecent(10, &persistedAlarms, &alarmError),
                 qPrintable(alarmError));
        QCOMPARE(persistedAlarms.size(), 1);
        const AlarmRecord &persisted = persistedAlarms.at(0);
        QCOMPARE(persisted.alarmType, QStringLiteral("mqtt_alarm"));
        QCOMPARE(persisted.event, QStringLiteral("triggered"));
        QCOMPARE(persisted.deviceId, QStringLiteral("PLANT_SIM_001"));
        QCOMPARE(persisted.level, QStringLiteral("warning"));
        QCOMPARE(persisted.source, QStringLiteral("simulation"));
        QCOMPARE(persisted.message, QStringLiteral("模拟土壤湿度过低"));
        QVERIFY(!persisted.hasSoilMoisture);
        QVERIFY(!persisted.hasThreshold);
    }

    // Stale sequence numbers and invalid field values are never persisted:
    // stale messages never reach deviceStateChanged, and records rejected by
    // the telemetry repository leave the stored history unchanged.
    QVERIFY(!manager->applyMessage(makeTelemetry(QStringLiteral("PLANT_SIM_001"),
                                                 MqttSource::Simulation, 1, 1798273000,
                                                 simPayload)));
    QJsonObject invalidPayload;
    invalidPayload.insert(QStringLiteral("temperature"), 999.0);
    // DeviceStatusManager accepts payload fields as-is; the telemetry model
    // validation in TelemetryRepository is the layer that rejects them.
    manager->applyMessage(makeTelemetry(QStringLiteral("PLANT_SIM_BAD"),
                                        MqttSource::Simulation, 1, 1798273010,
                                        invalidPayload));
    QCoreApplication::processEvents();
    {
        const TelemetryQueryResult stored =
            window.telemetryRepository()->query(TelemetryQuery());
        QVERIFY2(stored.ok, qPrintable(stored.error));
        QCOMPARE(stored.totalCount, 2);
    }
    QVERIFY(labelText(&window, QStringLiteral("envHistoryStatusLabel"))
                .contains(QStringLiteral("遥测记录写入数据库失败")));
    QVERIFY(window.findChild<QPlainTextEdit *>(QStringLiteral("mqttLogView"))
                ->toPlainText().contains(QStringLiteral("遥测记录写入数据库失败")));

    // ---- MQTT irrigation control loop through the real page/service path ----
    // Publish success is not execution success: the command goes to the
    // injected command publisher (not the real MQTT client), the page waits for
    // ACK, then the simulated duration completes and the record is persisted.
    window.showPage(MainWindow::Page::Irrigation);
    QCoreApplication::processEvents();
    QComboBox *irrigationDeviceCombo = window.findChild<QComboBox *>(
        QStringLiteral("irrigationDeviceCombo"));
    QSpinBox *irrigationDurationSpin = window.findChild<QSpinBox *>(
        QStringLiteral("irrigationDurationSpin"));
    QPushButton *irrigationStartButton = window.findChild<QPushButton *>(
        QStringLiteral("irrigationStartButton"));
    QPushButton *irrigationStopButton = window.findChild<QPushButton *>(
        QStringLiteral("irrigationStopButton"));
    QTableWidget *irrigationTable = window.findChild<QTableWidget *>(
        QStringLiteral("irrigationRecordTable"));
    QTableWidget *homeIrrigationTable = window.findChild<QTableWidget *>(
        QStringLiteral("homeIrrigationTable"));
    QVERIFY(irrigationDeviceCombo != nullptr && irrigationDurationSpin != nullptr);
    QVERIFY(irrigationStartButton != nullptr && irrigationStopButton != nullptr);
    QVERIFY(irrigationTable != nullptr && homeIrrigationTable != nullptr);
    QCOMPARE(irrigationTable->columnCount(), 8);
    const int simDeviceIndex = irrigationDeviceCombo->findData(QStringLiteral("PLANT_SIM_001"));
    QVERIFY(simDeviceIndex >= 0);
    irrigationDeviceCombo->setCurrentIndex(simDeviceIndex);
    QCoreApplication::processEvents();
    QCOMPARE(window.irrigationPage()->selectedDeviceId(), QStringLiteral("PLANT_SIM_001"));
    QVERIFY(labelText(&window, QStringLiteral("irrigationDeviceStatusLabel"))
                .contains(QStringLiteral("PLANT_SIM_001")));
    QVERIFY(labelText(&window, QStringLiteral("irrigationDeviceStatusLabel"))
                .contains(QStringLiteral("模拟设备 simulation")));
    QVERIFY(labelText(&window, QStringLiteral("irrigationDeviceStatusLabel"))
                .contains(QStringLiteral("在线")));
    QVERIFY(irrigationStartButton->isEnabled());
    QVERIFY(!irrigationStopButton->isEnabled());

    irrigationDurationSpin->setValue(1);
    QTest::mouseClick(irrigationStartButton, Qt::LeftButton);
    QCoreApplication::processEvents();
    QCOMPARE(fakePublisher.published.size(), 1);
    QCOMPARE(fakePublisher.published.at(0).topic,
             MqttProtocol::commandTopic(QStringLiteral("PLANT_SIM_001")));
    QCOMPARE(fakePublisher.published.at(0).qos, quint8(1));
    PlantCare::CommandParseResult parsedCommand;
    QVERIFY2(parsePublishedCommand(fakePublisher.published.at(0), &parsedCommand),
             qPrintable(parsedCommand.error));
    QCOMPARE(parsedCommand.command.action, QStringLiteral("start"));
    QCOMPARE(parsedCommand.command.mode, QStringLiteral("manual"));
    QCOMPARE(parsedCommand.command.durationSeconds, 1);
    QCOMPARE(parsedCommand.command.seq, qint64(1));
    QVERIFY(parsedCommand.command.source == MqttSource::Simulation);
    IrrigationSession session;
    QVERIFY(window.irrigationControlService()->sessionForDevice(
        QStringLiteral("PLANT_SIM_001"), &session));
    QCOMPARE(parsedCommand.command.commandId, session.startCommandId);
    QCOMPARE(session.state, IrrigationCommandState::WaitingAck);
    QVERIFY(labelText(&window, QStringLiteral("irrigationStateLabel"))
                .contains(QStringLiteral("等待应答")));
    QVERIFY(labelText(&window, QStringLiteral("irrigationResultLabel"))
                .contains(QStringLiteral("等待")));
    QVERIFY(labelText(&window, QStringLiteral("irrigationSessionDetailLabel"))
                .contains(session.startCommandId));
    QVERIFY(!irrigationStopButton->isEnabled());
    // Command published only: not successful, no record yet.
    QCOMPARE(irrigationTable->rowCount(), 0);
    QCOMPARE(homeIrrigationTable->rowCount(), 0);
    QVERIFY(window.mqttClient()->state() == MqttClient::ConnectionState::Disconnected);

    // Matching ACK success -> Executing (still no record until duration ends).
    injectParsedMessage(&window, makeAckMessage(QStringLiteral("PLANT_SIM_001"),
                                                session.startCommandId,
                                                QStringLiteral("success"),
                                                QStringLiteral("模拟水泵已启动（仅模拟）"),
                                                4, 1798273100));
    QCoreApplication::processEvents();
    QVERIFY(window.irrigationControlService()->sessionForDevice(
        QStringLiteral("PLANT_SIM_001"), &session));
    QCOMPARE(session.state, IrrigationCommandState::Executing);
    QVERIFY(labelText(&window, QStringLiteral("irrigationStateLabel"))
                .contains(QStringLiteral("执行中")));
    QVERIFY(irrigationStopButton->isEnabled());
    QCOMPARE(irrigationTable->rowCount(), 0);

    // Simulated duration (1 s) completes -> Succeeded, SQLite record + home row.
    QTRY_COMPARE_WITH_TIMEOUT(irrigationTable->rowCount(), 1, 3000);
    QVERIFY(window.irrigationControlService()->sessionForDevice(
        QStringLiteral("PLANT_SIM_001"), &session));
    QCOMPARE(session.state, IrrigationCommandState::Succeeded);
    QVERIFY(labelText(&window, QStringLiteral("irrigationStateLabel"))
                .contains(QStringLiteral("成功")));
    QVERIFY(labelText(&window, QStringLiteral("irrigationResultLabel"))
                .contains(QStringLiteral("灌溉完成")));
    QCOMPARE(cellText(irrigationTable, 0, 1), QStringLiteral("PLANT_SIM_001"));
    QCOMPARE(cellText(irrigationTable, 0, 2), session.startCommandId);
    QVERIFY(cellText(irrigationTable, 0, 3).contains(QStringLiteral("手动灌溉")));
    QVERIFY(cellText(irrigationTable, 0, 3).contains(QStringLiteral("手动")));
    QCOMPARE(cellText(irrigationTable, 0, 4), QStringLiteral("1 秒"));
    QVERIFY(cellText(irrigationTable, 0, 5).contains(QStringLiteral("执行成功（仅模拟")));
    QCOMPARE(cellText(irrigationTable, 0, 6), QStringLiteral("success"));
    QVERIFY(cellText(irrigationTable, 0, 7).contains(QStringLiteral("simulation")));
    QCOMPARE(homeIrrigationTable->rowCount(), 1);
    QCOMPARE(cellText(homeIrrigationTable, 0, 1), QStringLiteral("PLANT_SIM_001"));
    QVERIFY(cellText(homeIrrigationTable, 0, 2).contains(QStringLiteral("手动灌溉")));
    QVERIFY(cellText(homeIrrigationTable, 0, 3).contains(QStringLiteral("执行成功")));
    QVERIFY(window.findChild<QLabel *>(QStringLiteral("homeIrrigationEmptyLabel"))->isHidden());
    QVERIFY(labelText(&window, QStringLiteral("irrigationHistoryStatusLabel"))
                .contains(QStringLiteral("已写入本地 SQLite")));
    {
        QVector<IrrigationRecord> persistedIrrigation;
        QString irrigationError;
        QVERIFY2(window.irrigationRepository()->loadRecent(10, &persistedIrrigation,
                                                           &irrigationError),
                 qPrintable(irrigationError));
        QCOMPARE(persistedIrrigation.size(), 1);
        const IrrigationRecord &record = persistedIrrigation.at(0);
        QCOMPARE(record.deviceId, QStringLiteral("PLANT_SIM_001"));
        QCOMPARE(record.commandId, session.startCommandId);
        QCOMPARE(record.mode, QStringLiteral("manual"));
        QCOMPARE(record.ackResult, QStringLiteral("success"));
        QCOMPARE(record.source, QStringLiteral("simulation"));
        QVERIFY(record.hasDuration);
        QCOMPARE(record.durationSeconds, 1);
        QVERIFY(record.triggerType.contains(QStringLiteral("模拟")));
        QVERIFY(record.result.contains(QStringLiteral("执行成功（仅模拟")));
        QVERIFY(record.failureReason.isEmpty());
    }
    QVERIFY(window.findChild<QPlainTextEdit *>(QStringLiteral("mqttLogView"))
                ->toPlainText().contains(QStringLiteral("收到匹配 ACK")));
    QVERIFY(window.findChild<QPlainTextEdit *>(QStringLiteral("mqttLogView"))
                ->toPlainText().contains(QStringLiteral("灌溉记录已写入 SQLite")));

    // Manual stop: the stop button publishes a stop command and only an ACK
    // confirms the stop; a second record is persisted with ack=success.
    const QString firstCommandId = session.startCommandId;
    irrigationDurationSpin->setValue(5);
    QTest::mouseClick(irrigationStartButton, Qt::LeftButton);
    QCoreApplication::processEvents();
    QCOMPARE(fakePublisher.published.size(), 2);
    PlantCare::CommandParseResult secondStart;
    QVERIFY2(parsePublishedCommand(fakePublisher.published.at(1), &secondStart),
             qPrintable(secondStart.error));
    QCOMPARE(secondStart.command.action, QStringLiteral("start"));
    QCOMPARE(secondStart.command.durationSeconds, 5);
    QCOMPARE(secondStart.command.seq, qint64(2));
    QVERIFY(window.irrigationControlService()->sessionForDevice(
        QStringLiteral("PLANT_SIM_001"), &session));
    QCOMPARE(session.state, IrrigationCommandState::WaitingAck);
    QVERIFY(!irrigationStopButton->isEnabled());
    injectParsedMessage(&window, makeAckMessage(QStringLiteral("PLANT_SIM_001"),
                                                secondStart.command.commandId,
                                                QStringLiteral("success"),
                                                QStringLiteral("模拟水泵已启动（仅模拟）"),
                                                5, 1798273200));
    QCoreApplication::processEvents();
    QVERIFY(window.irrigationControlService()->sessionForDevice(
        QStringLiteral("PLANT_SIM_001"), &session));
    QCOMPARE(session.state, IrrigationCommandState::Executing);
    QVERIFY(irrigationStopButton->isEnabled());
    QTest::mouseClick(irrigationStopButton, Qt::LeftButton);
    QCoreApplication::processEvents();
    QCOMPARE(fakePublisher.published.size(), 3);
    PlantCare::CommandParseResult stopCommand;
    QVERIFY2(parsePublishedCommand(fakePublisher.published.at(2), &stopCommand),
             qPrintable(stopCommand.error));
    QCOMPARE(stopCommand.command.action, QStringLiteral("stop"));
    QCOMPARE(stopCommand.command.durationSeconds, 0);
    QCOMPARE(stopCommand.command.mode, QStringLiteral("manual"));
    QCOMPARE(stopCommand.command.seq, qint64(3));
    QVERIFY(window.irrigationControlService()->sessionForDevice(
        QStringLiteral("PLANT_SIM_001"), &session));
    QCOMPARE(session.state, IrrigationCommandState::WaitingAck);
    QVERIFY(session.activeAction == IrrigationAction::Stop);
    QCOMPARE(session.activeCommandId, stopCommand.command.commandId);
    QVERIFY(!irrigationStopButton->isEnabled());
    QVERIFY(labelText(&window, QStringLiteral("irrigationStateLabel"))
                .contains(QStringLiteral("等待应答")));
    QCOMPARE(irrigationTable->rowCount(), 1); // not stopped until ACK arrives
    injectParsedMessage(&window, makeAckMessage(QStringLiteral("PLANT_SIM_001"),
                                                stopCommand.command.commandId,
                                                QStringLiteral("success"),
                                                QStringLiteral("模拟水泵已停止（仅模拟）"),
                                                6, 1798273201));
    QCoreApplication::processEvents();
    QVERIFY(window.irrigationControlService()->sessionForDevice(
        QStringLiteral("PLANT_SIM_001"), &session));
    QCOMPARE(session.state, IrrigationCommandState::Succeeded);
    QVERIFY(labelText(&window, QStringLiteral("irrigationStateLabel"))
                .contains(QStringLiteral("成功")));
    QVERIFY(labelText(&window, QStringLiteral("irrigationResultLabel"))
                .contains(QStringLiteral("已停止")));
    QCOMPARE(irrigationTable->rowCount(), 2);
    QCOMPARE(cellText(irrigationTable, 0, 2), stopCommand.command.commandId);
    QCOMPARE(cellText(irrigationTable, 0, 6), QStringLiteral("success"));
    QVERIFY(cellText(irrigationTable, 0, 5).contains(QStringLiteral("已停止")));
    QVERIFY(cellText(irrigationTable, 0, 5).contains(QStringLiteral("模拟")));
    QCOMPARE(homeIrrigationTable->rowCount(), 2);
    {
        QVector<IrrigationRecord> persistedIrrigation;
        QString irrigationError;
        QVERIFY2(window.irrigationRepository()->loadRecent(10, &persistedIrrigation,
                                                           &irrigationError),
                 qPrintable(irrigationError));
        QCOMPARE(persistedIrrigation.size(), 2);
        QCOMPARE(persistedIrrigation.at(0).commandId, stopCommand.command.commandId);
        QCOMPARE(persistedIrrigation.at(0).ackResult, QStringLiteral("success"));
        QVERIFY(persistedIrrigation.at(0).result.contains(QStringLiteral("已停止（停止命令 ACK 成功，仅模拟）")));
        QCOMPARE(persistedIrrigation.at(1).commandId, firstCommandId);
    }
    // Real MqttClient was never connected/published; the fake publisher seam
    // handled the command path only.
    QVERIFY(window.mqttClient()->state() == MqttClient::ConnectionState::Disconnected);

    // Plant model changes propagate to the plant page and home overview.
    PlantProfileModel *plantModel = window.plantModel();
    QVERIFY(plantModel != nullptr);
    QString error;
    QVERIFY(plantModel->addPlant(validPlant(), &error));
    QCoreApplication::processEvents();
    QCOMPARE(labelText(&window, QStringLiteral("homePlantValue")), QStringLiteral("1"));
    QVERIFY(labelText(&window, QStringLiteral("homePlantSource")).contains(QStringLiteral("已登记")));
    QVERIFY(window.findChild<QLabel *>(QStringLiteral("homeOverviewLabel")) == nullptr);
    QVERIFY(labelText(&window, QStringLiteral("plantCountLabel")) == QStringLiteral("共 1 份植物档案"));

    // Thresholds edited in System Settings are reflected by MainWindow.
    window.showPage(MainWindow::Page::Settings);
    QDoubleSpinBox *tempMin = window.findChild<QDoubleSpinBox *>(QStringLiteral("thresholdTempMin"));
    QDoubleSpinBox *tempMax = window.findChild<QDoubleSpinBox *>(QStringLiteral("thresholdTempMax"));
    QPushButton *saveThresholds = window.findChild<QPushButton *>(
        QStringLiteral("saveThresholdsButton"));
    QVERIFY(tempMin != nullptr && tempMax != nullptr && saveThresholds != nullptr);
    tempMin->setValue(17.0);
    tempMax->setValue(27.0);
    QTest::mouseClick(saveThresholds, Qt::LeftButton);
    QCoreApplication::processEvents();
    QCOMPARE(window.thresholds().tempMin, 17.0);
    QCOMPARE(window.thresholds().tempMax, 27.0);
    QVERIFY(window.findChild<QPlainTextEdit *>(QStringLiteral("mqttLogView"))
                ->toPlainText().contains(QStringLiteral("基础养护阈值已更新")));
    QVERIFY(window.findChild<QPlainTextEdit *>(QStringLiteral("mqttLogView"))
                ->toPlainText().contains(QStringLiteral("保存到本地数据库")));
    {
        bool found = false;
        QString thresholdError;
        CareThresholds persisted;
        QVERIFY2(window.thresholdRepository()->load(&persisted, &found, &thresholdError),
                 qPrintable(thresholdError));
        QVERIFY(found);
        QCOMPARE(persisted.tempMin, 17.0);
        QCOMPARE(persisted.tempMax, 27.0);
    }
}


void TestApp::environmentPageFiltersAndPaging()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    DatabaseManager database(dir.filePath(QStringLiteral("environment-page.db")));
    QString error;
    QVERIFY2(database.open(&error), qPrintable(error));
    TelemetryRepository repository(&database);

    // 120 simulation records for PLANT_SIM_001 (timestamps 1000..1119 relative
    // to 1798270000) and 10 hardware records for PLANT_HW_001 (500..509).
    QVector<TelemetryRecord> seed;
    for (int i = 0; i < 120; ++i) {
        seed.append(makeSimTelemetryRecord(QStringLiteral("PLANT_SIM_001"), i,
                                           1798270000 + i, 20.0 + (i % 5)));
    }
    for (int i = 0; i < 10; ++i) {
        seed.append(makeHardwareTelemetryRecord(QStringLiteral("PLANT_HW_001"), i,
                                                1798270500 + i));
    }
    QVERIFY2(repository.insertBatch(seed, &error), qPrintable(error));

    EnvironmentPage page(&repository);
    page.show();
    QTest::qWait(20);
    QVERIFY(page.reloadHistory());
    QCOMPARE(page.historyTotalCount(), 130);
    QCOMPARE(page.historyRowCount(), 100); // default page size bounded
    QCOMPARE(page.currentPageLabel(), QStringLiteral("第 1/2 页"));
    QVERIFY(page.recordCountText().contains(QStringLiteral("共 130 条")));
    QVERIFY2(page.historyStatusText().contains(QStringLiteral("查询成功")),
             qPrintable(page.historyStatusText()));

    QTableWidget *table = page.findChild<QTableWidget *>(QStringLiteral("environmentRecordTable"));
    QLabel *countLabel = page.findChild<QLabel *>(QStringLiteral("environmentRecordCount"));
    QLabel *emptyLabel = page.findChild<QLabel *>(QStringLiteral("envHistoryEmptyLabel"));
    QPushButton *queryButton = page.findChild<QPushButton *>(QStringLiteral("envQueryButton"));
    QPushButton *prevButton = page.findChild<QPushButton *>(QStringLiteral("envPrevPageButton"));
    QPushButton *nextButton = page.findChild<QPushButton *>(QStringLiteral("envNextPageButton"));
    QComboBox *deviceCombo = page.findChild<QComboBox *>(QStringLiteral("envDeviceFilterCombo"));
    QComboBox *sourceCombo = page.findChild<QComboBox *>(QStringLiteral("envSourceFilterCombo"));
    QComboBox *sortCombo = page.findChild<QComboBox *>(QStringLiteral("envSortCombo"));
    QComboBox *metricCombo = page.findChild<QComboBox *>(QStringLiteral("envMetricCombo"));
    QCheckBox *startCheck = page.findChild<QCheckBox *>(QStringLiteral("envStartCheck"));
    QCheckBox *endCheck = page.findChild<QCheckBox *>(QStringLiteral("envEndCheck"));
    QDateTimeEdit *startEdit = page.findChild<QDateTimeEdit *>(QStringLiteral("envStartEdit"));
    QDateTimeEdit *endEdit = page.findChild<QDateTimeEdit *>(QStringLiteral("envEndEdit"));
    QVERIFY(table != nullptr && countLabel != nullptr && emptyLabel != nullptr);
    QVERIFY(queryButton != nullptr && prevButton != nullptr && nextButton != nullptr);
    QVERIFY(deviceCombo != nullptr && sourceCombo != nullptr && sortCombo != nullptr);
    QVERIFY(metricCombo != nullptr && startCheck != nullptr && endCheck != nullptr);
    QVERIFY(startEdit != nullptr && endEdit != nullptr);

    // Default order is newest first; the newest records are hardware records.
    QCOMPARE(cellText(table, 0, 1), QStringLiteral("PLANT_HW_001"));
    QVERIFY(cellText(table, 0, 2).contains(QStringLiteral("hardware")));
    QCOMPARE(cellText(table, 0, 6), QStringLiteral("—"));
    QVERIFY(emptyLabel->isHidden());

    // Pagination: next page holds the remaining 30 rows.
    QTest::mouseClick(nextButton, Qt::LeftButton);
    QCoreApplication::processEvents();
    QCOMPARE(page.historyRowCount(), 30);
    QCOMPARE(page.currentPageLabel(), QStringLiteral("第 2/2 页"));
    QVERIFY(prevButton->isEnabled());
    QVERIFY(!nextButton->isEnabled());
    QCOMPARE(cellText(table, 29, 1), QStringLiteral("PLANT_SIM_001"));
    QTest::mouseClick(prevButton, Qt::LeftButton);
    QCoreApplication::processEvents();
    QCOMPARE(page.historyRowCount(), 100);
    QCOMPARE(page.currentPageLabel(), QStringLiteral("第 1/2 页"));

    // Device filter: hardware device appears in the device combo and returns 10 rows.
    const int hardwareIndex = deviceCombo->findData(QStringLiteral("PLANT_HW_001"));
    QVERIFY(hardwareIndex > 0);
    deviceCombo->setCurrentIndex(hardwareIndex);
    QTest::mouseClick(queryButton, Qt::LeftButton);
    QCoreApplication::processEvents();
    QCOMPARE(page.historyTotalCount(), 10);
    QCOMPARE(page.historyRowCount(), 10);
    QCOMPARE(cellText(table, 0, 1), QStringLiteral("PLANT_HW_001"));
    QVERIFY(cellText(table, 0, 2).contains(QStringLiteral("hardware")));
    QCOMPARE(cellText(table, 0, 6), QStringLiteral("—"));
    QVERIFY(countLabel->text().contains(QStringLiteral("共 10 条")));
    QVERIFY(page.trendPointCount() == 10); // temperature exists for hardware records

    // Soil moisture trend uses only records where the field is present: the
    // 10 hardware rows are NULL and must not be plotted as 0.
    metricCombo->setCurrentIndex(3);
    QCoreApplication::processEvents();
    QCOMPARE(page.trendPointCount(), 0);

    // Source filter + device reset + ascending order.
    deviceCombo->setCurrentIndex(0);
    sourceCombo->setCurrentIndex(sourceCombo->findData(
        static_cast<int>(TelemetrySourceFilter::Hardware)));
    sortCombo->setCurrentIndex(1); // ascending
    metricCombo->setCurrentIndex(0);
    QTest::mouseClick(queryButton, Qt::LeftButton);
    QCoreApplication::processEvents();
    QCOMPARE(page.historyTotalCount(), 10);
    QCOMPARE(cellText(table, 0, 1), QStringLiteral("PLANT_HW_001"));
    QVERIFY(cellText(table, 0, 0) < cellText(table, 9, 0)); // earliest first
    QVERIFY(page.trendPointCount() == 10);

    // Simulation source filter gives 120 records (page 1 = 100 rows).
    sourceCombo->setCurrentIndex(sourceCombo->findData(
        static_cast<int>(TelemetrySourceFilter::Simulation)));
    sortCombo->setCurrentIndex(0); // descending
    QTest::mouseClick(queryButton, Qt::LeftButton);
    QCoreApplication::processEvents();
    QCOMPARE(page.historyTotalCount(), 120);
    QCOMPARE(page.historyRowCount(), 100);
    QCOMPARE(cellText(table, 0, 1), QStringLiteral("PLANT_SIM_001"));
    QVERIFY(cellText(table, 0, 2).contains(QStringLiteral("simulation")));

    // Inclusive time range in ascending order: 6 records.
    deviceCombo->setCurrentIndex(0);
    sourceCombo->setCurrentIndex(0);
    sortCombo->setCurrentIndex(1);
    startEdit->setDateTime(QDateTime::fromSecsSinceEpoch(1798270100));
    endEdit->setDateTime(QDateTime::fromSecsSinceEpoch(1798270105));
    startCheck->setChecked(true);
    endCheck->setChecked(true);
    QTest::mouseClick(queryButton, Qt::LeftButton);
    QCoreApplication::processEvents();
    QCOMPARE(page.historyTotalCount(), 6);
    QCOMPARE(page.historyRowCount(), 6);
    QVERIFY(cellText(table, 0, 0) < cellText(table, 5, 0));

    // Empty range: explicit Chinese empty state, no rows, no trend points.
    startEdit->setDateTime(QDateTime::fromSecsSinceEpoch(1898270000));
    endEdit->setDateTime(QDateTime::fromSecsSinceEpoch(1898270100));
    QTest::mouseClick(queryButton, Qt::LeftButton);
    QCoreApplication::processEvents();
    QCOMPARE(page.historyTotalCount(), 0);
    QCOMPARE(page.historyRowCount(), 0);
    QVERIFY(!emptyLabel->isHidden());
    QVERIFY(page.emptyStateText().contains(QStringLiteral("暂无遥测历史记录")));
    QCOMPARE(page.trendPointCount(), 0);
    QVERIFY(page.currentPageLabel() == QStringLiteral("第 1/1 页"));
    QVERIFY(!prevButton->isEnabled() && !nextButton->isEnabled());

    // Reset filters: trend plots all 130 points for temperature, and 120 for
    // soil moisture (hardware rows have no soil moisture value).
    startCheck->setChecked(false);
    endCheck->setChecked(false);
    sortCombo->setCurrentIndex(0);
    metricCombo->setCurrentIndex(0);
    QTest::mouseClick(queryButton, Qt::LeftButton);
    QCoreApplication::processEvents();
    QCOMPARE(page.historyTotalCount(), 130);
    QCOMPARE(page.trendPointCount(), 130);
    metricCombo->setCurrentIndex(3);
    QCoreApplication::processEvents();
    QCOMPARE(page.trendPointCount(), 120);

    // Database failure: explicit error status and cleared table, never a silent
    // empty "success".
    database.close();
    QVERIFY(!page.reloadHistory());
    QCOMPARE(page.historyRowCount(), 0);
    QVERIFY2(page.historyStatusText().contains(QStringLiteral("查询遥测记录失败")),
             qPrintable(page.historyStatusText()));
    QVERIFY(page.historyStatusText().contains(QStringLiteral("数据库尚未打开")));
    QVERIFY(page.recordCountText().contains(QStringLiteral("查询失败")));
    QVERIFY(!emptyLabel->isHidden());
    QCOMPARE(page.trendPointCount(), 0);
}

void TestApp::mainWindowRestartRecovery()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString dbPath = dir.filePath(QStringLiteral("restart.db"));

    // ---- first run: create all four kinds of persisted data ----
    {
        FakeIrrigationPublisher fakePublisher;
        MainWindow window(dbPath);
        window.setIrrigationPublisherForTest(&fakePublisher);
        window.show();
        QTest::qWait(30);
        QVERIFY2(window.databaseReady(), qPrintable(window.databaseInitError()));

        DeviceStatusManager *manager = window.deviceStatusManager();
        QJsonObject simPayload;
        simPayload.insert(QStringLiteral("temperature"), 24.5);
        simPayload.insert(QStringLiteral("air_humidity"), 58.0);
        simPayload.insert(QStringLiteral("light"), 480);
        simPayload.insert(QStringLiteral("soil_moisture"), 36.0);
        QVERIFY(manager->applyMessage(makeTelemetry(QStringLiteral("PLANT_SIM_001"),
                                                    MqttSource::Simulation, 10, 1798275000,
                                                    simPayload)));
        QJsonObject hardwarePayload;
        hardwarePayload.insert(QStringLiteral("temperature"), 27.0);
        hardwarePayload.insert(QStringLiteral("air_humidity"), 62.0);
        hardwarePayload.insert(QStringLiteral("light"), 810);
        QVERIFY(manager->applyMessage(makeTelemetry(QStringLiteral("PLANT_HW_001"),
                                                    MqttSource::Hardware, 3, 1798275010,
                                                    hardwarePayload)));
        QCoreApplication::processEvents();

        PlantProfileModel *plantModel = window.plantModel();
        QString plantError;
        QVERIFY2(plantModel->addPlant(validPlant(QStringLiteral("绿萝")), &plantError),
                 qPrintable(plantError));
        QVERIFY2(plantModel->addPlant(validPlant(QStringLiteral("虎尾兰")), &plantError),
                 qPrintable(plantError));
        QCOMPARE(plantModel->plantCount(), 2);

        window.showPage(MainWindow::Page::Settings);
        QCoreApplication::processEvents();
        QDoubleSpinBox *tempMin = window.findChild<QDoubleSpinBox *>(
            QStringLiteral("thresholdTempMin"));
        QDoubleSpinBox *tempMax = window.findChild<QDoubleSpinBox *>(
            QStringLiteral("thresholdTempMax"));
        QPushButton *saveThresholds = window.findChild<QPushButton *>(
            QStringLiteral("saveThresholdsButton"));
        QVERIFY(tempMin != nullptr && tempMax != nullptr && saveThresholds != nullptr);
        tempMin->setValue(16.5);
        tempMax->setValue(29.5);
        QTest::mouseClick(saveThresholds, Qt::LeftButton);
        QCoreApplication::processEvents();
        QCOMPARE(window.thresholds().tempMin, 16.5);
        QCOMPARE(window.thresholds().tempMax, 29.5);
        QVERIFY(labelText(&window, QStringLiteral("thresholdStatusLabel"))
                    .contains(QStringLiteral("阈值已保存到本地数据库")));

        // Bring the simulated device online, then run a real manual command +
        // ACK + simulated duration through the irrigation page.
        QVERIFY(manager->applyMessage(makeStatus(QStringLiteral("PLANT_SIM_001"),
                                                 MqttSource::Simulation, 11, 1798275020, true)));
        QVERIFY(manager->applyMessage(makeHeartbeat(QStringLiteral("PLANT_SIM_001"),
                                                    MqttSource::Simulation, 12, 1798275021)));
        QCoreApplication::processEvents();
        window.showPage(MainWindow::Page::Irrigation);
        QCoreApplication::processEvents();
        QComboBox *deviceCombo = window.findChild<QComboBox *>(
            QStringLiteral("irrigationDeviceCombo"));
        QVERIFY(deviceCombo != nullptr);
        const int index = deviceCombo->findData(QStringLiteral("PLANT_SIM_001"));
        QVERIFY(index >= 0);
        deviceCombo->setCurrentIndex(index);
        window.findChild<QSpinBox *>(QStringLiteral("irrigationDurationSpin"))->setValue(1);
        QPushButton *startButton = window.findChild<QPushButton *>(
            QStringLiteral("irrigationStartButton"));
        QVERIFY(startButton != nullptr);
        QTest::mouseClick(startButton, Qt::LeftButton);
        QCoreApplication::processEvents();
        QCOMPARE(fakePublisher.published.size(), 1);
        PlantCare::CommandParseResult parsed;
        QVERIFY2(parsePublishedCommand(fakePublisher.published.at(0), &parsed),
                 qPrintable(parsed.error));
        QCOMPARE(parsed.command.mode, QStringLiteral("manual"));
        QCOMPARE(parsed.command.action, QStringLiteral("start"));
        QCOMPARE(parsed.command.durationSeconds, 1);
        injectParsedMessage(&window, makeAckMessage(QStringLiteral("PLANT_SIM_001"),
                                                    parsed.command.commandId,
                                                    QStringLiteral("success"),
                                                    QStringLiteral("模拟水泵已启动（仅模拟）"),
                                                    13, 1798275030));
        QCoreApplication::processEvents();
        QTableWidget *recordTable = window.findChild<QTableWidget *>(
            QStringLiteral("irrigationRecordTable"));
        QVERIFY(recordTable != nullptr);
        QTRY_COMPARE_WITH_TIMEOUT(recordTable->rowCount(), 1, 3000);
        QVERIFY(labelText(&window, QStringLiteral("irrigationStateLabel"))
                    .contains(QStringLiteral("成功")));
        QCOMPARE(window.findChild<QTableWidget *>(QStringLiteral("environmentRecordTable"))
                     ->rowCount(), 2);
    }

    // ---- second run: fresh process-like window restores all persisted state ----
    {
        MainWindow window(dbPath);
        window.show();
        QTest::qWait(30);
        QVERIFY2(window.databaseReady(), qPrintable(window.databaseInitError()));

        // Plants.
        QCOMPARE(window.plantModel()->plantCount(), 2);
        QCOMPARE(window.plantModel()->plantAt(0).name, QStringLiteral("绿萝"));
        QCOMPARE(window.plantModel()->plantAt(1).name, QStringLiteral("虎尾兰"));
        QCOMPARE(labelText(&window, QStringLiteral("homePlantValue")), QStringLiteral("2"));
        QVERIFY(labelText(&window, QStringLiteral("homePlantSource"))
                    .contains(QStringLiteral("已登记")));
        QCOMPARE(labelText(&window, QStringLiteral("plantCountLabel")),
                 QStringLiteral("共 2 份植物档案"));
        QCOMPARE(window.findChild<QTableView *>(QStringLiteral("plantTableView"))
                     ->model()->rowCount(), 2);

        // Thresholds (persisted custom values, not project defaults).
        QCOMPARE(window.thresholds().tempMin, 16.5);
        QCOMPARE(window.thresholds().tempMax, 29.5);
        QCOMPARE(window.findChild<QDoubleSpinBox *>(QStringLiteral("thresholdTempMin"))->value(),
                 16.5);
        QCOMPARE(window.findChild<QDoubleSpinBox *>(QStringLiteral("thresholdTempMax"))->value(),
                 29.5);
        QVERIFY(labelText(&window, QStringLiteral("thresholdStatusLabel"))
                    .contains(QStringLiteral("已从本地数据库加载")));

        // Telemetry history: newest first, hardware soil placeholders preserved.
        QTableWidget *environmentTable = window.findChild<QTableWidget *>(
            QStringLiteral("environmentRecordTable"));
        QVERIFY(environmentTable != nullptr);
        QCOMPARE(environmentTable->rowCount(), 2);
        QCOMPARE(cellText(environmentTable, 0, 1), QStringLiteral("PLANT_HW_001"));
        QVERIFY(cellText(environmentTable, 0, 2).contains(QStringLiteral("hardware")));
        QCOMPARE(cellText(environmentTable, 0, 6), QStringLiteral("—"));
        QCOMPARE(cellText(environmentTable, 1, 1), QStringLiteral("PLANT_SIM_001"));
        QCOMPARE(cellText(environmentTable, 1, 6), QStringLiteral("36.0 %"));
        QVERIFY(labelText(&window, QStringLiteral("environmentRecordCount"))
                    .contains(QStringLiteral("共 2 条")));
        const TelemetryQueryResult stored = window.telemetryRepository()->query(TelemetryQuery());
        QVERIFY2(stored.ok, qPrintable(stored.error));
        QCOMPARE(stored.totalCount, 2);

        // Irrigation history on both the irrigation page and the home page.
        QCOMPARE(window.findChild<QTableWidget *>(QStringLiteral("irrigationRecordTable"))
                     ->rowCount(), 1);
        QTableWidget *homeIrrigation = window.findChild<QTableWidget *>(
            QStringLiteral("homeIrrigationTable"));
        QVERIFY(homeIrrigation != nullptr);
        QCOMPARE(homeIrrigation->rowCount(), 1);
        QCOMPARE(cellText(homeIrrigation, 0, 1), QStringLiteral("PLANT_SIM_001"));
        QVERIFY(cellText(homeIrrigation, 0, 2).contains(QStringLiteral("手动灌溉")));
        QVERIFY(cellText(homeIrrigation, 0, 3).contains(QStringLiteral("执行成功")));
        QVERIFY(cellText(homeIrrigation, 0, 3).contains(QStringLiteral("模拟")));
        QVERIFY(labelText(&window, QStringLiteral("irrigationHistoryStatusLabel"))
                    .contains(QStringLiteral("已从本地数据库加载 1 条灌溉记录")));
        QTableWidget *restoredIrrigation = window.findChild<QTableWidget *>(
            QStringLiteral("irrigationRecordTable"));
        QVERIFY(restoredIrrigation != nullptr);
        QCOMPARE(restoredIrrigation->columnCount(), 8);
        QCOMPARE(restoredIrrigation->rowCount(), 1);
        QCOMPARE(cellText(restoredIrrigation, 0, 1), QStringLiteral("PLANT_SIM_001"));
        QVERIFY(!cellText(restoredIrrigation, 0, 2).isEmpty());
        QVERIFY(cellText(restoredIrrigation, 0, 3).contains(QStringLiteral("手动灌溉")));
        QCOMPARE(cellText(restoredIrrigation, 0, 4), QStringLiteral("1 秒"));
        QVERIFY(cellText(restoredIrrigation, 0, 5).contains(QStringLiteral("执行成功")));
        QVERIFY(cellText(restoredIrrigation, 0, 5).contains(QStringLiteral("模拟")));
        QCOMPARE(cellText(restoredIrrigation, 0, 6), QStringLiteral("success"));
        QVERIFY(cellText(restoredIrrigation, 0, 7).contains(QStringLiteral("simulation")));
        QVector<IrrigationRecord> irrigationHistory;
        QString irrigationError;
        QVERIFY2(window.irrigationRepository()->loadRecent(10, &irrigationHistory,
                                                           &irrigationError),
                 qPrintable(irrigationError));
        QCOMPARE(irrigationHistory.size(), 1);
        QCOMPARE(irrigationHistory.at(0).source, QStringLiteral("simulation"));
        QCOMPARE(irrigationHistory.at(0).deviceId, QStringLiteral("PLANT_SIM_001"));
        QCOMPARE(irrigationHistory.at(0).mode, QStringLiteral("manual"));
        QCOMPARE(irrigationHistory.at(0).ackResult, QStringLiteral("success"));
        QVERIFY(!irrigationHistory.at(0).commandId.isEmpty());
        QCOMPARE(irrigationHistory.at(0).durationSeconds, 1);
        QVERIFY(irrigationHistory.at(0).result.contains(QStringLiteral("执行成功（仅模拟")));
        // Database reopened as schema v3 and the irrigation history was loaded
        // at startup by the fresh window.
        QCOMPARE(window.databaseManager()->schemaVersion(), 3);
        QVERIFY(labelText(&window, QStringLiteral("irrigationDroughtAlarmLabel")).size() > 0);
    }
}

void TestApp::irrigationAutoPolicyUiDefaults()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    MainWindow window(dir.filePath(QStringLiteral("auto-ui.db")));
    FakeIrrigationPublisher fakePublisher;
    window.setIrrigationPublisherForTest(&fakePublisher);
    window.show();
    QTest::qWait(30);
    QVERIFY2(window.databaseReady(), qPrintable(window.databaseInitError()));
    window.showPage(MainWindow::Page::Irrigation);
    QCoreApplication::processEvents();

    QCheckBox *autoCheck = window.findChild<QCheckBox *>(QStringLiteral("autoIrrigationCheck"));
    QVERIFY(autoCheck != nullptr);
    QVERIFY(!autoCheck->isChecked()); // automatic irrigation is off by default
    QVERIFY(!window.autoIrrigationPolicy()->isEnabled());
    QVERIFY(labelText(&window, QStringLiteral("autoIrrigationStateLabel"))
                .contains(QStringLiteral("已停用")));
    QVERIFY(labelText(&window, QStringLiteral("autoIrrigationStateLabel"))
                .contains(QStringLiteral("默认关闭")));
    QVERIFY(labelText(&window, QStringLiteral("autoIrrigationConfigLabel"))
                .contains(QStringLiteral("仅使用 soil_moisture")));
    QVERIFY(labelText(&window, QStringLiteral("autoIrrigationConfigLabel"))
                .contains(QStringLiteral("单次最大")));
    QVERIFY(labelText(&window, QStringLiteral("autoIrrigationConfigLabel"))
                .contains(QStringLiteral("冷却")));
    QVERIFY(window.mqttClient()->state() == MqttClient::ConnectionState::Disconnected);

    // Bring a simulated device online with fresh low soil moisture.
    DeviceStatusManager *manager = window.deviceStatusManager();
    const QString device = QStringLiteral("PLANT_SIM_AUTO_001");
    const qint64 now = QDateTime::currentSecsSinceEpoch();
    QVERIFY(manager->applyMessage(makeStatus(device, MqttSource::Simulation, 1, now, true)));
    QVERIFY(manager->applyMessage(makeHeartbeat(device, MqttSource::Simulation, 2, now)));
    QJsonObject telemetryPayload;
    telemetryPayload.insert(QStringLiteral("temperature"), 25.0);
    telemetryPayload.insert(QStringLiteral("air_humidity"), 5.0);
    telemetryPayload.insert(QStringLiteral("light"), 100);
    telemetryPayload.insert(QStringLiteral("soil_moisture"), 20.0);
    QVERIFY(manager->applyMessage(makeTelemetry(device, MqttSource::Simulation, 3, now,
                                                telemetryPayload)));
    QCoreApplication::processEvents();
    QComboBox *deviceCombo = window.findChild<QComboBox *>(
        QStringLiteral("irrigationDeviceCombo"));
    QVERIFY(deviceCombo != nullptr);
    const int index = deviceCombo->findData(device);
    QVERIFY(index >= 0);
    deviceCombo->setCurrentIndex(index);
    QCoreApplication::processEvents();
    QTRY_COMPARE(window.autoIrrigationPolicy()->targetDeviceId(), device);
    QTRY_COMPARE(window.alarmMonitor()->targetDeviceId(), device);

    // Still off: no automatic command was issued and no drought alarm was
    // evaluated while MQTT was disconnected.
    QVERIFY(fakePublisher.published.isEmpty());
    QVERIFY(window.irrigationPage()->droughtAlarmText().contains(QStringLiteral("MQTT 未连接")));
    QCOMPARE(window.findChild<QTableWidget *>(QStringLiteral("homeAlarmTable"))->rowCount(), 0);

    // Simulate an established MQTT connection (fake publisher seam): the local
    // drought alarm monitor evaluates the fresh simulated soil_moisture 20%
    // (< 25%) independently of the still-disabled automatic irrigation.
    window.autoIrrigationPolicy()->setBrokerConnected(true);
    window.alarmMonitor()->setBrokerConnected(true);
    QCoreApplication::processEvents();
    QVERIFY(window.alarmMonitor()->isAlarmActive());
    QVERIFY(window.irrigationPage()->droughtAlarmText().contains(QStringLiteral("缺水告警")));
    QVERIFY(window.irrigationPage()->droughtAlarmText().contains(QStringLiteral("仅模拟土壤湿度")));
    QTableWidget *autoAlarmTable = window.findChild<QTableWidget *>(
        QStringLiteral("homeAlarmTable"));
    QCOMPARE(autoAlarmTable->rowCount(), 1);
    QCOMPARE(cellText(autoAlarmTable, 0, 1), device);
    QCOMPARE(cellText(autoAlarmTable, 0, 2), QStringLiteral("warning"));
    QVERIFY(cellText(autoAlarmTable, 0, 3).contains(QStringLiteral("缺水告警")));
    QVERIFY(cellText(autoAlarmTable, 0, 3).contains(QStringLiteral("模拟")));
    QVERIFY(window.findChild<QPlainTextEdit *>(QStringLiteral("mqttLogView"))
                ->toPlainText().contains(QStringLiteral("缺水告警")));
    QVERIFY(window.findChild<QPlainTextEdit *>(QStringLiteral("mqttLogView"))
                ->toPlainText().contains(QStringLiteral("仅模拟土壤湿度")));
    QVERIFY(window.findChild<QPlainTextEdit *>(QStringLiteral("mqttLogView"))
                ->toPlainText().contains(QStringLiteral("告警记录已写入 SQLite")));
    {
        QVector<AlarmRecord> persistedAlarms;
        QString alarmError;
        QVERIFY2(window.alarmRepository()->loadRecent(10, &persistedAlarms, &alarmError),
                 qPrintable(alarmError));
        QCOMPARE(persistedAlarms.size(), 1);
        QCOMPARE(persistedAlarms.at(0).alarmType, QStringLiteral("water_shortage"));
        QCOMPARE(persistedAlarms.at(0).event, QStringLiteral("triggered"));
        QCOMPARE(persistedAlarms.at(0).soilMoisture, 20.0);
        QCOMPARE(persistedAlarms.at(0).threshold, 25.0);
        QCOMPARE(persistedAlarms.at(0).source, QStringLiteral("simulation"));
    }
    QVERIFY(fakePublisher.published.isEmpty()); // alarm alone does not start irrigation
    window.autoIrrigationPolicy()->setAutoDurationSec(2);
    window.irrigationPage()->refreshPolicyDisplay();
    QVERIFY(labelText(&window, QStringLiteral("autoIrrigationConfigLabel"))
                .contains(QStringLiteral("单次自动时长 2 秒")));

    // User enables via the UI switch -> policy evaluates fresh low soil and
    // publishes an automatic start command (QoS 1) via the fake publisher.
    autoCheck->setChecked(true);
    QCoreApplication::processEvents();
    QVERIFY(window.autoIrrigationPolicy()->isEnabled());
    QCOMPARE(fakePublisher.published.size(), 1);
    PlantCare::CommandParseResult parsed;
    QVERIFY2(parsePublishedCommand(fakePublisher.published.at(0), &parsed),
             qPrintable(parsed.error));
    QCOMPARE(parsed.command.action, QStringLiteral("start"));
    QCOMPARE(parsed.command.mode, QStringLiteral("automatic"));
    QCOMPARE(parsed.command.durationSeconds, 2);
    QCOMPARE(parsed.command.deviceId, device);
    QVERIFY(labelText(&window, QStringLiteral("autoIrrigationStateLabel"))
                .contains(QStringLiteral("已触发自动灌溉")));
    QVERIFY(labelText(&window, QStringLiteral("autoIrrigationStateLabel"))
                .contains(QStringLiteral("command_id=")));
    QCOMPARE(window.findChild<QTableWidget *>(QStringLiteral("irrigationRecordTable"))
                 ->rowCount(), 0); // waiting ACK, not successful yet

    // User disables at any time -> policy off and no further commands.
    autoCheck->setChecked(false);
    QCoreApplication::processEvents();
    QVERIFY(!window.autoIrrigationPolicy()->isEnabled());
    QVERIFY(labelText(&window, QStringLiteral("autoIrrigationStateLabel"))
                .contains(QStringLiteral("已停用")));
    QCOMPARE(fakePublisher.published.size(), 1);
}

void TestApp::waterShortageAlarmUiPersistenceAndRecovery()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString dbPath = dir.filePath(QStringLiteral("alarm-ui.db"));
    const QString device = QStringLiteral("PLANT_SIM_ALARM_001");

    // ---- first run: real page/monitor/persistence path triggers the alarm ----
    {
        MainWindow window(dbPath);
        FakeIrrigationPublisher fakePublisher;
        window.setIrrigationPublisherForTest(&fakePublisher);
        window.show();
        QTest::qWait(30);
        QVERIFY2(window.databaseReady(), qPrintable(window.databaseInitError()));
        QCOMPARE(window.databaseManager()->schemaVersion(), 3);
        window.autoIrrigationPolicy()->setBrokerConnected(true);
        window.alarmMonitor()->setBrokerConnected(true);

        DeviceStatusManager *manager = window.deviceStatusManager();
        const qint64 now = QDateTime::currentSecsSinceEpoch();
        QVERIFY(manager->applyMessage(makeStatus(device, MqttSource::Simulation, 1, now, true)));
        QVERIFY(manager->applyMessage(makeHeartbeat(device, MqttSource::Simulation, 2, now)));
        QJsonObject soilPayload;
        soilPayload.insert(QStringLiteral("temperature"), 25.0);
        soilPayload.insert(QStringLiteral("air_humidity"), 62.0);
        soilPayload.insert(QStringLiteral("light"), 480);
        soilPayload.insert(QStringLiteral("soil_moisture"), 18.0);
        QVERIFY(manager->applyMessage(makeTelemetry(device, MqttSource::Simulation, 3, now,
                                                    soilPayload)));
        QCoreApplication::processEvents();
        QTRY_VERIFY(window.alarmMonitor()->isAlarmActive());
        QVERIFY(window.irrigationPage()->droughtAlarmText().contains(QStringLiteral("缺水告警")));
        QVERIFY(window.irrigationPage()->droughtAlarmText().contains(QStringLiteral("18.0%")));
        QVERIFY(window.irrigationPage()->droughtAlarmText().contains(QStringLiteral("25.0%")));
        QVERIFY(window.irrigationPage()->droughtAlarmText().contains(QStringLiteral("70.0%")));
        QVERIFY(window.irrigationPage()->droughtAlarmText().contains(QStringLiteral("仅模拟土壤湿度")));

        QTableWidget *alarmTable = window.findChild<QTableWidget *>(
            QStringLiteral("homeAlarmTable"));
        QVERIFY(alarmTable != nullptr);
        QCOMPARE(alarmTable->rowCount(), 1);
        QCOMPARE(cellText(alarmTable, 0, 1), device);
        QCOMPARE(cellText(alarmTable, 0, 2), QStringLiteral("warning"));
        QVERIFY(cellText(alarmTable, 0, 3).contains(QStringLiteral("缺水告警")));
        QVERIFY(cellText(alarmTable, 0, 3).contains(QStringLiteral("低于下限")));
        QVERIFY(cellText(alarmTable, 0, 3).contains(QStringLiteral("模拟")));
        QVERIFY(window.findChild<QLabel *>(QStringLiteral("homeAlarmEmptyLabel"))->isHidden());
        QVERIFY(window.findChild<QPlainTextEdit *>(QStringLiteral("mqttLogView"))
                    ->toPlainText().contains(QStringLiteral("缺水告警")));
        QVERIFY(window.findChild<QPlainTextEdit *>(QStringLiteral("mqttLogView"))
                    ->toPlainText().contains(QStringLiteral("告警记录已写入 SQLite")));

        QVector<AlarmRecord> persisted;
        QString alarmError;
        QVERIFY2(window.alarmRepository()->loadRecent(10, &persisted, &alarmError),
                 qPrintable(alarmError));
        QCOMPARE(persisted.size(), 1);
        const AlarmRecord &record = persisted.at(0);
        QVERIFY(record.id > 0);
        QCOMPARE(record.deviceId, device);
        QCOMPARE(record.alarmType, QStringLiteral("water_shortage"));
        QCOMPARE(record.event, QStringLiteral("triggered"));
        QCOMPARE(record.level, QStringLiteral("warning"));
        QCOMPARE(record.source, QStringLiteral("simulation"));
        QVERIFY(record.hasSoilMoisture);
        QCOMPARE(record.soilMoisture, 18.0);
        QVERIFY(record.hasThreshold);
        QCOMPARE(record.threshold, 25.0);
        QVERIFY(record.message.contains(QStringLiteral("缺水告警")));
        QVERIFY(record.message.contains(QStringLiteral("模拟")));
        QVERIFY(validateAlarmRecord(record).isEmpty());
        // Alarm does not publish any MQTT irrigation command.
        QVERIFY(fakePublisher.published.isEmpty());
    }

    // ---- second run: alarm restored from SQLite, then recovery persisted ----
    {
        MainWindow window(dbPath);
        FakeIrrigationPublisher fakePublisher;
        window.setIrrigationPublisherForTest(&fakePublisher);
        window.show();
        QTest::qWait(30);
        QVERIFY2(window.databaseReady(), qPrintable(window.databaseInitError()));
        QCOMPARE(window.databaseManager()->schemaVersion(), 3);

        // Startup restored the persisted triggered alarm.
        QTableWidget *alarmTable = window.findChild<QTableWidget *>(
            QStringLiteral("homeAlarmTable"));
        QVERIFY(alarmTable != nullptr);
        QCOMPARE(alarmTable->rowCount(), 1);
        QCOMPARE(cellText(alarmTable, 0, 1), device);
        QCOMPARE(cellText(alarmTable, 0, 2), QStringLiteral("warning"));
        QVERIFY(cellText(alarmTable, 0, 3).contains(QStringLiteral("缺水告警")));
        QVERIFY(window.findChild<QLabel *>(QStringLiteral("homeAlarmEmptyLabel"))->isHidden());
        QVERIFY(window.findChild<QPlainTextEdit *>(QStringLiteral("mqttLogView"))
                    ->toPlainText().contains(QStringLiteral("已加载告警记录 1 条")));
        QVector<AlarmRecord> persisted;
        QString alarmError;
        QVERIFY2(window.alarmRepository()->loadRecent(10, &persisted, &alarmError),
                 qPrintable(alarmError));
        QCOMPARE(persisted.size(), 1);
        QCOMPARE(persisted.at(0).event, QStringLiteral("triggered"));

        // Fresh valid soil_moisture at the upper threshold recovers the alarm.
        window.autoIrrigationPolicy()->setBrokerConnected(true);
        window.alarmMonitor()->setBrokerConnected(true);
        DeviceStatusManager *manager = window.deviceStatusManager();
        const qint64 now = QDateTime::currentSecsSinceEpoch();
        QVERIFY(manager->applyMessage(makeStatus(device, MqttSource::Simulation, 1, now, true)));
        QVERIFY(manager->applyMessage(makeHeartbeat(device, MqttSource::Simulation, 2, now)));
        QJsonObject soilPayload;
        soilPayload.insert(QStringLiteral("temperature"), 25.0);
        soilPayload.insert(QStringLiteral("air_humidity"), 62.0);
        soilPayload.insert(QStringLiteral("light"), 480);
        soilPayload.insert(QStringLiteral("soil_moisture"), 75.0);
        QVERIFY(manager->applyMessage(makeTelemetry(device, MqttSource::Simulation, 3, now,
                                                    soilPayload)));
        QCoreApplication::processEvents();
        QTRY_COMPARE(alarmTable->rowCount(), 2);
        QCOMPARE(cellText(alarmTable, 0, 1), device);
        QCOMPARE(cellText(alarmTable, 0, 2), QStringLiteral("info"));
        QVERIFY(cellText(alarmTable, 0, 3).contains(QStringLiteral("缺水告警恢复")));
        QVERIFY(cellText(alarmTable, 0, 3).contains(QStringLiteral("模拟")));
        QCOMPARE(cellText(alarmTable, 1, 2), QStringLiteral("warning"));
        QVERIFY(cellText(alarmTable, 1, 3).contains(QStringLiteral("缺水告警")));
        QVERIFY(window.irrigationPage()->droughtAlarmText().startsWith(QStringLiteral("正常")));
        QVERIFY(!window.alarmMonitor()->isAlarmActive());
        QVERIFY(window.findChild<QPlainTextEdit *>(QStringLiteral("mqttLogView"))
                    ->toPlainText().contains(QStringLiteral("缺水告警恢复")));

        QVERIFY2(window.alarmRepository()->loadRecent(10, &persisted, &alarmError),
                 qPrintable(alarmError));
        QCOMPARE(persisted.size(), 2);
        QCOMPARE(persisted.at(0).event, QStringLiteral("recovered"));
        QCOMPARE(persisted.at(0).level, QStringLiteral("info"));
        QCOMPARE(persisted.at(0).soilMoisture, 75.0);
        QCOMPARE(persisted.at(0).threshold, 70.0);
        QVERIFY(persisted.at(0).message.contains(QStringLiteral("缺水告警恢复")));
        QVERIFY(persisted.at(0).message.contains(QStringLiteral("模拟")));
        QCOMPARE(persisted.at(1).event, QStringLiteral("triggered"));
        QCOMPARE(persisted.at(1).soilMoisture, 18.0);
        QVERIFY(fakePublisher.published.isEmpty());
    }
}

void TestApp::mainWindowDatabaseFailureVisible()
{
    // ---- startup failure: database path blocked by an existing regular file ----
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString blockerPath = dir.filePath(QStringLiteral("blocked"));
    QFile blocker(blockerPath);
    QVERIFY(blocker.open(QIODevice::WriteOnly));
    blocker.write("not a directory");
    blocker.close();
    const QString badDbPath = QDir(blockerPath).filePath(QStringLiteral("plantcare.db"));

    {
        MainWindow window(badDbPath);
        window.show();
        QTest::qWait(30);
        QVERIFY(!window.databaseReady());
        QVERIFY(!window.databaseManager()->isOpen());
        QVERIFY2(window.databaseInitError().contains(QStringLiteral("无法创建数据库目录")),
                 qPrintable(window.databaseInitError()));

        // Every data page shows an explicit Chinese failure; nothing claims success.
        QVERIFY(labelText(&window, QStringLiteral("envHistoryStatusLabel"))
                    .contains(QStringLiteral("数据库初始化失败")));
        QVERIFY(labelText(&window, QStringLiteral("environmentRecordCount"))
                    .contains(QStringLiteral("查询失败")));
        QVERIFY(labelText(&window, QStringLiteral("thresholdStatusLabel"))
                    .contains(QStringLiteral("数据库读取失败")));
        QVERIFY(labelText(&window, QStringLiteral("irrigationHistoryStatusLabel"))
                    .contains(QStringLiteral("数据库尚未打开")));

        window.showPage(MainWindow::Page::Settings);
        QCoreApplication::processEvents();
        QDoubleSpinBox *tempMin = window.findChild<QDoubleSpinBox *>(
            QStringLiteral("thresholdTempMin"));
        QDoubleSpinBox *tempMax = window.findChild<QDoubleSpinBox *>(
            QStringLiteral("thresholdTempMax"));
        QPushButton *saveThresholds = window.findChild<QPushButton *>(
            QStringLiteral("saveThresholdsButton"));
        QVERIFY(tempMin != nullptr && tempMax != nullptr && saveThresholds != nullptr);
        const CareThresholds beforeStartupFailure = window.thresholds();
        tempMin->setValue(16.5);
        tempMax->setValue(29.5);
        QTest::mouseClick(saveThresholds, Qt::LeftButton);
        QCoreApplication::processEvents();
        QCOMPARE(window.thresholds().tempMin, beforeStartupFailure.tempMin);
        QCOMPARE(window.thresholds().tempMax, beforeStartupFailure.tempMax);
        QVERIFY(labelText(&window, QStringLiteral("thresholdStatusLabel"))
                    .contains(QStringLiteral("保存失败")));

        window.showPage(MainWindow::Page::Irrigation);
        QCoreApplication::processEvents();
        QPushButton *startButton = window.findChild<QPushButton *>(
            QStringLiteral("irrigationStartButton"));
        QVERIFY(startButton != nullptr);
        QVERIFY(!startButton->isEnabled()); // no simulated device available
        QString irrigationError;
        QVERIFY(!window.startManualIrrigation(&irrigationError));
        QVERIFY2(irrigationError.contains(QStringLiteral("未选择模拟设备")),
                 qPrintable(irrigationError));
        QVERIFY(labelText(&window, QStringLiteral("irrigationResultLabel"))
                    .contains(QStringLiteral("启动失败")));
        QCOMPARE(window.findChild<QTableWidget *>(QStringLiteral("irrigationRecordTable"))
                     ->rowCount(), 0);
        QCOMPARE(window.findChild<QTableWidget *>(QStringLiteral("homeIrrigationTable"))
                     ->rowCount(), 0);
        QString plantError;
        QVERIFY(!window.plantModel()->addPlant(validPlant(), &plantError));
        QVERIFY(plantError.contains(QStringLiteral("数据库尚未打开")));
        QCOMPARE(window.plantModel()->plantCount(), 0);
        QVERIFY(window.findChild<QPlainTextEdit *>(QStringLiteral("mqttLogView"))
                    ->toPlainText().contains(QStringLiteral("数据库初始化失败")));
    }

    // ---- runtime failure: connection closed while an irrigation completes ----
    const QString goodDbPath = dir.filePath(QStringLiteral("runtime-failure.db"));
    FakeIrrigationPublisher fakePublisher;
    MainWindow window(goodDbPath);
    window.setIrrigationPublisherForTest(&fakePublisher);
    window.show();
    QTest::qWait(30);
    QVERIFY2(window.databaseReady(), qPrintable(window.databaseInitError()));

    DeviceStatusManager *manager = window.deviceStatusManager();
    const qint64 now = QDateTime::currentSecsSinceEpoch();
    QVERIFY(manager->applyMessage(makeStatus(QStringLiteral("PLANT_SIM_001"),
                                             MqttSource::Simulation, 1, now, true)));
    QVERIFY(manager->applyMessage(makeHeartbeat(QStringLiteral("PLANT_SIM_001"),
                                                MqttSource::Simulation, 2, now)));
    QJsonObject soilPayload;
    soilPayload.insert(QStringLiteral("temperature"), 25.0);
    soilPayload.insert(QStringLiteral("soil_moisture"), 32.5);
    QVERIFY(manager->applyMessage(makeTelemetry(QStringLiteral("PLANT_SIM_001"),
                                                MqttSource::Simulation, 3, now, soilPayload)));
    QCoreApplication::processEvents();
    window.showPage(MainWindow::Page::Irrigation);
    QCoreApplication::processEvents();
    QComboBox *deviceCombo = window.findChild<QComboBox *>(
        QStringLiteral("irrigationDeviceCombo"));
    QVERIFY(deviceCombo != nullptr);
    const int simIndex = deviceCombo->findData(QStringLiteral("PLANT_SIM_001"));
    QVERIFY(simIndex >= 0);
    deviceCombo->setCurrentIndex(simIndex);
    window.findChild<QSpinBox *>(QStringLiteral("irrigationDurationSpin"))->setValue(1);
    QPushButton *startButton = window.findChild<QPushButton *>(
        QStringLiteral("irrigationStartButton"));
    QVERIFY(startButton != nullptr);
    QTest::mouseClick(startButton, Qt::LeftButton);
    QCoreApplication::processEvents();
    QCOMPARE(fakePublisher.published.size(), 1);
    PlantCare::CommandParseResult parsed;
    QVERIFY2(parsePublishedCommand(fakePublisher.published.at(0), &parsed),
             qPrintable(parsed.error));
    injectParsedMessage(&window, makeAckMessage(QStringLiteral("PLANT_SIM_001"),
                                                parsed.command.commandId,
                                                QStringLiteral("success"),
                                                QStringLiteral("模拟水泵已启动（仅模拟）"),
                                                4, now + 1));
    QCoreApplication::processEvents();
    IrrigationSession runtimeSession;
    QVERIFY(window.irrigationControlService()->sessionForDevice(
        QStringLiteral("PLANT_SIM_001"), &runtimeSession));
    QCOMPARE(runtimeSession.state, IrrigationCommandState::Executing);

    // Close the database while the simulated irrigation is executing; the
    // command still finishes in memory but the record cannot be persisted.
    window.databaseManager()->close();
    QVERIFY(!window.databaseManager()->isOpen());
    QTableWidget *runtimeIrrigationTable = window.findChild<QTableWidget *>(
        QStringLiteral("irrigationRecordTable"));
    QTRY_COMPARE_WITH_TIMEOUT(runtimeIrrigationTable->rowCount(), 1, 3000);
    QVERIFY(labelText(&window, QStringLiteral("irrigationStateLabel"))
                .contains(QStringLiteral("成功")));
    QVERIFY(labelText(&window, QStringLiteral("irrigationHistoryStatusLabel"))
                .contains(QStringLiteral("灌溉记录写入数据库失败")));
    QVERIFY(labelText(&window, QStringLiteral("irrigationHistoryStatusLabel"))
                .contains(QStringLiteral("数据库尚未打开")));
    QVERIFY(labelText(&window, QStringLiteral("irrigationRecordCountLabel"))
                .contains(QStringLiteral("已持久化 0 条")));
    QVERIFY(window.findChild<QPlainTextEdit *>(QStringLiteral("mqttLogView"))
                ->toPlainText().contains(QStringLiteral("灌溉记录写入数据库失败")));
    // Not persisted -> home page is not given a persisted irrigation row.
    QCOMPARE(window.findChild<QTableWidget *>(QStringLiteral("homeIrrigationTable"))
                 ->rowCount(), 0);

    // Plant add fails with an explicit error and leaves the model unchanged.
    QString plantError;
    QVERIFY(!window.plantModel()->addPlant(validPlant(), &plantError));
    QVERIFY(plantError.contains(QStringLiteral("数据库尚未打开")));
    QCOMPARE(window.plantModel()->plantCount(), 0);

    // Threshold save fails, does not claim success and keeps old values.
    window.showPage(MainWindow::Page::Settings);
    QCoreApplication::processEvents();
    QDoubleSpinBox *tempMin = window.findChild<QDoubleSpinBox *>(
        QStringLiteral("thresholdTempMin"));
    QDoubleSpinBox *tempMax = window.findChild<QDoubleSpinBox *>(
        QStringLiteral("thresholdTempMax"));
    QPushButton *saveButton = window.findChild<QPushButton *>(
        QStringLiteral("saveThresholdsButton"));
    QVERIFY(tempMin != nullptr && tempMax != nullptr && saveButton != nullptr);
    QVERIFY(labelText(&window, QStringLiteral("thresholdStatusLabel"))
                .contains(QStringLiteral("首次启动")));
    const CareThresholds beforeFailure = window.thresholds();
    tempMin->setValue(15.0);
    tempMax->setValue(28.0);
    QTest::mouseClick(saveButton, Qt::LeftButton);
    QCoreApplication::processEvents();
    QVERIFY(labelText(&window, QStringLiteral("thresholdStatusLabel"))
                .contains(QStringLiteral("保存失败")));
    QVERIFY(labelText(&window, QStringLiteral("thresholdStatusLabel"))
                .contains(QStringLiteral("数据库尚未打开")));
    QCOMPARE(window.thresholds().tempMin, beforeFailure.tempMin);
    QCOMPARE(window.thresholds().tempMax, beforeFailure.tempMax);

    // Telemetry write failure: explicit error on the environment page, no crash.
    QJsonObject payload;
    payload.insert(QStringLiteral("temperature"), 23.0);
    QVERIFY(window.deviceStatusManager()->applyMessage(
        makeTelemetry(QStringLiteral("PLANT_SIM_001"), MqttSource::Simulation, 7,
                      1798279000, payload)));
    QCoreApplication::processEvents();
    QVERIFY((labelText(&window, QStringLiteral("envHistoryStatusLabel"))
                 .contains(QStringLiteral("遥测记录写入数据库失败"))
             || labelText(&window, QStringLiteral("envHistoryStatusLabel"))
                 .contains(QStringLiteral("数据库尚未打开"))));
    QVERIFY(window.findChild<QPlainTextEdit *>(QStringLiteral("mqttLogView"))
                ->toPlainText().contains(QStringLiteral("遥测记录写入数据库失败")));
}

QTEST_MAIN(TestApp)
#include "tst_app.moc"
