#include <QtTest>

#include "../../database/alarmrepository.h"
#include "../../database/databasemanager.h"
#include "../../database/irrigationrepository.h"
#include "../../database/plantrepository.h"
#include "../../database/telemetryrepository.h"
#include "../../database/thresholdrepository.h"
#include "../../models/alarmrecord.h"
#include "../../models/irrigationrecord.h"
#include "../../models/plantprofile.h"
#include "../../models/telemetryrecord.h"
#include "../../models/thresholdconfig.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSet>
#include <QSqlDatabase>
#include <QSqlError>
#include <QSqlQuery>
#include <QTemporaryDir>
#include <QVariant>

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

TelemetryRecord simRecord(const QString &deviceId, qint64 seq, qint64 timestamp)
{
    TelemetryRecord record;
    record.deviceId = deviceId;
    record.source = MqttSource::Simulation;
    record.timestamp = timestamp;
    record.seq = seq;
    record.hasTemperature = true;
    record.temperature = 25.0;
    record.hasAirHumidity = true;
    record.airHumidity = 60.0;
    record.hasLight = true;
    record.light = 500.0;
    record.hasSoilMoisture = true;
    record.soilMoisture = 32.5;
    return record;
}

TelemetryRecord hardwareRecord(const QString &deviceId, qint64 seq, qint64 timestamp)
{
    TelemetryRecord record;
    record.deviceId = deviceId;
    record.source = MqttSource::Hardware;
    record.timestamp = timestamp;
    record.seq = seq;
    record.hasTemperature = true;
    record.temperature = 26.5;
    record.hasAirHumidity = true;
    record.airHumidity = 65.2;
    record.hasLight = true;
    record.light = 720.0;
    record.hasSoilMoisture = false; // E53-IA1 has no soil moisture sensor -> SQL NULL
    return record;
}

AlarmRecord waterShortageAlarm(const QString &deviceId, const QString &event,
                               double soilMoisture, double threshold, const QString &timestamp)
{
    AlarmRecord record;
    record.timestamp = timestamp;
    record.deviceId = deviceId;
    record.alarmType = QStringLiteral("water_shortage");
    record.event = event;
    record.level = event == QLatin1String("recovered") ? QStringLiteral("info")
                                                        : QStringLiteral("warning");
    record.source = QStringLiteral("simulation");
    record.hasSoilMoisture = true;
    record.soilMoisture = soilMoisture;
    record.hasThreshold = true;
    record.threshold = threshold;
    record.message = event == QLatin1String("recovered")
        ? QStringLiteral("缺水告警恢复：土壤湿度 %1% 已达到上限 %2%（设备 %3，仅模拟土壤湿度）")
              .arg(soilMoisture, 0, 'f', 1).arg(threshold, 0, 'f', 1).arg(deviceId)
        : QStringLiteral("缺水告警：土壤湿度 %1% 低于下限 %2%（设备 %3，仅模拟土壤湿度；达到上限 70.0% 后恢复）")
              .arg(soilMoisture, 0, 'f', 1).arg(threshold, 0, 'f', 1).arg(deviceId);
    record.createdAt = QStringLiteral("2026-12-28T10:00:00.000");
    return record;
}

QStringList queryStrings(const QSqlDatabase &db, const QString &sql)
{
    QStringList values;
    QSqlQuery query(db);
    if (!query.exec(sql)) {
        qWarning() << "query failed:" << sql << query.lastError().text();
        return values;
    }
    while (query.next()) {
        values.append(query.value(0).toString());
    }
    return values;
}

int scalarInt(const QSqlDatabase &db, const QString &sql)
{
    QSqlQuery query(db);
    if (!query.exec(sql) || !query.next()) {
        qWarning() << "scalar query failed:" << sql << query.lastError().text();
        return -1;
    }
    return query.value(0).toInt();
}

void createRawDatabase(const QString &path, const QStringList &statements)
{
    const QString connection = QStringLiteral("raw_setup_%1").arg(path);
    {
        QSqlDatabase raw = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), connection);
        raw.setDatabaseName(path);
        QVERIFY2(raw.open(), qPrintable(raw.lastError().text()));
        QSqlQuery query(raw);
        for (const QString &statement : statements) {
            QVERIFY2(query.exec(statement),
                     qPrintable(statement + QStringLiteral(" -> ") + query.lastError().text()));
        }
        raw.close();
    }
    QSqlDatabase::removeDatabase(connection);
}

} // namespace

class TestDb : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase();

    void defaultPathUsesPerUserAppData();
    void initSchemaIdempotentAndIndexes();
    void databaseOpenAndSchemaExceptions();

    void plantRepositoryPersistenceAndRestart();
    void thresholdRepositoryDefaultsSaveRollback();
    void telemetryRepositoryPersistenceAndNullSemantics();
    void telemetryRepositoryRejectsInvalidDataAndBatchFailure();
    void telemetryRepositoryQueryFiltersSortPagination();
    void irrigationRepositorySimulationPersistence();
    void migrationV1ToV2PreservesData();
    void migrationV2ToV3PreservesData();
    void alarmRepositoryPersistenceAndRestart();
    void walDataSurvivesAbnormalRestart();
};

void TestDb::initTestCase()
{
    // Production uses these names; only the default path string is inspected
    // below. No test ever opens or creates the formal user database.
    QCoreApplication::setApplicationName(QStringLiteral("PlantCare"));
    QCoreApplication::setOrganizationName(QStringLiteral("PlantCare"));
}

void TestDb::defaultPathUsesPerUserAppData()
{
    const QString directory = DatabaseManager::defaultDatabaseDirectory();
    const QString path = DatabaseManager::defaultDatabasePath();
    QVERIFY(!directory.isEmpty());
    QVERIFY(!path.isEmpty());
    QCOMPARE(QFileInfo(path).fileName(), QStringLiteral("plantcare.db"));
    QCOMPARE(QDir::cleanPath(QFileInfo(path).absolutePath()), QDir::cleanPath(directory));
    QVERIFY(directory.contains(QStringLiteral("AppData"), Qt::CaseInsensitive)
            || directory.contains(QStringLiteral("PlantCare"), Qt::CaseInsensitive));
    QVERIFY(directory.contains(QStringLiteral("PlantCare")));
    // The path must not be inside the source tree / working directory.
    QVERIFY(!path.startsWith(QDir::currentPath()));
    qInfo().noquote() << "defaultDatabasePath() =" << path;
}

void TestDb::initSchemaIdempotentAndIndexes()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = dir.filePath(QStringLiteral("nested/dir/plantcare.db"));
    QVERIFY(!QFileInfo::exists(path));

    {
        DatabaseManager db(path);
        QVERIFY(!db.isOpen());
        QString error;
        QVERIFY2(db.open(&error), qPrintable(error));
        QVERIFY(error.isEmpty());
        QVERIFY(db.isOpen());
        QVERIFY(QFileInfo::exists(path));
        QCOMPARE(db.schemaVersion(), DatabaseManager::kSchemaVersion);
        QCOMPARE(db.schemaVersion(), 3);

        QSqlDatabase raw = db.database();
        const QStringList tables = queryStrings(raw,
            QStringLiteral("SELECT name FROM sqlite_master WHERE type='table'"
                           " AND name NOT LIKE 'sqlite_%' ORDER BY name"));
        QCOMPARE(tables, QStringList() << QStringLiteral("alarm_records")
                                       << QStringLiteral("irrigation_records")
                                       << QStringLiteral("plants")
                                       << QStringLiteral("telemetry_records")
                                       << QStringLiteral("threshold_config"));
        QSet<QString> tableSet;
        for (const QString &table : tables) {
            tableSet.insert(table);
        }
        QVERIFY(tableSet.contains(QStringLiteral("plants")));
        QVERIFY(tableSet.contains(QStringLiteral("threshold_config")));
        QVERIFY(tableSet.contains(QStringLiteral("telemetry_records")));
        QVERIFY(tableSet.contains(QStringLiteral("irrigation_records")));

        const QStringList indexes = queryStrings(raw,
            QStringLiteral("SELECT name FROM sqlite_master WHERE type='index'"
                           " AND name LIKE 'idx_%' ORDER BY name"));
        QCOMPARE(indexes, QStringList() << QStringLiteral("idx_alarm_device_timestamp")
                                        << QStringLiteral("idx_alarm_timestamp")
                                        << QStringLiteral("idx_irrigation_command_id")
                                        << QStringLiteral("idx_irrigation_device_timestamp")
                                        << QStringLiteral("idx_irrigation_timestamp")
                                        << QStringLiteral("idx_plants_name")
                                        << QStringLiteral("idx_telemetry_device_timestamp")
                                        << QStringLiteral("idx_telemetry_source_timestamp")
                                        << QStringLiteral("idx_telemetry_timestamp"));

        QCOMPARE(scalarInt(raw, QStringLiteral("PRAGMA user_version")), 3);
        QCOMPARE(scalarInt(raw, QStringLiteral("PRAGMA foreign_keys")), 1);
        QCOMPARE(queryStrings(raw, QStringLiteral("PRAGMA journal_mode")).value(0).toLower(),
                 QStringLiteral("wal"));
        QCOMPARE(queryStrings(raw, QStringLiteral("PRAGMA integrity_check")).value(0).toLower(),
                 QStringLiteral("ok"));

        // The device+timestamp and source+timestamp queries use the indexes.
        QString devicePlan;
        {
            QSqlQuery plan(raw);
            QVERIFY(plan.exec(QStringLiteral(
                "EXPLAIN QUERY PLAN SELECT id FROM telemetry_records"
                " WHERE device_id = 'PLANT_SIM_001' ORDER BY timestamp DESC")));
            while (plan.next()) {
                devicePlan += plan.value(3).toString() + QLatin1Char(' ');
            }
        }
        QVERIFY2(devicePlan.contains(QStringLiteral("idx_telemetry_device_timestamp")),
                 qPrintable(devicePlan));

        QString sourcePlan;
        {
            QSqlQuery plan(raw);
            QVERIFY(plan.exec(QStringLiteral(
                "EXPLAIN QUERY PLAN SELECT id FROM telemetry_records"
                " WHERE source = 'simulation' ORDER BY timestamp DESC")));
            while (plan.next()) {
                sourcePlan += plan.value(3).toString() + QLatin1Char(' ');
            }
        }
        QVERIFY2(sourcePlan.contains(QStringLiteral("idx_telemetry_source_timestamp")),
                 qPrintable(sourcePlan));

        // Seed all four tables, then verify a second open keeps everything.
        PlantRepository plants(&db);
        PlantProfile plant = validPlant();
        QVERIFY2(plants.insert(&plant), qPrintable("seed plant insert failed"));
        ThresholdRepository thresholds(&db);
        CareThresholds custom = CareThresholds::defaults();
        custom.tempMin = 16.5;
        custom.tempMax = 28.5;
        QVERIFY(thresholds.save(custom));

        TelemetryRepository telemetry(&db);
        QVERIFY(telemetry.insert(simRecord(QStringLiteral("PLANT_SIM_001"), 1, 1798272000)));
        IrrigationRepository irrigation(&db);
        IrrigationRecord irrigationRecord = makeSimulatedIrrigationRecord(
            QDateTime::fromString(QStringLiteral("2026-12-28 09:00:00"),
                                  QStringLiteral("yyyy-MM-dd HH:mm:ss")));
        QVERIFY(irrigation.insert(&irrigationRecord));
        QVERIFY(plant.id > 0);
        QVERIFY(irrigationRecord.id > 0);
        raw = QSqlDatabase(); // release the temporary handle before removeDatabase()
        db.close();
        QVERIFY(!db.isOpen());
    }

    // Repeated startup on an existing database: no clearing, no re-init.
    {
        DatabaseManager db2(path);
        QString error;
        QVERIFY2(db2.open(&error), qPrintable(error));
        QCOMPARE(db2.schemaVersion(), 3);
        PlantRepository plants(&db2);
        QVector<PlantProfile> loadedPlants;
        QVERIFY2(plants.loadAll(&loadedPlants, &error), qPrintable(error));
        QCOMPARE(loadedPlants.size(), 1);
        QCOMPARE(loadedPlants.at(0).name, QStringLiteral("龟背竹"));

        ThresholdRepository thresholds(&db2);
        CareThresholds loadedThresholds;
        bool found = false;
        QVERIFY2(thresholds.load(&loadedThresholds, &found, &error), qPrintable(error));
        QVERIFY(found);
        QCOMPARE(loadedThresholds.tempMin, 16.5);

        TelemetryRepository telemetry(&db2);
        TelemetryQuery request;
        request.limit = 10;
        const TelemetryQueryResult telemetryResult = telemetry.query(request);
        QVERIFY2(telemetryResult.ok, qPrintable(telemetryResult.error));
        QCOMPARE(telemetryResult.totalCount, 1);
        QCOMPARE(telemetryResult.records.size(), 1);

        IrrigationRepository irrigation(&db2);
        QVector<IrrigationRecord> history;
        QVERIFY2(irrigation.loadRecent(10, &history, &error), qPrintable(error));
        QCOMPARE(history.size(), 1);
        QCOMPARE(history.at(0).source, QStringLiteral("simulation"));
    }
}

void TestDb::databaseOpenAndSchemaExceptions()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());

    // 1) Missing DB file is created automatically (including missing directories).
    {
        const QString missing = dir.filePath(QStringLiteral("a/b/c/new.db"));
        QVERIFY(!QFileInfo::exists(missing));
        DatabaseManager db(missing);
        QString error;
        QVERIFY2(db.open(&error), qPrintable(error));
        QVERIFY(QFileInfo::exists(missing));
        QCOMPARE(db.schemaVersion(), 3);
    }

    // 2) Unwritable/uncreatable directory: an existing regular file blocks mkpath.
    {
        const QString blockerPath = dir.filePath(QStringLiteral("not_a_directory"));
        QFile blocker(blockerPath);
        QVERIFY(blocker.open(QIODevice::WriteOnly));
        blocker.write("block");
        blocker.close();
        DatabaseManager db(QDir(blockerPath).filePath(QStringLiteral("plantcare.db")));
        QString error;
        QVERIFY(!db.open(&error));
        QVERIFY(!db.isOpen());
        QVERIFY2(error.contains(QStringLiteral("目录")), qPrintable(error));
    }

    // 3) Open failure: the database path itself is a directory.
    {
        const QString dirAsDb = dir.filePath(QStringLiteral("asdir/plantcare.db"));
        QVERIFY(QDir().mkpath(dirAsDb));
        DatabaseManager db(dirAsDb);
        QString error;
        QVERIFY(!db.open(&error));
        QVERIFY(!db.isOpen());
        QVERIFY2(error.contains(QStringLiteral("数据库打开失败")), qPrintable(error));
    }

    // 4) Schema initialization failure: conflicting pre-existing table with
    //    user_version=0. Migration must fail, roll back, and keep the old table.
    {
        const QString conflictPath = dir.filePath(QStringLiteral("conflict.db"));
        createRawDatabase(conflictPath, QStringList()
            << QStringLiteral("CREATE TABLE plants (id INTEGER PRIMARY KEY)")
            << QStringLiteral("PRAGMA user_version = 0"));
        DatabaseManager db(conflictPath);
        QString error;
        QVERIFY(!db.open(&error));
        QVERIFY(!db.isOpen());
        QVERIFY2(error.contains(QStringLiteral("数据库表结构")), qPrintable(error));
        QVERIFY2(error.contains(QStringLiteral("失败")), qPrintable(error));
        QVERIFY2(error.contains(QStringLiteral("no such column: name")), qPrintable(error));

        // The existing database was not wiped or upgraded.
        const QString verifyConnection = QStringLiteral("verify_conflict");
        {
            QSqlDatabase raw = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), verifyConnection);
            raw.setDatabaseName(conflictPath);
            QVERIFY(raw.open());
            QCOMPARE(scalarInt(raw, QStringLiteral("PRAGMA user_version")), 0);
            const QStringList plantsColumns = queryStrings(raw,
                QStringLiteral("SELECT name FROM pragma_table_info('plants')"));
            QCOMPARE(plantsColumns, QStringList() << QStringLiteral("id"));
            // Tables created inside the failed migration transaction were rolled back.
            const QStringList tables = queryStrings(raw,
                QStringLiteral("SELECT name FROM sqlite_master WHERE type='table'"
                               " AND name NOT LIKE 'sqlite_%'"));
            QCOMPARE(tables, QStringList() << QStringLiteral("plants"));
            raw.close();
        }
        QSqlDatabase::removeDatabase(verifyConnection);
    }

    // 5) Database version newer than this program supports is rejected untouched.
    {
        const QString futurePath = dir.filePath(QStringLiteral("future.db"));
        createRawDatabase(futurePath, QStringList()
            << QStringLiteral("PRAGMA user_version = 99"));
        DatabaseManager db(futurePath);
        QString error;
        QVERIFY(!db.open(&error));
        QVERIFY(!db.isOpen());
        QVERIFY2(error.contains(QStringLiteral("高于当前程序支持")), qPrintable(error));
    }

    // 6) Existing schema version 1 with a missing index fails validation
    //    explicitly instead of being silently recreated or cleared.
    {
        const QString badSchemaPath = dir.filePath(QStringLiteral("missing_index.db"));
        {
            DatabaseManager seed(badSchemaPath);
            QVERIFY(seed.open());
        }
        const QString rawConnection = QStringLiteral("drop_index_raw");
        {
            QSqlDatabase raw = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), rawConnection);
            raw.setDatabaseName(badSchemaPath);
            QVERIFY(raw.open());
            QSqlQuery query(raw);
            QVERIFY(query.exec(QStringLiteral("DROP INDEX idx_telemetry_device_timestamp")));
            raw.close();
        }
        QSqlDatabase::removeDatabase(rawConnection);

        DatabaseManager db(badSchemaPath);
        QString error;
        QVERIFY(!db.open(&error));
        QVERIFY(!db.isOpen());
        QVERIFY2(error.contains(QStringLiteral("缺少索引")), qPrintable(error));
        QVERIFY2(error.contains(QStringLiteral("idx_telemetry_device_timestamp")),
                 qPrintable(error));
    }

    // 7) Version 1 database with a missing column is also rejected explicitly.
    {
        const QString missingColumnPath = dir.filePath(QStringLiteral("missing_column.db"));
        createRawDatabase(missingColumnPath, QStringList()
            << QStringLiteral("CREATE TABLE plants (id INTEGER PRIMARY KEY)")
            << QStringLiteral("PRAGMA user_version = 1"));
        DatabaseManager db(missingColumnPath);
        QString error;
        QVERIFY(!db.open(&error));
        QVERIFY(!db.isOpen());
        QVERIFY2(error.contains(QStringLiteral("缺少列")), qPrintable(error));
        QVERIFY2(error.contains(QStringLiteral("name")), qPrintable(error));
    }

    // 8) Repository writes on a closed manager fail with explicit Chinese errors.
    {
        DatabaseManager db(dir.filePath(QStringLiteral("closed.db")));
        QString error;
        QVERIFY(db.executeStatement(QStringLiteral("SELECT 1"), &error) == false);
        QVERIFY(error.contains(QStringLiteral("数据库尚未打开")));
        error.clear();
        QVERIFY(!db.beginTransaction(&error));
        QVERIFY(error.contains(QStringLiteral("数据库尚未打开")));
    }
}

void TestDb::plantRepositoryPersistenceAndRestart()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = dir.filePath(QStringLiteral("plants.db"));
    qint64 insertedId = -1;
    const QString updatedNotes = QStringLiteral("更新后的备注");

    {
        DatabaseManager db(path);
        QVERIFY(db.open());
        PlantRepository repo(&db);
        QVector<PlantProfile> empty;
        QString error;
        QVERIFY2(repo.loadAll(&empty, &error), qPrintable(error));
        QCOMPARE(empty.size(), 0);

        PlantProfile profile = validPlant();
        profile.id = 777; // must be ignored on insert
        QVERIFY2(repo.insert(&profile, &error), qPrintable(error));
        QVERIFY(profile.id > 0);
        QVERIFY(profile.id != 777);
        QVERIFY(!profile.createdAt.isEmpty());
        QVERIFY(!profile.updatedAt.isEmpty());
        insertedId = profile.id;

        // Validation is still enforced by the repository; invalid data is not written.
        PlantProfile invalid = validPlant(QStringLiteral("非法"));
        invalid.airHumidityMin = 80.0;
        invalid.airHumidityMax = 70.0;
        QVERIFY(!repo.insert(&invalid, &error));
        QVERIFY2(error.contains(QStringLiteral("下限不能大于上限")), qPrintable(error));
        QVector<PlantProfile> afterInvalid;
        QVERIFY(repo.loadAll(&afterInvalid));
        QCOMPARE(afterInvalid.size(), 1);
        QCOMPARE(afterInvalid.at(0).name, QStringLiteral("龟背竹"));

        // Update of a non-existent / invalid ID fails explicitly.
        PlantProfile ghost = validPlant(QStringLiteral("不存在"));
        ghost.id = 99999;
        QVERIFY(!repo.update(&ghost, &error));
        QVERIFY2(error.contains(QStringLiteral("不存在")), qPrintable(error));
        ghost.id = 0;
        QVERIFY(!repo.update(&ghost, &error));
        QVERIFY2(error.contains(QStringLiteral("缺少有效")), qPrintable(error));

        // Delete of a non-existent row fails explicitly.
        QVERIFY(!repo.remove(99999, &error));
        QVERIFY2(error.contains(QStringLiteral("不存在")), qPrintable(error));
        QVERIFY(!repo.remove(0, &error));
        QVERIFY2(error.contains(QStringLiteral("缺少有效")), qPrintable(error));

        // Valid update.
        PlantProfile updated = profile;
        updated.name = QStringLiteral("龟背竹（更新）");
        updated.type = QStringLiteral("开花植物");
        updated.tempMin = 20.0;
        updated.tempMax = 30.0;
        updated.airHumidityMin = 45.0;
        updated.airHumidityMax = 75.0;
        updated.soilMoistureMin = 35.0;
        updated.soilMoistureMax = 65.0;
        updated.lightRequirement = QStringLiteral("半阴");
        updated.notes = updatedNotes;
        QVERIFY2(repo.update(&updated, &error), qPrintable(error));
        QCOMPARE(updated.id, insertedId);
        QCOMPARE(updated.createdAt, profile.createdAt);
        QVERIFY(updated.updatedAt >= profile.updatedAt);

        // Update with invalid data leaves the stored row untouched.
        PlantProfile badUpdate = updated;
        badUpdate.name.clear();
        QVERIFY(!repo.update(&badUpdate, &error));
        QVERIFY2(error.contains(QStringLiteral("植物名称不能为空")), qPrintable(error));

        // Database failure (connection closed) is reported, not silent.
        db.close();
        PlantProfile offline = validPlant(QStringLiteral("离线写入"));
        QVERIFY(!repo.insert(&offline, &error));
        QVERIFY2(error.contains(QStringLiteral("数据库尚未打开")), qPrintable(error));
        offline.id = insertedId;
        QVERIFY(!repo.update(&offline, &error));
        QVERIFY2(error.contains(QStringLiteral("数据库尚未打开")), qPrintable(error));
        QVERIFY(!repo.remove(insertedId, &error));
        QVERIFY2(error.contains(QStringLiteral("数据库尚未打开")), qPrintable(error));
    }

    // Restart with a fresh DatabaseManager: data persists unchanged.
    {
        DatabaseManager db2(path);
        QString error;
        QVERIFY2(db2.open(&error), qPrintable(error));
        PlantRepository repo(&db2);
        QVector<PlantProfile> loaded;
        QVERIFY2(repo.loadAll(&loaded, &error), qPrintable(error));
        QCOMPARE(loaded.size(), 1);
        const PlantProfile &p = loaded.at(0);
        QCOMPARE(p.id, insertedId);
        QCOMPARE(p.name, QStringLiteral("龟背竹（更新）"));
        QCOMPARE(p.type, QStringLiteral("开花植物"));
        QCOMPARE(p.tempMin, 20.0);
        QCOMPARE(p.tempMax, 30.0);
        QCOMPARE(p.airHumidityMin, 45.0);
        QCOMPARE(p.airHumidityMax, 75.0);
        QCOMPARE(p.soilMoistureMin, 35.0);
        QCOMPARE(p.soilMoistureMax, 65.0);
        QCOMPARE(p.lightRequirement, QStringLiteral("半阴"));
        QCOMPARE(p.notes, updatedNotes);
        QVERIFY(!p.createdAt.isEmpty());
        QVERIFY(!p.updatedAt.isEmpty());

        // Delete persists across another restart.
        QVERIFY2(repo.remove(insertedId, &error), qPrintable(error));
        QVERIFY(!repo.remove(insertedId, &error));
    }

    {
        DatabaseManager db3(path);
        QVERIFY(db3.open());
        PlantRepository repo(&db3);
        QVector<PlantProfile> loaded;
        QVERIFY(repo.loadAll(&loaded));
        QCOMPARE(loaded.size(), 0);
    }
}

void TestDb::thresholdRepositoryDefaultsSaveRollback()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = dir.filePath(QStringLiteral("thresholds.db"));
    const CareThresholds defaults = CareThresholds::defaults();
    CareThresholds custom = defaults;
    custom.tempMin = 16.5;
    custom.tempMax = 29.5;
    custom.airHumidityMin = 45.0;
    custom.airHumidityMax = 75.0;
    custom.soilMoistureMin = 28.0;
    custom.soilMoistureMax = 65.0;
    custom.lightMin = 800.0;
    custom.lightMax = 15000.0;

    {
        DatabaseManager db(path);
        QVERIFY(db.open());
        ThresholdRepository repo(&db);
        CareThresholds loaded;
        bool initialized = false;
        bool found = false;
        QString error;

        // First run has no row: write project defaults and return them.
        QVERIFY2(repo.loadOrInitializeDefaults(defaults, &loaded, &initialized, &error),
                 qPrintable(error));
        QVERIFY(initialized);
        QCOMPARE(loaded.tempMin, defaults.tempMin);
        QCOMPARE(loaded.tempMax, defaults.tempMax);
        QCOMPARE(loaded.airHumidityMin, defaults.airHumidityMin);
        QCOMPARE(loaded.airHumidityMax, defaults.airHumidityMax);
        QCOMPARE(loaded.soilMoistureMin, defaults.soilMoistureMin);
        QCOMPARE(loaded.soilMoistureMax, defaults.soilMoistureMax);
        QCOMPARE(loaded.lightMin, defaults.lightMin);
        QCOMPARE(loaded.lightMax, defaults.lightMax);
        QCOMPARE(scalarInt(db.database(),
                           QStringLiteral("SELECT COUNT(*) FROM threshold_config WHERE id = 1")), 1);

        // Second call does not rewrite the defaults.
        CareThresholds loadedAgain;
        bool initializedAgain = true;
        QVERIFY(repo.loadOrInitializeDefaults(defaults, &loadedAgain, &initializedAgain, &error));
        QVERIFY(!initializedAgain);

        // Save custom thresholds and load them back.
        QVERIFY2(repo.save(custom, &error), qPrintable(error));
        QVERIFY2(repo.load(&loaded, &found, &error), qPrintable(error));
        QVERIFY(found);
        QCOMPARE(loaded.tempMin, 16.5);
        QCOMPARE(loaded.tempMax, 29.5);
        QCOMPARE(loaded.airHumidityMin, 45.0);
        QCOMPARE(loaded.airHumidityMax, 75.0);
        QCOMPARE(loaded.soilMoistureMin, 28.0);
        QCOMPARE(loaded.soilMoistureMax, 65.0);
        QCOMPARE(loaded.lightMin, 800.0);
        QCOMPARE(loaded.lightMax, 15000.0);

        // Invalid save is rejected and the stored configuration stays unchanged.
        CareThresholds invalid = defaults;
        invalid.tempMin = 35.0;
        invalid.tempMax = 20.0;
        QVERIFY(!repo.save(invalid, &error));
        QVERIFY2(error.contains(QStringLiteral("温度下限不能大于上限")), qPrintable(error));
        QVERIFY(repo.load(&loadedAgain, &found));
        QCOMPARE(loadedAgain.tempMin, 16.5);

        // "Recovery default" behavior: defaults passed to loadOrInitializeDefaults
        // never overwrite an existing persisted configuration.
        QVERIFY(repo.loadOrInitializeDefaults(defaults, &loadedAgain, &initializedAgain, &error));
        QVERIFY(!initializedAgain);
        QCOMPARE(loadedAgain.tempMin, 16.5);

        // DB failure on save does not claim success; old config remains after reopen.
        CareThresholds customB = custom;
        customB.tempMin = 18.5;
        customB.lightMax = 12000.0;
        db.close();
        QVERIFY(!repo.save(customB, &error));
        QVERIFY2(error.contains(QStringLiteral("数据库尚未打开")), qPrintable(error));
        QVERIFY2(db.open(&error), qPrintable(error));
        QVERIFY2(repo.load(&loadedAgain, &found, &error), qPrintable(error));
        QVERIFY(found);
        QCOMPARE(loadedAgain.tempMin, 16.5);
        QCOMPARE(loadedAgain.lightMax, 15000.0);
        QCOMPARE(scalarInt(db.database(),
                           QStringLiteral("SELECT COUNT(*) FROM threshold_config")), 1);
        db.close();
    }

    // Restart: persisted custom thresholds are loaded, not defaults.
    {
        DatabaseManager db2(path);
        QString error;
        QVERIFY2(db2.open(&error), qPrintable(error));
        ThresholdRepository repo(&db2);
        CareThresholds loaded;
        bool initialized = true;
        bool found = false;
        QVERIFY2(repo.loadOrInitializeDefaults(defaults, &loaded, &initialized, &error),
                 qPrintable(error));
        QVERIFY(!initialized);
        QCOMPARE(loaded.tempMin, 16.5);
        QCOMPARE(loaded.tempMax, 29.5);
        QCOMPARE(loaded.lightMin, 800.0);
        QCOMPARE(loaded.lightMax, 15000.0);
        QVERIFY2(repo.load(&loaded, &found, &error), qPrintable(error));
        QVERIFY(found);
        QCOMPARE(loaded.airHumidityMax, 75.0);
    }
}

void TestDb::telemetryRepositoryPersistenceAndNullSemantics()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = dir.filePath(QStringLiteral("telemetry.db"));

    {
        DatabaseManager db(path);
        QVERIFY(db.open());
        TelemetryRepository repo(&db);
        QString error;

        TelemetryRecord sim = simRecord(QStringLiteral("PLANT_SIM_001"), 42, 1798272000);
        qint64 simulationId = -1;
        QVERIFY2(repo.insert(sim, &simulationId, &error), qPrintable(error));
        QVERIFY(simulationId > 0);

        // Hardware record: soil_moisture absent -> NULL, presence flag 0.
        TelemetryRecord hw = hardwareRecord(QStringLiteral("PLANT_HW_001"), 7, 1798272100);
        qint64 hardwareId = -1;
        QVERIFY2(repo.insert(hw, &hardwareId, &error), qPrintable(error));
        QVERIFY(hardwareId > 0);

        // Simulation record with independent per-field presence: only
        // air_humidity and soil_moisture are present; temperature/light NULL.
        TelemetryRecord partial;
        partial.deviceId = QStringLiteral("PLANT_SIM_002");
        partial.source = MqttSource::Simulation;
        partial.timestamp = 1798272200;
        partial.seq = 1;
        partial.hasTemperature = false;
        partial.hasAirHumidity = true;
        partial.airHumidity = 55.0;
        partial.hasLight = false;
        partial.hasSoilMoisture = true;
        partial.soilMoisture = 41.0;
        qint64 partialId = -1;
        QVERIFY2(repo.insert(partial, &partialId, &error), qPrintable(error));
        QVERIFY(partialId > 0);

        const QSqlDatabase raw = db.database();
        QSqlQuery query(raw);
        QVERIFY(query.exec(QStringLiteral(
            "SELECT source, timestamp, seq, temperature, air_humidity, light, soil_moisture,"
            " has_temperature, has_air_humidity, has_light, has_soil_moisture"
            " FROM telemetry_records WHERE device_id = 'PLANT_HW_001'")));
        QVERIFY(query.next());
        QCOMPARE(query.value(0).toString(), QStringLiteral("hardware"));
        QCOMPARE(query.value(1).toLongLong(), qint64(1798272100));
        QCOMPARE(query.value(2).toLongLong(), qint64(7));
        QCOMPARE(query.value(3).toDouble(), 26.5);
        QCOMPARE(query.value(4).toDouble(), 65.2);
        QCOMPARE(query.value(5).toDouble(), 720.0);
        QVERIFY2(query.value(6).isNull(), "hardware soil_moisture must be SQL NULL");
        QCOMPARE(query.value(7).toInt(), 1);
        QCOMPARE(query.value(8).toInt(), 1);
        QCOMPARE(query.value(9).toInt(), 1);
        QCOMPARE(query.value(10).toInt(), 0);
        QVERIFY(!query.next());

        QVERIFY(query.exec(QStringLiteral(
            "SELECT source, temperature, air_humidity, light, soil_moisture,"
            " has_temperature, has_air_humidity, has_light, has_soil_moisture"
            " FROM telemetry_records WHERE device_id = 'PLANT_SIM_001'")));
        QVERIFY(query.next());
        QCOMPARE(query.value(0).toString(), QStringLiteral("simulation"));
        QCOMPARE(query.value(1).toDouble(), 25.0);
        QCOMPARE(query.value(2).toDouble(), 60.0);
        QCOMPARE(query.value(3).toDouble(), 500.0);
        QCOMPARE(query.value(4).toDouble(), 32.5);
        QCOMPARE(query.value(5).toInt(), 1);
        QCOMPARE(query.value(6).toInt(), 1);
        QCOMPARE(query.value(7).toInt(), 1);
        QCOMPARE(query.value(8).toInt(), 1);

        QVERIFY(query.exec(QStringLiteral(
            "SELECT temperature, air_humidity, light, soil_moisture,"
            " has_temperature, has_air_humidity, has_light, has_soil_moisture"
            " FROM telemetry_records WHERE device_id = 'PLANT_SIM_002'")));
        QVERIFY(query.next());
        QVERIFY(query.value(0).isNull());
        QCOMPARE(query.value(1).toDouble(), 55.0);
        QVERIFY(query.value(2).isNull());
        QCOMPARE(query.value(3).toDouble(), 41.0);
        QCOMPARE(query.value(4).toInt(), 0);
        QCOMPARE(query.value(5).toInt(), 1);
        QCOMPARE(query.value(6).toInt(), 0);
        QCOMPARE(query.value(7).toInt(), 1);

        // Query returns original device/timestamp/seq and independent presence.
        TelemetryQuery request;
        request.ascending = true;
        const TelemetryQueryResult result = repo.query(request);
        QVERIFY2(result.ok, qPrintable(result.error));
        QCOMPARE(result.totalCount, 3);
        QCOMPARE(result.records.size(), 3);
        QCOMPARE(result.records.at(0).deviceId, QStringLiteral("PLANT_SIM_001"));
        QCOMPARE(result.records.at(0).seq, qint64(42));
        QCOMPARE(result.records.at(0).timestamp, qint64(1798272000));
        QCOMPARE(result.records.at(0).source, MqttSource::Simulation);
        QVERIFY(result.records.at(0).hasSoilMoisture);
        QCOMPARE(result.records.at(0).soilMoisture, 32.5);

        const TelemetryRecord hwLoaded = result.records.at(1);
        QCOMPARE(hwLoaded.deviceId, QStringLiteral("PLANT_HW_001"));
        QCOMPARE(hwLoaded.seq, qint64(7));
        QCOMPARE(hwLoaded.timestamp, qint64(1798272100));
        QCOMPARE(hwLoaded.source, MqttSource::Hardware);
        QVERIFY(hwLoaded.hasTemperature && hwLoaded.hasAirHumidity && hwLoaded.hasLight);
        QVERIFY(!hwLoaded.hasSoilMoisture);
        QCOMPARE(hwLoaded.soilMoisture, 0.0);

        const TelemetryRecord partialLoaded = result.records.at(2);
        QVERIFY(!partialLoaded.hasTemperature);
        QVERIFY(partialLoaded.hasAirHumidity);
        QCOMPARE(partialLoaded.airHumidity, 55.0);
        QVERIFY(!partialLoaded.hasLight);
        QVERIFY(partialLoaded.hasSoilMoisture);
        QCOMPARE(partialLoaded.soilMoisture, 41.0);
    }

    // Restart: records and NULL semantics persist.
    {
        DatabaseManager db2(path);
        QString error;
        QVERIFY2(db2.open(&error), qPrintable(error));
        TelemetryRepository repo(&db2);
        TelemetryQuery request;
        request.deviceId = QStringLiteral("PLANT_HW_001");
        const TelemetryQueryResult result = repo.query(request);
        QVERIFY2(result.ok, qPrintable(result.error));
        QCOMPARE(result.totalCount, 1);
        QCOMPARE(result.records.size(), 1);
        QVERIFY(result.records.at(0).source == MqttSource::Hardware);
        QVERIFY(!result.records.at(0).hasSoilMoisture);
        QVERIFY(result.records.at(0).hasAirHumidity);
        QCOMPARE(result.records.at(0).airHumidity, 65.2);
        const QSqlQuery raw(db2.database());
        Q_UNUSED(raw)
        QSqlQuery nullCheck(db2.database());
        QVERIFY(nullCheck.exec(QStringLiteral(
            "SELECT soil_moisture IS NULL FROM telemetry_records"
            " WHERE device_id = 'PLANT_HW_001' AND seq = 7")));
        QVERIFY(nullCheck.next());
        QCOMPARE(nullCheck.value(0).toInt(), 1);

        TelemetryQuery all;
        QCOMPARE(repo.query(all).totalCount, 3);
    }
}

void TestDb::telemetryRepositoryRejectsInvalidDataAndBatchFailure()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    DatabaseManager db(dir.filePath(QStringLiteral("reject.db")));
    QVERIFY(db.open());
    TelemetryRepository repo(&db);
    QString error;

    const TelemetryRecord valid = simRecord(QStringLiteral("PLANT_SIM_001"), 10, 1798272000);
    QVERIFY2(validateTelemetryRecord(valid).isEmpty(), "base record must be valid");
    QVERIFY(repo.insert(valid));

    auto expectRejected = [&](const TelemetryRecord &record, const QString &expectedText) {
        QString rejectError;
        QVERIFY2(!repo.insert(record, nullptr, &rejectError), "invalid telemetry must be rejected");
        QVERIFY2(rejectError.contains(QStringLiteral("遥测记录数据非法")),
                 qPrintable(rejectError));
        QVERIFY2(rejectError.contains(expectedText),
                 qPrintable(rejectError + QStringLiteral(" expected=") + expectedText));
    };

    TelemetryRecord invalid = valid;
    invalid.deviceId.clear();
    expectRejected(invalid, QStringLiteral("设备 ID"));

    invalid = valid;
    invalid.deviceId = QStringLiteral("bad device id!");
    expectRejected(invalid, QStringLiteral("设备 ID"));

    invalid = valid;
    invalid.source = MqttSource::Hardware;
    invalid.hasSoilMoisture = true;
    expectRejected(invalid, QStringLiteral("soil_moisture"));

    invalid = valid;
    invalid.hasTemperature = true;
    invalid.temperature = std::numeric_limits<double>::quiet_NaN();
    expectRejected(invalid, QStringLiteral("temperature"));

    invalid = valid;
    invalid.hasAirHumidity = true;
    invalid.airHumidity = 100.1;
    expectRejected(invalid, QStringLiteral("air_humidity"));

    invalid = valid;
    invalid.hasLight = true;
    invalid.light = -1.0;
    expectRejected(invalid, QStringLiteral("light"));

    invalid = valid;
    invalid.hasSoilMoisture = true;
    invalid.soilMoisture = 101.0;
    expectRejected(invalid, QStringLiteral("soil_moisture"));

    invalid = valid;
    invalid.timestamp = -1;
    expectRejected(invalid, QStringLiteral("时间戳"));

    invalid = valid;
    invalid.seq = -1;
    expectRejected(invalid, QStringLiteral("序号"));

    invalid = valid;
    invalid.source = static_cast<MqttSource>(99);
    expectRejected(invalid, QStringLiteral("数据来源"));

    QCOMPARE(scalarInt(db.database(), QStringLiteral("SELECT COUNT(*) FROM telemetry_records")), 1);

    // Valid hardware telemetry (no soil_moisture) is accepted.
    const TelemetryRecord hardware = hardwareRecord(QStringLiteral("PLANT_HW_001"), 1, 1798272100);
    QVERIFY2(repo.insert(hardware, nullptr, &error), qPrintable(error));

    // Batch of valid records is written completely.
    QVector<TelemetryRecord> batch;
    for (int i = 0; i < 5; ++i) {
        batch.append(simRecord(QStringLiteral("PLANT_SIM_001"), 100 + i, 1798273000 + i));
    }
    QVERIFY2(repo.insertBatch(batch, &error), qPrintable(error));
    QCOMPARE(scalarInt(db.database(), QStringLiteral("SELECT COUNT(*) FROM telemetry_records")), 7);

    // Empty batch is valid and writes nothing.
    QVERIFY(repo.insertBatch(QVector<TelemetryRecord>(), &error));
    QCOMPARE(scalarInt(db.database(), QStringLiteral("SELECT COUNT(*) FROM telemetry_records")), 7);

    // A batch containing an invalid record is rejected as a whole (no partial write).
    QVector<TelemetryRecord> invalidBatch;
    invalidBatch.append(simRecord(QStringLiteral("PLANT_SIM_001"), 200, 1798274000));
    TelemetryRecord bad = simRecord(QStringLiteral("PLANT_SIM_001"), 201, 1798274001);
    bad.source = MqttSource::Hardware;
    bad.hasSoilMoisture = true;
    invalidBatch.append(bad);
    invalidBatch.append(simRecord(QStringLiteral("PLANT_SIM_001"), 202, 1798274002));
    QVERIFY(!repo.insertBatch(invalidBatch, &error));
    QVERIFY2(error.contains(QStringLiteral("第 2 条")), qPrintable(error));
    QVERIFY2(error.contains(QStringLiteral("soil_moisture")), qPrintable(error));
    QCOMPARE(scalarInt(db.database(), QStringLiteral("SELECT COUNT(*) FROM telemetry_records")), 7);

    // A database-side failure in the middle of a batch rolls back the transaction.
    {
        QSqlQuery raw(db.database());
        QVERIFY2(raw.exec(QStringLiteral(
            "CREATE TRIGGER fail_seq_999 BEFORE INSERT ON telemetry_records"
            " WHEN NEW.seq = 999 BEGIN SELECT RAISE(ABORT, 'forced failure'); END")),
            qPrintable(raw.lastError().text()));
    }
    QVector<TelemetryRecord> failingBatch;
    failingBatch.append(simRecord(QStringLiteral("PLANT_SIM_001"), 300, 1798275000));
    failingBatch.append(simRecord(QStringLiteral("PLANT_SIM_001"), 999, 1798275001));
    failingBatch.append(simRecord(QStringLiteral("PLANT_SIM_001"), 301, 1798275002));
    QVERIFY(!repo.insertBatch(failingBatch, &error));
    QVERIFY2(error.contains(QStringLiteral("写入遥测记录失败")), qPrintable(error));
    QVERIFY2(error.contains(QStringLiteral("forced failure")), qPrintable(error));
    QCOMPARE(scalarInt(db.database(), QStringLiteral("SELECT COUNT(*) FROM telemetry_records")), 7);
    {
        QSqlQuery raw(db.database());
        QVERIFY(raw.exec(QStringLiteral("DROP TRIGGER fail_seq_999")));
    }

    // After the failed batch, valid writes still succeed and no partial rows exist.
    QVector<TelemetryRecord> goodBatch;
    goodBatch.append(simRecord(QStringLiteral("PLANT_SIM_001"), 400, 1798276000));
    goodBatch.append(simRecord(QStringLiteral("PLANT_SIM_001"), 401, 1798276001));
    QVERIFY2(repo.insertBatch(goodBatch, &error), qPrintable(error));
    QCOMPARE(scalarInt(db.database(), QStringLiteral("SELECT COUNT(*) FROM telemetry_records")), 9);
    QCOMPARE(scalarInt(db.database(),
        QStringLiteral("SELECT COUNT(*) FROM telemetry_records WHERE seq IN (300, 999, 301)")), 0);

    // Closed database: explicit error, no silent success.
    db.close();
    QVERIFY(!repo.insert(valid, nullptr, &error));
    QVERIFY2(error.contains(QStringLiteral("数据库尚未打开")), qPrintable(error));
    QVERIFY(!repo.insertBatch(goodBatch, &error));
    QVERIFY2(error.contains(QStringLiteral("数据库尚未打开")), qPrintable(error));
}

void TestDb::telemetryRepositoryQueryFiltersSortPagination()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    DatabaseManager db(dir.filePath(QStringLiteral("query.db")));
    QVERIFY(db.open());
    TelemetryRepository repo(&db);
    QString error;

    // 130 simulation records for PLANT_SIM_001 (timestamps 1000..1129),
    // 2 extra records with the same timestamp 2500 for tie-break checks,
    // 20 hardware records for PLANT_HW_001 (timestamps 2000..2019),
    // 5 simulation records for PLANT_SIM_002 (timestamps 3000..3004).
    // Total = 157; simulation = 137; hardware = 20.
    QVector<TelemetryRecord> seed;
    for (int i = 0; i < 130; ++i) {
        seed.append(simRecord(QStringLiteral("PLANT_SIM_001"), i, 1000 + i));
    }
    seed.append(simRecord(QStringLiteral("PLANT_SIM_001"), 900, 2500));
    seed.append(simRecord(QStringLiteral("PLANT_SIM_001"), 901, 2500));
    for (int i = 0; i < 20; ++i) {
        seed.append(hardwareRecord(QStringLiteral("PLANT_HW_001"), 1000 + i, 2000 + i));
    }
    for (int i = 0; i < 5; ++i) {
        seed.append(simRecord(QStringLiteral("PLANT_SIM_002"), 2000 + i, 3000 + i));
    }
    QVERIFY2(repo.insertBatch(seed, &error), qPrintable(error));
    QCOMPARE(scalarInt(db.database(), QStringLiteral("SELECT COUNT(*) FROM telemetry_records")), 157);

    // Default query: newest first, bounded by the requested limit.
    {
        TelemetryQuery request;
        request.limit = 50;
        const TelemetryQueryResult result = repo.query(request);
        QVERIFY2(result.ok, qPrintable(result.error));
        QCOMPARE(result.totalCount, 157);
        QCOMPARE(result.records.size(), 50);
        for (int i = 1; i < result.records.size(); ++i) {
            QVERIFY(result.records.at(i - 1).timestamp >= result.records.at(i).timestamp);
        }
        QCOMPARE(result.records.at(0).timestamp, qint64(3004));
        QCOMPARE(result.records.at(0).deviceId, QStringLiteral("PLANT_SIM_002"));
    }

    // Ascending/descending order and tie-break by id.
    {
        TelemetryQuery ascending;
        ascending.hasStartTimestamp = true;
        ascending.startTimestamp = 2500;
        ascending.hasEndTimestamp = true;
        ascending.endTimestamp = 2500;
        ascending.ascending = true;
        const TelemetryQueryResult up = repo.query(ascending);
        QVERIFY2(up.ok, qPrintable(up.error));
        QCOMPARE(up.totalCount, 2);
        QCOMPARE(up.records.size(), 2);
        QCOMPARE(up.records.at(0).seq, qint64(900));
        QCOMPARE(up.records.at(1).seq, qint64(901));
        QVERIFY(up.records.at(0).id < up.records.at(1).id);

        TelemetryQuery descending = ascending;
        descending.ascending = false;
        const TelemetryQueryResult down = repo.query(descending);
        QVERIFY2(down.ok, qPrintable(down.error));
        QCOMPARE(down.records.size(), 2);
        QCOMPARE(down.records.at(0).seq, qint64(901));
        QCOMPARE(down.records.at(1).seq, qint64(900));
        QVERIFY(down.records.at(0).id > down.records.at(1).id);
    }

    // Device filter.
    {
        TelemetryQuery request;
        request.deviceId = QStringLiteral("PLANT_HW_001");
        request.limit = 100;
        const TelemetryQueryResult result = repo.query(request);
        QVERIFY2(result.ok, qPrintable(result.error));
        QCOMPARE(result.totalCount, 20);
        QCOMPARE(result.records.size(), 20);
        for (const TelemetryRecord &record : result.records) {
            QCOMPARE(record.deviceId, QStringLiteral("PLANT_HW_001"));
            QVERIFY(record.source == MqttSource::Hardware);
            QVERIFY(!record.hasSoilMoisture);
        }
        QCOMPARE(result.records.at(0).timestamp, qint64(2019));
        QCOMPARE(result.records.at(19).timestamp, qint64(2000));
    }

    // Source filters.
    {
        TelemetryQuery hardware;
        hardware.sourceFilter = TelemetrySourceFilter::Hardware;
        hardware.limit = 100;
        const TelemetryQueryResult hw = repo.query(hardware);
        QVERIFY2(hw.ok, qPrintable(hw.error));
        QCOMPARE(hw.totalCount, 20);
        for (const TelemetryRecord &record : hw.records) {
            QVERIFY(record.source == MqttSource::Hardware);
        }

        TelemetryQuery simulation;
        simulation.sourceFilter = TelemetrySourceFilter::Simulation;
        simulation.limit = 100;
        simulation.offset = 100;
        const TelemetryQueryResult sim = repo.query(simulation);
        QVERIFY2(sim.ok, qPrintable(sim.error));
        QCOMPARE(sim.totalCount, 137);
        QCOMPARE(sim.records.size(), 37); // 137 - offset 100
        for (const TelemetryRecord &record : sim.records) {
            QVERIFY(record.source == MqttSource::Simulation);
        }
    }

    // Inclusive time range filter + sort direction.
    {
        TelemetryQuery request;
        request.hasStartTimestamp = true;
        request.startTimestamp = 1005;
        request.hasEndTimestamp = true;
        request.endTimestamp = 1010;
        request.ascending = true;
        const TelemetryQueryResult result = repo.query(request);
        QVERIFY2(result.ok, qPrintable(result.error));
        QCOMPARE(result.totalCount, 6);
        QCOMPARE(result.records.size(), 6);
        for (int i = 0; i < 6; ++i) {
            QCOMPARE(result.records.at(i).timestamp, qint64(1005 + i));
        }
        request.ascending = false;
        const TelemetryQueryResult reversed = repo.query(request);
        QVERIFY2(reversed.ok, qPrintable(reversed.error));
        for (int i = 0; i < 6; ++i) {
            QCOMPARE(reversed.records.at(i).timestamp, qint64(1010 - i));
        }
    }

    // Combined device + source + time range filter.
    {
        TelemetryQuery request;
        request.deviceId = QStringLiteral("PLANT_SIM_001");
        request.sourceFilter = TelemetrySourceFilter::Simulation;
        request.hasStartTimestamp = true;
        request.startTimestamp = 1100;
        request.hasEndTimestamp = true;
        request.endTimestamp = 1120;
        request.ascending = true;
        const TelemetryQueryResult result = repo.query(request);
        QVERIFY2(result.ok, qPrintable(result.error));
        QCOMPARE(result.totalCount, 21);
        QCOMPARE(result.records.size(), 21);
        for (int i = 0; i < 21; ++i) {
            QCOMPARE(result.records.at(i).timestamp, qint64(1100 + i));
            QCOMPARE(result.records.at(i).deviceId, QStringLiteral("PLANT_SIM_001"));
            QVERIFY(result.records.at(i).source == MqttSource::Simulation);
        }
    }

    // Pagination: 4 pages of 50 (50+50+50+7), no duplicates, global order.
    {
        QSet<qint64> seenIds;
        int combined = 0;
        qint64 previousTimestamp = std::numeric_limits<qint64>::max();
        const int expectedSizes[4] = {50, 50, 50, 7};
        for (int page = 0; page < 4; ++page) {
            TelemetryQuery request;
            request.limit = 50;
            request.offset = page * 50;
            request.ascending = false;
            const TelemetryQueryResult result = repo.query(request);
            QVERIFY2(result.ok, qPrintable(result.error));
            QCOMPARE(result.totalCount, 157);
            QCOMPARE(result.records.size(), expectedSizes[page]);
            for (const TelemetryRecord &record : result.records) {
                QVERIFY(!seenIds.contains(record.id));
                seenIds.insert(record.id);
                QVERIFY(record.timestamp <= previousTimestamp);
                previousTimestamp = record.timestamp;
                ++combined;
            }
        }
        QCOMPARE(combined, 157);
        QCOMPARE(seenIds.size(), 157);
    }
    {
        TelemetryQuery lastPage;
        lastPage.limit = 50;
        lastPage.offset = 150;
        const TelemetryQueryResult result = repo.query(lastPage);
        QVERIFY(result.ok);
        QCOMPARE(result.records.size(), 7);

        TelemetryQuery beyond;
        beyond.limit = 50;
        beyond.offset = 500;
        const TelemetryQueryResult emptyPage = repo.query(beyond);
        QVERIFY2(emptyPage.ok, qPrintable(emptyPage.error));
        QCOMPARE(emptyPage.totalCount, 157);
        QCOMPARE(emptyPage.records.size(), 0);
    }

    // Empty result set is a successful query, not an error.
    {
        TelemetryQuery request;
        request.hasStartTimestamp = true;
        request.startTimestamp = 9000;
        request.hasEndTimestamp = true;
        request.endTimestamp = 9100;
        const TelemetryQueryResult result = repo.query(request);
        QVERIFY2(result.ok, qPrintable(result.error));
        QCOMPARE(result.totalCount, 0);
        QCOMPARE(result.records.size(), 0);
    }

    // Invalid query parameters fail explicitly in Chinese with no records.
    auto expectQueryError = [&](const TelemetryQuery &request, const QString &expectedText) {
        const TelemetryQueryResult result = repo.query(request);
        QVERIFY(!result.ok);
        QVERIFY(result.records.isEmpty());
        QVERIFY2(result.error.contains(QStringLiteral("查询遥测记录失败")),
                 qPrintable(result.error));
        QVERIFY2(result.error.contains(expectedText),
                 qPrintable(result.error + QStringLiteral(" expected=") + expectedText));
    };

    TelemetryQuery bad;
    bad.limit = 0;
    expectQueryError(bad, QStringLiteral("1~1000"));
    bad.limit = 1001;
    expectQueryError(bad, QStringLiteral("1~1000"));
    bad = TelemetryQuery();
    bad.offset = -1;
    expectQueryError(bad, QStringLiteral("偏移量"));
    bad = TelemetryQuery();
    bad.hasStartTimestamp = true;
    bad.startTimestamp = 2000;
    bad.hasEndTimestamp = true;
    bad.endTimestamp = 1000;
    expectQueryError(bad, QStringLiteral("开始时间不能晚于结束时间"));
    bad = TelemetryQuery();
    bad.deviceId = QStringLiteral("bad device id!");
    expectQueryError(bad, QStringLiteral("设备 ID"));
    bad = TelemetryQuery();
    bad.sourceFilter = static_cast<TelemetrySourceFilter>(99);
    expectQueryError(bad, QStringLiteral("数据来源"));
    bad = TelemetryQuery();
    bad.hasStartTimestamp = true;
    bad.startTimestamp = -1;
    expectQueryError(bad, QStringLiteral("开始时间"));
    bad = TelemetryQuery();
    bad.hasEndTimestamp = true;
    bad.endTimestamp = -5;
    expectQueryError(bad, QStringLiteral("结束时间"));

    // Distinct device IDs for the UI filter.
    QStringList ids;
    QVERIFY2(repo.distinctDeviceIds(&ids, &error), qPrintable(error));
    QCOMPARE(ids, QStringList() << QStringLiteral("PLANT_HW_001")
                                << QStringLiteral("PLANT_SIM_001")
                                << QStringLiteral("PLANT_SIM_002"));

    // Database closed: explicit query error, not silent empty success.
    db.close();
    const TelemetryQueryResult closedResult = repo.query(TelemetryQuery());
    QVERIFY(!closedResult.ok);
    QVERIFY2(closedResult.error.contains(QStringLiteral("数据库尚未打开")),
             qPrintable(closedResult.error));
    QVERIFY(!repo.distinctDeviceIds(&ids, &error));
    QVERIFY2(error.contains(QStringLiteral("数据库尚未打开")), qPrintable(error));
}

void TestDb::irrigationRepositorySimulationPersistence()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = dir.filePath(QStringLiteral("irrigation.db"));
    const QDateTime firstTime = QDateTime::fromString(QStringLiteral("2026-12-28 10:15:30"),
                                                      QStringLiteral("yyyy-MM-dd HH:mm:ss"));
    const QDateTime secondTime = QDateTime::fromString(QStringLiteral("2026-12-28 10:20:00"),
                                                       QStringLiteral("yyyy-MM-dd HH:mm:ss"));
    qint64 firstId = -1;

    {
        DatabaseManager db(path);
        QVERIFY(db.open());
        IrrigationRepository repo(&db);
        QString error;

        IrrigationRecord record = makeSimulatedIrrigationRecord(firstTime);
        QCOMPARE(record.timestamp, QStringLiteral("2026-12-28 10:15:30"));
        QCOMPARE(record.source, QStringLiteral("simulation"));
        QVERIFY(record.triggerType.contains(QStringLiteral("模拟")));
        QVERIFY(record.triggerType.contains(QStringLiteral("未下发命令")));
        QVERIFY(record.result.contains(QStringLiteral("仅模拟")));
        QVERIFY(record.result.contains(QStringLiteral("不代表真实硬件执行")));
        QVERIFY(!record.hasDuration);
        QVERIFY(record.remark.contains(QStringLiteral("未向 MQTT 发布命令")));
        QVERIFY(record.remark.contains(QStringLiteral("未控制真实水泵")));
        QVERIFY(validateIrrigationRecord(record).isEmpty());

        QVERIFY2(repo.insert(&record, &error), qPrintable(error));
        QVERIFY(record.id > 0);
        firstId = record.id;

        // Invalid irrigation records are rejected and not stored.
        auto expectRejected = [&](IrrigationRecord bad, const QString &expectedText) {
            QString rejectError;
            QVERIFY2(!repo.insert(&bad, &rejectError), "invalid irrigation record must be rejected");
            QVERIFY2(rejectError.contains(QStringLiteral("灌溉记录数据非法")),
                     qPrintable(rejectError));
            QVERIFY2(rejectError.contains(expectedText),
                     qPrintable(rejectError + QStringLiteral(" expected=") + expectedText));
        };

        IrrigationRecord bad = record;
        bad.id = -1;
        bad.triggerType = QStringLiteral("自动执行（未下发命令）");
        expectRejected(bad, QStringLiteral("模拟"));

        bad = record;
        bad.id = -1;
        bad.result = QStringLiteral("已记录");
        expectRejected(bad, QStringLiteral("模拟"));

        bad = record;
        bad.id = -1;
        bad.timestamp = QStringLiteral("2026/12/28 10:15:30");
        expectRejected(bad, QStringLiteral("时间格式"));

        bad = record;
        bad.id = -1;
        bad.result = QStringLiteral("   ");
        expectRejected(bad, QStringLiteral("执行结果不能为空"));

        bad = record;
        bad.id = -1;
        bad.triggerType = QStringLiteral("   ");
        expectRejected(bad, QStringLiteral("触发方式不能为空"));

        bad = record;
        bad.id = -1;
        bad.source = QStringLiteral("cloud");
        expectRejected(bad, QStringLiteral("来源"));

        bad = record;
        bad.id = -1;
        bad.hasDuration = true;
        bad.durationSeconds = 0;
        expectRejected(bad, QStringLiteral("灌溉时长"));

        bad = record;
        bad.id = -1;
        bad.hasDuration = true;
        bad.durationSeconds = -5;
        expectRejected(bad, QStringLiteral("灌溉时长"));

        QCOMPARE(scalarInt(db.database(),
                           QStringLiteral("SELECT COUNT(*) FROM irrigation_records")), 1);

        // Second simulated record sorts newest first on load.
        IrrigationRecord second = makeSimulatedIrrigationRecord(secondTime);
        QVERIFY2(repo.insert(&second, &error), qPrintable(error));
        QVector<IrrigationRecord> loaded;
        QVERIFY2(repo.loadRecent(10, &loaded, &error), qPrintable(error));
        QCOMPARE(loaded.size(), 2);
        QCOMPARE(loaded.at(0).timestamp, QStringLiteral("2026-12-28 10:20:00"));
        QCOMPARE(loaded.at(1).timestamp, QStringLiteral("2026-12-28 10:15:30"));
        QCOMPARE(loaded.at(1).id, firstId);
        QCOMPARE(loaded.at(0).source, QStringLiteral("simulation"));
        QCOMPARE(loaded.at(1).source, QStringLiteral("simulation"));
        QVERIFY(loaded.at(0).triggerType.contains(QStringLiteral("模拟")));
        QVERIFY(loaded.at(0).result.contains(QStringLiteral("仅模拟")));
        QVERIFY(!loaded.at(0).hasDuration);
        QVERIFY(loaded.at(0).remark.contains(QStringLiteral("未向 MQTT 发布命令")));

        // Invalid load limits fail explicitly.
        QVERIFY(!repo.loadRecent(0, &loaded, &error));
        QVERIFY2(error.contains(QStringLiteral("1~1000")), qPrintable(error));
        QVERIFY(!repo.loadRecent(1001, &loaded, &error));
        QVERIFY2(error.contains(QStringLiteral("1~1000")), qPrintable(error));
        QVERIFY(!repo.loadRecent(10, nullptr, &error));
        QVERIFY2(error.contains(QStringLiteral("输出参数为空")), qPrintable(error));
    }

    // Restart: simulated records persist with their simulation marking.
    {
        DatabaseManager db2(path);
        QString error;
        QVERIFY2(db2.open(&error), qPrintable(error));
        IrrigationRepository repo(&db2);
        QVector<IrrigationRecord> loaded;
        QVERIFY2(repo.loadRecent(10, &loaded, &error), qPrintable(error));
        QCOMPARE(loaded.size(), 2);
        for (const IrrigationRecord &record : loaded) {
            QCOMPARE(record.source, QStringLiteral("simulation"));
            QVERIFY(record.triggerType.contains(QStringLiteral("模拟")));
            QVERIFY(record.result.contains(QStringLiteral("仅模拟")));
            QVERIFY(record.remark.contains(QStringLiteral("未向 MQTT 发布命令")));
            QVERIFY(record.remark.contains(QStringLiteral("未控制真实水泵")));
            QVERIFY(validateIrrigationRecord(record).isEmpty());
        }
        QCOMPARE(loaded.at(0).timestamp, QStringLiteral("2026-12-28 10:20:00"));
        QCOMPARE(loaded.at(1).timestamp, QStringLiteral("2026-12-28 10:15:30"));

        // Closed database: explicit failures for write and read.
        db2.close();
        IrrigationRecord offline = makeSimulatedIrrigationRecord(firstTime);
        QVERIFY(!repo.insert(&offline, &error));
        QVERIFY2(error.contains(QStringLiteral("数据库尚未打开")), qPrintable(error));
        QVERIFY(!repo.loadRecent(10, &loaded, &error));
        QVERIFY2(error.contains(QStringLiteral("数据库尚未打开")), qPrintable(error));
    }
}

void TestDb::migrationV1ToV2PreservesData()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = dir.filePath(QStringLiteral("legacy-v1.db"));

    // Build a real schema-v1 database (same tables/columns/indexes that the
    // previous release validated) with one legacy irrigation row, then open it
    // with the v2 program. The upgrade must ADD columns/indexes in place, keep
    // the legacy row readable, and never drop or rebuild the table.
    createRawDatabase(path, QStringList()
        << QStringLiteral("CREATE TABLE plants (id INTEGER PRIMARY KEY, name TEXT, type TEXT,"
                          " temperature_min REAL, temperature_max REAL, air_humidity_min REAL,"
                          " air_humidity_max REAL, soil_moisture_min REAL, soil_moisture_max REAL,"
                          " light_requirement TEXT, remark TEXT, created_at TEXT, updated_at TEXT)")
        << QStringLiteral("CREATE TABLE threshold_config (id INTEGER PRIMARY KEY,"
                          " temperature_min REAL, temperature_max REAL, air_humidity_min REAL,"
                          " air_humidity_max REAL, soil_moisture_min REAL, soil_moisture_max REAL,"
                          " light_min REAL, light_max REAL, updated_at TEXT)")
        << QStringLiteral("CREATE TABLE telemetry_records (id INTEGER PRIMARY KEY,"
                          " device_id TEXT, source TEXT, timestamp INTEGER, seq INTEGER,"
                          " temperature REAL, air_humidity REAL, light REAL, soil_moisture REAL,"
                          " has_temperature INTEGER, has_air_humidity INTEGER, has_light INTEGER,"
                          " has_soil_moisture INTEGER, received_at TEXT)")
        << QStringLiteral("CREATE TABLE irrigation_records (id INTEGER PRIMARY KEY AUTOINCREMENT,"
                          " timestamp TEXT NOT NULL, trigger_type TEXT NOT NULL, duration INTEGER,"
                          " result TEXT NOT NULL, source TEXT NOT NULL,"
                          " remark TEXT NOT NULL DEFAULT '')")
        << QStringLiteral("CREATE INDEX idx_plants_name ON plants(name)")
        << QStringLiteral("CREATE INDEX idx_telemetry_device_timestamp"
                          " ON telemetry_records(device_id, timestamp)")
        << QStringLiteral("CREATE INDEX idx_telemetry_timestamp ON telemetry_records(timestamp)")
        << QStringLiteral("CREATE INDEX idx_telemetry_source_timestamp"
                          " ON telemetry_records(source, timestamp)")
        << QStringLiteral("CREATE INDEX idx_irrigation_timestamp ON irrigation_records(timestamp)")
        << QStringLiteral("INSERT INTO irrigation_records (timestamp, trigger_type, duration,"
                          " result, source, remark) VALUES ('2026-12-28 09:00:00',"
                          " '模拟执行（未下发命令）', NULL,"
                          " '已记录（仅模拟，不代表真实硬件执行）', 'simulation', 'legacy-v1-row')")
        << QStringLiteral("PRAGMA user_version = 1"));

    {
        DatabaseManager db(path);
        QString error;
        QVERIFY2(db.open(&error), qPrintable(error));
        QCOMPARE(db.schemaVersion(), 3);
        QCOMPARE(scalarInt(db.database(), QStringLiteral("PRAGMA user_version")), 3);

        // v2 columns and indexes exist after the in-place ALTER TABLE migration;
        // the v3 alarm_records table is added by the same upgrade chain.
        QVERIFY(queryStrings(db.database(),
                    QStringLiteral("SELECT name FROM sqlite_master WHERE type='table'"
                                   " AND name='alarm_records'")).contains(QStringLiteral("alarm_records")));
        const QStringList columns = queryStrings(db.database(),
            QStringLiteral("SELECT name FROM pragma_table_info('irrigation_records')"));
        QVERIFY(columns.contains(QStringLiteral("device_id")));
        QVERIFY(columns.contains(QStringLiteral("command_id")));
        QVERIFY(columns.contains(QStringLiteral("mode")));
        QVERIFY(columns.contains(QStringLiteral("ack_result")));
        QVERIFY(columns.contains(QStringLiteral("failure_reason")));
        const QStringList indexes = queryStrings(db.database(),
            QStringLiteral("SELECT name FROM sqlite_master WHERE type='index'"
                           " AND tbl_name='irrigation_records' AND name LIKE 'idx_%' ORDER BY name"));
        QVERIFY(indexes.contains(QStringLiteral("idx_irrigation_device_timestamp")));
        QVERIFY(indexes.contains(QStringLiteral("idx_irrigation_command_id")));
        QVERIFY(indexes.contains(QStringLiteral("idx_irrigation_timestamp")));
        QCOMPARE(scalarInt(db.database(),
                           QStringLiteral("SELECT COUNT(*) FROM irrigation_records")), 1);

        // Legacy row is preserved with safe defaults.
        IrrigationRepository repo(&db);
        QVector<IrrigationRecord> loaded;
        QVERIFY2(repo.loadRecent(10, &loaded, &error), qPrintable(error));
        QCOMPARE(loaded.size(), 1);
        QCOMPARE(loaded.at(0).timestamp, QStringLiteral("2026-12-28 09:00:00"));
        QCOMPARE(loaded.at(0).source, QStringLiteral("simulation"));
        QVERIFY(loaded.at(0).deviceId.isEmpty());
        QVERIFY(loaded.at(0).commandId.isEmpty());
        QCOMPARE(loaded.at(0).mode, QStringLiteral("manual"));
        QVERIFY(loaded.at(0).ackResult.isEmpty());
        QVERIFY(loaded.at(0).failureReason.isEmpty());
        QCOMPARE(loaded.at(0).remark, QStringLiteral("legacy-v1-row"));

        // New control-loop record with all v2 fields can be inserted and read.
        IrrigationRecord control;
        control.timestamp = QStringLiteral("2026-12-28 10:00:00");
        control.deviceId = QStringLiteral("PLANT_SIM_IRR_001");
        control.commandId = QStringLiteral("irr-1798276000000-1");
        control.mode = QStringLiteral("automatic");
        control.triggerType = QStringLiteral("自动灌溉（模拟设备）");
        control.hasDuration = true;
        control.durationSeconds = 5;
        control.result = QStringLiteral("执行成功（仅模拟，灌溉时长 5 秒，不代表真实硬件执行）");
        control.source = QStringLiteral("simulation");
        control.ackResult = QStringLiteral("success");
        control.failureReason.clear();
        control.remark = QStringLiteral("仅模拟");
        QVERIFY2(repo.insert(&control, &error), qPrintable(error));
        QVERIFY(control.id > 1);

        QVERIFY2(repo.loadRecent(10, &loaded, &error), qPrintable(error));
        QCOMPARE(loaded.size(), 2);
        QCOMPARE(loaded.at(0).commandId, QStringLiteral("irr-1798276000000-1"));
        QCOMPARE(loaded.at(0).deviceId, QStringLiteral("PLANT_SIM_IRR_001"));
        QCOMPARE(loaded.at(0).mode, QStringLiteral("automatic"));
        QCOMPARE(loaded.at(0).ackResult, QStringLiteral("success"));
        QCOMPARE(loaded.at(0).durationSeconds, 5);
        QVERIFY(loaded.at(0).source == QStringLiteral("simulation"));

        // Invalid v2 metadata is rejected by validation.
        auto expectRejected = [&](IrrigationRecord bad, const QString &expected) {
            bad.id = -1;
            QString rejectError;
            QVERIFY(!repo.insert(&bad, &rejectError));
            QVERIFY2(rejectError.contains(expected), qPrintable(rejectError));
        };
        IrrigationRecord bad = control;
        bad.mode = QStringLiteral("bogus");
        expectRejected(bad, QStringLiteral("manual 或 automatic"));
        bad = control;
        bad.ackResult = QStringLiteral("accepted");
        expectRejected(bad, QStringLiteral("ACK 结果标识无效"));
        bad = control;
        bad.deviceId = QStringLiteral("bad device id!");
        expectRejected(bad, QStringLiteral("设备 ID 无效"));
        bad = control;
        bad.commandId = QStringLiteral("bad command id!");
        expectRejected(bad, QStringLiteral("命令 ID 格式无效"));
    }

    // Reopen v2 database: schema check passes and both rows persist.
    {
        DatabaseManager db2(path);
        QString error;
        QVERIFY2(db2.open(&error), qPrintable(error));
        QCOMPARE(db2.schemaVersion(), 3);
        IrrigationRepository repo(&db2);
        QVector<IrrigationRecord> loaded;
        QVERIFY2(repo.loadRecent(10, &loaded, &error), qPrintable(error));
        QCOMPARE(loaded.size(), 2);
        QCOMPARE(loaded.at(0).mode, QStringLiteral("automatic"));
        QCOMPARE(loaded.at(1).timestamp, QStringLiteral("2026-12-28 09:00:00"));
    }
}

void TestDb::migrationV2ToV3PreservesData()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = dir.filePath(QStringLiteral("legacy-v2.db"));

    // Real schema-v2 layout (v1 tables + v2 irrigation columns/indexes) with
    // one existing control-loop irrigation row, then upgrade in place to v3.
    createRawDatabase(path, QStringList()
        << QStringLiteral("CREATE TABLE plants (id INTEGER PRIMARY KEY, name TEXT, type TEXT,"
                          " temperature_min REAL, temperature_max REAL, air_humidity_min REAL,"
                          " air_humidity_max REAL, soil_moisture_min REAL, soil_moisture_max REAL,"
                          " light_requirement TEXT, remark TEXT, created_at TEXT, updated_at TEXT)")
        << QStringLiteral("CREATE TABLE threshold_config (id INTEGER PRIMARY KEY,"
                          " temperature_min REAL, temperature_max REAL, air_humidity_min REAL,"
                          " air_humidity_max REAL, soil_moisture_min REAL, soil_moisture_max REAL,"
                          " light_min REAL, light_max REAL, updated_at TEXT)")
        << QStringLiteral("CREATE TABLE telemetry_records (id INTEGER PRIMARY KEY,"
                          " device_id TEXT, source TEXT, timestamp INTEGER, seq INTEGER,"
                          " temperature REAL, air_humidity REAL, light REAL, soil_moisture REAL,"
                          " has_temperature INTEGER, has_air_humidity INTEGER, has_light INTEGER,"
                          " has_soil_moisture INTEGER, received_at TEXT)")
        << QStringLiteral("CREATE TABLE irrigation_records (id INTEGER PRIMARY KEY AUTOINCREMENT,"
                          " timestamp TEXT NOT NULL, trigger_type TEXT NOT NULL, duration INTEGER,"
                          " result TEXT NOT NULL, source TEXT NOT NULL,"
                          " remark TEXT NOT NULL DEFAULT '', device_id TEXT NOT NULL DEFAULT '',"
                          " command_id TEXT NOT NULL DEFAULT '', mode TEXT NOT NULL DEFAULT 'manual',"
                          " ack_result TEXT NOT NULL DEFAULT '',"
                          " failure_reason TEXT NOT NULL DEFAULT '')")
        << QStringLiteral("CREATE INDEX idx_plants_name ON plants(name)")
        << QStringLiteral("CREATE INDEX idx_telemetry_device_timestamp"
                          " ON telemetry_records(device_id, timestamp)")
        << QStringLiteral("CREATE INDEX idx_telemetry_timestamp ON telemetry_records(timestamp)")
        << QStringLiteral("CREATE INDEX idx_telemetry_source_timestamp"
                          " ON telemetry_records(source, timestamp)")
        << QStringLiteral("CREATE INDEX idx_irrigation_timestamp ON irrigation_records(timestamp)")
        << QStringLiteral("CREATE INDEX idx_irrigation_device_timestamp"
                          " ON irrigation_records(device_id, timestamp)")
        << QStringLiteral("CREATE INDEX idx_irrigation_command_id"
                          " ON irrigation_records(command_id)")
        << QStringLiteral("INSERT INTO irrigation_records (timestamp, trigger_type, duration,"
                          " result, source, remark, device_id, command_id, mode, ack_result,"
                          " failure_reason) VALUES ('2026-12-28 11:00:00',"
                          " '手动灌溉（模拟设备）', 2,"
                          " '执行成功（仅模拟，灌溉时长 2 秒，不代表真实硬件执行）', 'simulation',"
                          " 'legacy-v2-row', 'PLANT_SIM_IRR_001', 'irr-1798276000000-1',"
                          " 'manual', 'success', '')")
        << QStringLiteral("PRAGMA user_version = 2"));

    {
        DatabaseManager db(path);
        QString error;
        QVERIFY2(db.open(&error), qPrintable(error));
        QCOMPARE(db.schemaVersion(), 3);
        QCOMPARE(scalarInt(db.database(), QStringLiteral("PRAGMA user_version")), 3);

        // Existing irrigation row is untouched.
        IrrigationRepository irrigation(&db);
        QVector<IrrigationRecord> rows;
        QVERIFY2(irrigation.loadRecent(10, &rows, &error), qPrintable(error));
        QCOMPARE(rows.size(), 1);
        QCOMPARE(rows.at(0).deviceId, QStringLiteral("PLANT_SIM_IRR_001"));
        QCOMPARE(rows.at(0).commandId, QStringLiteral("irr-1798276000000-1"));
        QCOMPARE(rows.at(0).ackResult, QStringLiteral("success"));
        QCOMPARE(rows.at(0).remark, QStringLiteral("legacy-v2-row"));

        // alarm_records table + indexes created by v3 migration.
        QVERIFY(queryStrings(db.database(),
                    QStringLiteral("SELECT name FROM sqlite_master WHERE type='table'"
                                   " AND name='alarm_records'")).contains(QStringLiteral("alarm_records")));
        const QStringList alarmIndexes = queryStrings(db.database(),
            QStringLiteral("SELECT name FROM sqlite_master WHERE type='index'"
                           " AND tbl_name='alarm_records' AND name LIKE 'idx_%' ORDER BY name"));
        QCOMPARE(alarmIndexes, QStringList() << QStringLiteral("idx_alarm_device_timestamp")
                                             << QStringLiteral("idx_alarm_timestamp"));

        AlarmRepository alarms(&db);
        AlarmRecord alarm = waterShortageAlarm(QStringLiteral("PLANT_SIM_IRR_001"),
                                               QStringLiteral("triggered"), 20.0, 25.0,
                                               QStringLiteral("2026-12-28 11:05:00"));
        QVERIFY2(alarms.insert(&alarm, &error), qPrintable(error));
        QVERIFY(alarm.id > 0);
        QVector<AlarmRecord> loadedAlarms;
        QVERIFY2(alarms.loadRecent(10, &loadedAlarms, &error), qPrintable(error));
        QCOMPARE(loadedAlarms.size(), 1);
        QCOMPARE(loadedAlarms.at(0).alarmType, QStringLiteral("water_shortage"));
        QCOMPARE(loadedAlarms.at(0).event, QStringLiteral("triggered"));
        QCOMPARE(loadedAlarms.at(0).soilMoisture, 20.0);
        QCOMPARE(loadedAlarms.at(0).threshold, 25.0);
    }

    // Reopen: v3 schema validation passes, both tables persist.
    {
        DatabaseManager db2(path);
        QString error;
        QVERIFY2(db2.open(&error), qPrintable(error));
        QCOMPARE(db2.schemaVersion(), 3);
        AlarmRepository alarms(&db2);
        QVector<AlarmRecord> loadedAlarms;
        QVERIFY2(alarms.loadRecent(10, &loadedAlarms, &error), qPrintable(error));
        QCOMPARE(loadedAlarms.size(), 1);
        IrrigationRepository irrigation(&db2);
        QVector<IrrigationRecord> rows;
        QVERIFY2(irrigation.loadRecent(10, &rows, &error), qPrintable(error));
        QCOMPARE(rows.size(), 1);
        QCOMPARE(rows.at(0).deviceId, QStringLiteral("PLANT_SIM_IRR_001"));
    }
}

void TestDb::alarmRepositoryPersistenceAndRestart()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = dir.filePath(QStringLiteral("alarms.db"));
    qint64 firstId = -1;

    {
        DatabaseManager db(path);
        QString error;
        QVERIFY2(db.open(&error), qPrintable(error));
        AlarmRepository repo(&db);
        QVector<AlarmRecord> loaded;
        QVERIFY2(repo.loadRecent(10, &loaded, &error), qPrintable(error));
        QCOMPARE(loaded.size(), 0);

        // Water shortage trigger.
        AlarmRecord triggered = waterShortageAlarm(QStringLiteral("PLANT_SIM_IRR_001"),
                                                    QStringLiteral("triggered"), 20.0, 25.0,
                                                    QStringLiteral("2026-12-28 10:00:00"));
        QVERIFY2(repo.insert(&triggered, &error), qPrintable(error));
        QVERIFY(triggered.id > 0);
        firstId = triggered.id;

        // External MQTT alarm (nullable soil moisture/threshold, hardware source).
        AlarmRecord mqttAlarm;
        mqttAlarm.timestamp = QStringLiteral("2026-12-28 10:01:00");
        mqttAlarm.deviceId = QStringLiteral("PLANT_HW_001");
        mqttAlarm.alarmType = QStringLiteral("mqtt_alarm");
        mqttAlarm.event = QStringLiteral("triggered");
        mqttAlarm.level = QStringLiteral("critical");
        mqttAlarm.source = QStringLiteral("hardware");
        mqttAlarm.message = QStringLiteral("设备温度过高");
        mqttAlarm.createdAt = QStringLiteral("2026-12-28T10:01:00.000");
        QVERIFY2(repo.insert(&mqttAlarm, &error), qPrintable(error));

        // Water shortage recovery at the same second as another record: id DESC tie-break.
        AlarmRecord recovered = waterShortageAlarm(QStringLiteral("PLANT_SIM_IRR_001"),
                                                    QStringLiteral("recovered"), 75.0, 70.0,
                                                    QStringLiteral("2026-12-28 10:00:00"));
        QVERIFY2(repo.insert(&recovered, &error), qPrintable(error));

        QVERIFY2(repo.loadRecent(10, &loaded, &error), qPrintable(error));
        QCOMPARE(loaded.size(), 3);
        // Newest first: 10:01 MQTT alarm, then 10:00 recovery (higher id) then trigger.
        QCOMPARE(loaded.at(0).alarmType, QStringLiteral("mqtt_alarm"));
        QCOMPARE(loaded.at(0).deviceId, QStringLiteral("PLANT_HW_001"));
        QCOMPARE(loaded.at(0).level, QStringLiteral("critical"));
        QCOMPARE(loaded.at(0).source, QStringLiteral("hardware"));
        QVERIFY(!loaded.at(0).hasSoilMoisture);
        QVERIFY(!loaded.at(0).hasThreshold);
        QCOMPARE(loaded.at(0).soilMoisture, 0.0);
        QCOMPARE(loaded.at(0).threshold, 0.0);
        QCOMPARE(loaded.at(0).message, QStringLiteral("设备温度过高"));
        QCOMPARE(loaded.at(1).id, recovered.id);
        QCOMPARE(loaded.at(1).event, QStringLiteral("recovered"));
        QCOMPARE(loaded.at(1).level, QStringLiteral("info"));
        QCOMPARE(loaded.at(1).threshold, 70.0);
        QCOMPARE(loaded.at(2).id, firstId);
        QCOMPARE(loaded.at(2).alarmType, QStringLiteral("water_shortage"));
        QCOMPARE(loaded.at(2).soilMoisture, 20.0);
        QVERIFY(loaded.at(2).hasSoilMoisture && loaded.at(2).hasThreshold);

        QVector<AlarmRecord> limited;
        QVERIFY2(repo.loadRecent(2, &limited, &error), qPrintable(error));
        QCOMPARE(limited.size(), 2);
        QCOMPARE(limited.at(0).alarmType, QStringLiteral("mqtt_alarm"));
        QCOMPARE(limited.at(1).id, recovered.id);

        // Invalid alarms are rejected and not stored.
        auto expectRejected = [&](AlarmRecord bad, const QString &expected) {
            bad.id = -1;
            const int before = scalarInt(db.database(),
                                         QStringLiteral("SELECT COUNT(*) FROM alarm_records"));
            QString rejectError;
            QVERIFY(!repo.insert(&bad, &rejectError));
            QVERIFY2(rejectError.contains(QStringLiteral("告警记录数据非法")),
                     qPrintable(rejectError));
            QVERIFY2(rejectError.contains(expected), qPrintable(rejectError));
            QCOMPARE(scalarInt(db.database(),
                               QStringLiteral("SELECT COUNT(*) FROM alarm_records")), before);
        };
        AlarmRecord bad = triggered;
        bad.alarmType = QStringLiteral("unknown");
        expectRejected(bad, QStringLiteral("water_shortage 或 mqtt_alarm"));
        bad = triggered;
        bad.event = QStringLiteral("ack");
        expectRejected(bad, QStringLiteral("triggered 或 recovered"));
        bad = triggered;
        bad.level = QStringLiteral("debug");
        expectRejected(bad, QStringLiteral("info、warning 或 critical"));
        bad = triggered;
        bad.source = QStringLiteral("hardware");
        expectRejected(bad, QStringLiteral("仅允许来自 simulation"));
        bad = triggered;
        bad.hasSoilMoisture = false;
        bad.soilMoisture = 0.0;
        expectRejected(bad, QStringLiteral("必须包含土壤湿度与阈值"));
        bad = triggered;
        bad.soilMoisture = 101.0;
        expectRejected(bad, QStringLiteral("0~100"));
        bad = triggered;
        bad.message = QStringLiteral("soil low");
        expectRejected(bad, QStringLiteral("明确标注“模拟”"));
        bad = triggered;
        bad.message = QStringLiteral("   ");
        expectRejected(bad, QStringLiteral("告警内容不能为空"));
        bad = triggered;
        bad.deviceId = QStringLiteral("bad id!");
        expectRejected(bad, QStringLiteral("设备 ID 无效"));
        bad = triggered;
        bad.timestamp = QStringLiteral("2026/12/28 10:00:00");
        expectRejected(bad, QStringLiteral("时间格式无效"));
        bad = mqttAlarm;
        bad.event = QStringLiteral("recovered");
        expectRejected(bad, QStringLiteral("只能为 triggered"));

        // Invalid load arguments and closed database fail explicitly.
        QVERIFY(!repo.loadRecent(0, &loaded, &error));
        QVERIFY2(error.contains(QStringLiteral("1~1000")), qPrintable(error));
        QVERIFY(!repo.loadRecent(10, nullptr, &error));
        QVERIFY2(error.contains(QStringLiteral("输出参数为空")), qPrintable(error));
        db.close();
        AlarmRecord offline = triggered;
        offline.id = -1;
        QVERIFY(!repo.insert(&offline, &error));
        QVERIFY2(error.contains(QStringLiteral("数据库尚未打开")), qPrintable(error));
        QVERIFY(!repo.loadRecent(10, &loaded, &error));
        QVERIFY2(error.contains(QStringLiteral("数据库尚未打开")), qPrintable(error));
    }

    // Restart: all three alarm records persist with full fields.
    {
        DatabaseManager db2(path);
        QString error;
        QVERIFY2(db2.open(&error), qPrintable(error));
        QCOMPARE(db2.schemaVersion(), 3);
        AlarmRepository repo(&db2);
        QVector<AlarmRecord> loaded;
        QVERIFY2(repo.loadRecent(10, &loaded, &error), qPrintable(error));
        QCOMPARE(loaded.size(), 3);
        QCOMPARE(loaded.at(0).alarmType, QStringLiteral("mqtt_alarm"));
        bool sawTriggered = false;
        bool sawRecovered = false;
        for (const AlarmRecord &record : loaded) {
            QVERIFY(validateAlarmRecord(record).isEmpty());
            if (record.alarmType == QLatin1String("water_shortage")) {
                if (record.event == QLatin1String("triggered")) {
                    sawTriggered = true;
                    QCOMPARE(record.soilMoisture, 20.0);
                    QCOMPARE(record.threshold, 25.0);
                } else {
                    sawRecovered = true;
                    QCOMPARE(record.soilMoisture, 75.0);
                    QCOMPARE(record.threshold, 70.0);
                }
            }
        }
        QVERIFY(sawTriggered && sawRecovered);
    }
}

void TestDb::walDataSurvivesAbnormalRestart()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString livePath = dir.filePath(QStringLiteral("live/plantcare.db"));
    const QString copyPath = dir.filePath(QStringLiteral("recovered/plantcare.db"));
    QVERIFY(QDir().mkpath(QFileInfo(copyPath).absolutePath()));

    DatabaseManager live(livePath);
    QString error;
    QVERIFY2(live.open(&error), qPrintable(error));

    PlantRepository plants(&live);
    PlantProfile plant = validPlant(QStringLiteral("异常退出恢复植物"));
    QVERIFY2(plants.insert(&plant, &error), qPrintable(error));

    ThresholdRepository thresholds(&live);
    CareThresholds custom = CareThresholds::defaults();
    custom.soilMoistureMin = 22.0;
    custom.soilMoistureMax = 68.0;
    QVERIFY2(thresholds.save(custom, &error), qPrintable(error));

    TelemetryRepository telemetry(&live);
    QVERIFY2(telemetry.insert(simRecord(QStringLiteral("PLANT_SIM_001"), 5, 1798272000), nullptr, &error),
             qPrintable(error));
    QVERIFY2(telemetry.insert(hardwareRecord(QStringLiteral("PLANT_HW_001"), 6, 1798272001), nullptr, &error),
             qPrintable(error));

    IrrigationRepository irrigation(&live);
    IrrigationRecord irrigationRecord = makeSimulatedIrrigationRecord(
        QDateTime::fromString(QStringLiteral("2026-12-28 11:00:00"),
                              QStringLiteral("yyyy-MM-dd HH:mm:ss")));
    QVERIFY2(irrigation.insert(&irrigationRecord, &error), qPrintable(error));

    // Copy the database and WAL while the original connection is still open and
    // has never been closed/checkpointed, mimicking a live WAL after a crash.
    QVERIFY(QFileInfo::exists(livePath));
    QVERIFY(QFileInfo::exists(livePath + QStringLiteral("-wal")));
    QVERIFY2(QFileInfo(livePath + QStringLiteral("-wal")).size() > 0,
             "committed transactions should be present in the WAL before checkpoint");
    QVERIFY2(QFile::copy(livePath, copyPath), "copy main database file failed");
    QVERIFY2(QFile::copy(livePath + QStringLiteral("-wal"),
                         copyPath + QStringLiteral("-wal")),
             "copy WAL file failed");

    // Fresh connection on the copied files recovers everything from the WAL.
    {
        DatabaseManager recovered(copyPath);
        QVERIFY2(recovered.open(&error), qPrintable(error));
        QCOMPARE(recovered.schemaVersion(), 3);

        PlantRepository recoveredPlants(&recovered);
        QVector<PlantProfile> loadedPlants;
        QVERIFY2(recoveredPlants.loadAll(&loadedPlants, &error), qPrintable(error));
        QCOMPARE(loadedPlants.size(), 1);
        QCOMPARE(loadedPlants.at(0).name, QStringLiteral("异常退出恢复植物"));

        ThresholdRepository recoveredThresholds(&recovered);
        CareThresholds loadedThresholds;
        bool found = false;
        QVERIFY2(recoveredThresholds.load(&loadedThresholds, &found, &error), qPrintable(error));
        QVERIFY(found);
        QCOMPARE(loadedThresholds.soilMoistureMin, 22.0);
        QCOMPARE(loadedThresholds.soilMoistureMax, 68.0);

        TelemetryRepository recoveredTelemetry(&recovered);
        TelemetryQuery request;
        request.ascending = true;
        const TelemetryQueryResult telemetryResult = recoveredTelemetry.query(request);
        QVERIFY2(telemetryResult.ok, qPrintable(telemetryResult.error));
        QCOMPARE(telemetryResult.totalCount, 2);
        QCOMPARE(telemetryResult.records.at(0).deviceId, QStringLiteral("PLANT_SIM_001"));
        QCOMPARE(telemetryResult.records.at(0).seq, qint64(5));
        QVERIFY(telemetryResult.records.at(0).hasSoilMoisture);
        QCOMPARE(telemetryResult.records.at(0).soilMoisture, 32.5);
        QCOMPARE(telemetryResult.records.at(1).deviceId, QStringLiteral("PLANT_HW_001"));
        QVERIFY(!telemetryResult.records.at(1).hasSoilMoisture);
        QVERIFY(telemetryResult.records.at(1).hasAirHumidity);

        IrrigationRepository recoveredIrrigation(&recovered);
        QVector<IrrigationRecord> irrigationHistory;
        QVERIFY2(recoveredIrrigation.loadRecent(10, &irrigationHistory, &error), qPrintable(error));
        QCOMPARE(irrigationHistory.size(), 1);
        QCOMPARE(irrigationHistory.at(0).source, QStringLiteral("simulation"));
        QVERIFY(irrigationHistory.at(0).triggerType.contains(QStringLiteral("模拟")));

        QCOMPARE(queryStrings(recovered.database(),
                              QStringLiteral("PRAGMA integrity_check")).value(0).toLower(),
                 QStringLiteral("ok"));
    }

    live.close();
    QVERIFY(!live.isOpen());
}

QTEST_MAIN(TestDb)
#include "tst_db.moc"
