#include "databasemanager.h"

#include <QAtomicInteger>
#include <QDir>
#include <QFileInfo>
#include <QMap>
#include <QSqlError>
#include <QSqlQuery>
#include <QStandardPaths>
#include <QStringList>
#include <QVariant>

namespace PlantCare {

namespace {

QAtomicInteger<quint64> g_connectionCounter(0);

QString sqlDetail(const QSqlError &error)
{
    QString text = error.text().trimmed();
    const QString databaseText = error.databaseText().trimmed();
    if (!databaseText.isEmpty() && !text.contains(databaseText)) {
        if (!text.isEmpty()) {
            text += QStringLiteral("；");
        }
        text += databaseText;
    }
    if (text.isEmpty()) {
        text = QStringLiteral("未知 SQLite 错误");
    }
    return text;
}

} // namespace

DatabaseManager::DatabaseManager(const QString &databasePath, const QString &connectionName,
                                 QObject *parent)
    : QObject(parent)
    , m_databasePath(databasePath.trimmed().isEmpty()
                         ? defaultDatabasePath() : QDir::cleanPath(databasePath.trimmed()))
    , m_connectionName(connectionName.trimmed().isEmpty()
                           ? QStringLiteral("plantcare_db_%1")
                                 .arg(g_connectionCounter.fetchAndAddOrdered(1))
                           : connectionName.trimmed())
{
}

DatabaseManager::~DatabaseManager()
{
    close();
}

QString DatabaseManager::defaultDatabaseDirectory()
{
    return QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
}

QString DatabaseManager::defaultDatabasePath()
{
    const QString directory = defaultDatabaseDirectory();
    if (directory.isEmpty()) {
        return QString();
    }
    return QDir(directory).filePath(QStringLiteral("plantcare.db"));
}

bool DatabaseManager::isOpen() const
{
    return m_db.isValid() && m_db.isOpen();
}

QSqlDatabase DatabaseManager::database() const
{
    return m_db;
}

QString DatabaseManager::formatSqlError(const QString &context, const QSqlError &error)
{
    return QStringLiteral("%1：%2").arg(context, sqlDetail(error));
}

void DatabaseManager::releaseConnection()
{
    if (m_db.isValid()) {
        if (m_db.isOpen()) {
            m_db.close();
        }
        const QString name = m_connectionName;
        m_db = QSqlDatabase();
        if (!name.isEmpty() && QSqlDatabase::contains(name)) {
            QSqlDatabase::removeDatabase(name);
        }
    }
    m_inTransaction = false;
    m_schemaVersion = 0;
}

void DatabaseManager::close()
{
    if (m_db.isValid() && m_db.isOpen() && m_inTransaction) {
        m_db.rollback();
        m_inTransaction = false;
    }
    releaseConnection();
}

bool DatabaseManager::ensureDirectory(QString *error)
{
    if (m_databasePath.isEmpty()) {
        if (error != nullptr) {
            *error = QStringLiteral("无法确定数据库路径：系统未返回应用数据目录");
        }
        return false;
    }
    const QFileInfo info(m_databasePath);
    const QString directory = info.absolutePath();
    if (directory.isEmpty()) {
        if (error != nullptr) {
            *error = QStringLiteral("无法确定数据库目录：%1").arg(m_databasePath);
        }
        return false;
    }
    QDir dir(directory);
    if (dir.exists()) {
        return true;
    }
    if (!QDir().mkpath(directory)) {
        if (error != nullptr) {
            *error = QStringLiteral("无法创建数据库目录：%1").arg(QDir::toNativeSeparators(directory));
        }
        return false;
    }
    return true;
}

bool DatabaseManager::executeStatement(const QString &sql, QString *error)
{
    if (!isOpen()) {
        if (error != nullptr) {
            *error = QStringLiteral("数据库尚未打开");
        }
        return false;
    }
    QSqlQuery query(m_db);
    if (!query.exec(sql)) {
        if (error != nullptr) {
            *error = formatSqlError(QStringLiteral("执行 SQL 失败"), query.lastError());
        }
        return false;
    }
    return true;
}

bool DatabaseManager::configureConnection(QString *error)
{
    // WAL + NORMAL keeps frequent telemetry commits durable while avoiding a
    // full fsync for every message. busy_timeout prevents transient SQLITE_BUSY
    // failures when another connection briefly holds the write lock.
    const QStringList pragmas = {
        QStringLiteral("PRAGMA busy_timeout = 5000"),
        QStringLiteral("PRAGMA foreign_keys = ON"),
        QStringLiteral("PRAGMA journal_mode = WAL"),
        QStringLiteral("PRAGMA synchronous = NORMAL")
    };
    for (const QString &pragma : pragmas) {
        if (!executeStatement(pragma, error)) {
            if (error != nullptr) {
                *error = QStringLiteral("数据库打开失败：%1").arg(*error);
            }
            return false;
        }
    }
    return true;
}

bool DatabaseManager::readUserVersion(int *version, QString *error)
{
    QSqlQuery query(m_db);
    if (!query.exec(QStringLiteral("PRAGMA user_version")) || !query.next()) {
        if (error != nullptr) {
            *error = formatSqlError(QStringLiteral("读取数据库版本失败"), query.lastError());
        }
        return false;
    }
    if (version != nullptr) {
        *version = query.value(0).toInt();
    }
    return true;
}

bool DatabaseManager::open(QString *error)
{
    close();
    if (error != nullptr) {
        error->clear();
    }
    if (!ensureDirectory(error)) {
        return false;
    }

    m_db = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), m_connectionName);
    if (!m_db.isValid()) {
        if (error != nullptr) {
            *error = QStringLiteral("数据库打开失败：Qt SQLite 驱动（QSQLITE）不可用");
        }
        releaseConnection();
        return false;
    }
    m_db.setDatabaseName(m_databasePath);
    if (!m_db.open()) {
        if (error != nullptr) {
            *error = formatSqlError(QStringLiteral("数据库打开失败"), m_db.lastError());
        }
        releaseConnection();
        return false;
    }
    if (!configureConnection(error) || !migrateOrInitialize(error)) {
        releaseConnection();
        return false;
    }

    int version = 0;
    if (!readUserVersion(&version, error)) {
        releaseConnection();
        return false;
    }
    m_schemaVersion = version;
    return true;
}

bool DatabaseManager::migrateToV1(QString *error)
{
    const QStringList statements = {
        QStringLiteral(
            "CREATE TABLE IF NOT EXISTS plants ("
            " id INTEGER PRIMARY KEY AUTOINCREMENT,"
            " name TEXT NOT NULL CHECK(length(trim(name)) > 0 AND length(trim(name)) <= 40),"
            " type TEXT NOT NULL CHECK(length(trim(type)) > 0),"
            " temperature_min REAL NOT NULL,"
            " temperature_max REAL NOT NULL,"
            " air_humidity_min REAL NOT NULL,"
            " air_humidity_max REAL NOT NULL,"
            " soil_moisture_min REAL NOT NULL,"
            " soil_moisture_max REAL NOT NULL,"
            " light_requirement TEXT NOT NULL CHECK(length(trim(light_requirement)) > 0),"
            " remark TEXT NOT NULL DEFAULT '' CHECK(length(remark) <= 500),"
            " created_at TEXT NOT NULL,"
            " updated_at TEXT NOT NULL,"
            " CHECK(temperature_min >= -40 AND temperature_min <= temperature_max AND temperature_max <= 125),"
            " CHECK(air_humidity_min >= 0 AND air_humidity_min <= air_humidity_max AND air_humidity_max <= 100),"
            " CHECK(soil_moisture_min >= 0 AND soil_moisture_min <= soil_moisture_max AND soil_moisture_max <= 100)"
            ")"),
        QStringLiteral(
            "CREATE TABLE IF NOT EXISTS threshold_config ("
            " id INTEGER PRIMARY KEY CHECK(id = 1),"
            " temperature_min REAL NOT NULL,"
            " temperature_max REAL NOT NULL,"
            " air_humidity_min REAL NOT NULL,"
            " air_humidity_max REAL NOT NULL,"
            " soil_moisture_min REAL NOT NULL,"
            " soil_moisture_max REAL NOT NULL,"
            " light_min REAL NOT NULL,"
            " light_max REAL NOT NULL,"
            " updated_at TEXT NOT NULL,"
            " CHECK(temperature_min >= -40 AND temperature_min <= temperature_max AND temperature_max <= 125),"
            " CHECK(air_humidity_min >= 0 AND air_humidity_min <= air_humidity_max AND air_humidity_max <= 100),"
            " CHECK(soil_moisture_min >= 0 AND soil_moisture_min <= soil_moisture_max AND soil_moisture_max <= 100),"
            " CHECK(light_min >= 0 AND light_min <= light_max AND light_max <= 65535)"
            ")"),
        QStringLiteral(
            "CREATE TABLE IF NOT EXISTS telemetry_records ("
            " id INTEGER PRIMARY KEY AUTOINCREMENT,"
            " device_id TEXT NOT NULL CHECK(length(device_id) >= 1 AND length(device_id) <= 64),"
            " source TEXT NOT NULL CHECK(source IN ('hardware', 'simulation')),"
            " timestamp INTEGER NOT NULL CHECK(timestamp >= 0),"
            " seq INTEGER NOT NULL CHECK(seq >= 0),"
            " temperature REAL,"
            " air_humidity REAL,"
            " light REAL,"
            " soil_moisture REAL,"
            " has_temperature INTEGER NOT NULL DEFAULT 0 CHECK(has_temperature IN (0, 1)),"
            " has_air_humidity INTEGER NOT NULL DEFAULT 0 CHECK(has_air_humidity IN (0, 1)),"
            " has_light INTEGER NOT NULL DEFAULT 0 CHECK(has_light IN (0, 1)),"
            " has_soil_moisture INTEGER NOT NULL DEFAULT 0 CHECK(has_soil_moisture IN (0, 1)),"
            " received_at TEXT NOT NULL,"
            " CHECK((has_temperature = 1 AND temperature IS NOT NULL) OR (has_temperature = 0 AND temperature IS NULL)),"
            " CHECK((has_air_humidity = 1 AND air_humidity IS NOT NULL) OR (has_air_humidity = 0 AND air_humidity IS NULL)),"
            " CHECK((has_light = 1 AND light IS NOT NULL) OR (has_light = 0 AND light IS NULL)),"
            " CHECK((has_soil_moisture = 1 AND soil_moisture IS NOT NULL) OR (has_soil_moisture = 0 AND soil_moisture IS NULL)),"
            " CHECK(NOT (source = 'hardware' AND has_soil_moisture = 1))"
            ")"),
        QStringLiteral(
            "CREATE TABLE IF NOT EXISTS irrigation_records ("
            " id INTEGER PRIMARY KEY AUTOINCREMENT,"
            " timestamp TEXT NOT NULL,"
            " trigger_type TEXT NOT NULL,"
            " duration INTEGER,"
            " result TEXT NOT NULL,"
            " source TEXT NOT NULL CHECK(source IN ('hardware', 'simulation')),"
            " remark TEXT NOT NULL DEFAULT '',"
            " CHECK(duration IS NULL OR duration > 0),"
            " CHECK(source <> 'simulation' OR (instr(trigger_type, '模拟') > 0 AND instr(result, '模拟') > 0))"
            ")"),
        QStringLiteral(
            "CREATE INDEX IF NOT EXISTS idx_plants_name ON plants(name)"),
        QStringLiteral(
            "CREATE INDEX IF NOT EXISTS idx_telemetry_device_timestamp"
            " ON telemetry_records(device_id, timestamp)"),
        QStringLiteral(
            "CREATE INDEX IF NOT EXISTS idx_telemetry_timestamp"
            " ON telemetry_records(timestamp)"),
        QStringLiteral(
            "CREATE INDEX IF NOT EXISTS idx_telemetry_source_timestamp"
            " ON telemetry_records(source, timestamp)"),
        QStringLiteral(
            "CREATE INDEX IF NOT EXISTS idx_irrigation_timestamp"
            " ON irrigation_records(timestamp)")
    };

    for (const QString &statement : statements) {
        if (!executeStatement(statement, error)) {
            if (error != nullptr) {
                *error = QStringLiteral("数据库表结构初始化失败：%1").arg(*error);
            }
            return false;
        }
    }
    return true;
}

bool DatabaseManager::tableColumns(const QString &table, QSet<QString> *columns, QString *error)
{
    columns->clear();
    QSqlQuery query(m_db);
    if (!query.exec(QStringLiteral("PRAGMA table_info(\"%1\")").arg(table))) {
        if (error != nullptr) {
            *error = formatSqlError(
                QStringLiteral("数据库表结构校验失败（无法读取表 %1）").arg(table),
                query.lastError());
        }
        return false;
    }
    bool any = false;
    while (query.next()) {
        any = true;
        columns->insert(query.value(1).toString().toLower());
    }
    if (!any) {
        if (error != nullptr) {
            *error = QStringLiteral("数据库表结构校验失败：缺少数据表 %1").arg(table);
        }
        return false;
    }
    return true;
}

bool DatabaseManager::tableIndexes(const QString &table, QSet<QString> *indexes, QString *error)
{
    indexes->clear();
    QSqlQuery query(m_db);
    if (!query.exec(QStringLiteral("PRAGMA index_list(\"%1\")").arg(table))) {
        if (error != nullptr) {
            *error = formatSqlError(
                QStringLiteral("数据库表结构校验失败（无法读取表 %1 的索引）").arg(table),
                query.lastError());
        }
        return false;
    }
    while (query.next()) {
        indexes->insert(query.value(1).toString().toLower());
    }
    return true;
}

bool DatabaseManager::validateSchemaV1(QString *error)
{
    struct TableSpec {
        const char *name;
        QStringList columns;
        QStringList indexes;
    };
    const QList<TableSpec> specs = {
        { "plants",
          QStringList() << "id" << "name" << "type" << "temperature_min" << "temperature_max"
                        << "air_humidity_min" << "air_humidity_max" << "soil_moisture_min"
                        << "soil_moisture_max" << "light_requirement" << "remark"
                        << "created_at" << "updated_at",
          QStringList() },
        { "threshold_config",
          QStringList() << "id" << "temperature_min" << "temperature_max"
                        << "air_humidity_min" << "air_humidity_max" << "soil_moisture_min"
                        << "soil_moisture_max" << "light_min" << "light_max" << "updated_at",
          QStringList() },
        { "telemetry_records",
          QStringList() << "id" << "device_id" << "source" << "timestamp" << "seq"
                        << "temperature" << "air_humidity" << "light" << "soil_moisture"
                        << "has_temperature" << "has_air_humidity" << "has_light"
                        << "has_soil_moisture" << "received_at",
          QStringList() << "idx_telemetry_device_timestamp" << "idx_telemetry_timestamp"
                        << "idx_telemetry_source_timestamp" },
        { "irrigation_records",
          QStringList() << "id" << "timestamp" << "trigger_type" << "duration" << "result"
                        << "source" << "remark",
          QStringList() << "idx_irrigation_timestamp" }
    };

    for (const TableSpec &spec : specs) {
        const QString table = QString::fromLatin1(spec.name);
        QSet<QString> columns;
        if (!tableColumns(table, &columns, error)) {
            return false;
        }
        for (const QString &column : spec.columns) {
            if (!columns.contains(column)) {
                if (error != nullptr) {
                    *error = QStringLiteral("数据库表结构校验失败：表 %1 缺少列 %2")
                                 .arg(table, column);
                }
                return false;
            }
        }
        if (!spec.indexes.isEmpty()) {
            QSet<QString> indexes;
            if (!tableIndexes(table, &indexes, error)) {
                return false;
            }
            for (const QString &index : spec.indexes) {
                if (!indexes.contains(index)) {
                    if (error != nullptr) {
                        *error = QStringLiteral("数据库表结构校验失败：表 %1 缺少索引 %2")
                                     .arg(table, index);
                    }
                    return false;
                }
            }
        }
    }
    return true;
}

bool DatabaseManager::migrateToV2(QString *error)
{
    // Schema v2 adds irrigation control-loop metadata without deleting or
    // rebuilding the table: device/command correlation, trigger mode, ACK
    // result and failure/timeout reason.
    const QStringList statements = {
        QStringLiteral("ALTER TABLE irrigation_records ADD COLUMN device_id TEXT NOT NULL DEFAULT ''"),
        QStringLiteral("ALTER TABLE irrigation_records ADD COLUMN command_id TEXT NOT NULL DEFAULT ''"),
        QStringLiteral("ALTER TABLE irrigation_records ADD COLUMN mode TEXT NOT NULL DEFAULT 'manual'"
                       " CHECK(mode IN ('manual', 'automatic'))"),
        QStringLiteral("ALTER TABLE irrigation_records ADD COLUMN ack_result TEXT NOT NULL DEFAULT ''"),
        QStringLiteral("ALTER TABLE irrigation_records ADD COLUMN failure_reason TEXT NOT NULL DEFAULT ''"),
        QStringLiteral("CREATE INDEX IF NOT EXISTS idx_irrigation_device_timestamp"
                       " ON irrigation_records(device_id, timestamp)"),
        QStringLiteral("CREATE INDEX IF NOT EXISTS idx_irrigation_command_id"
                       " ON irrigation_records(command_id)")
    };
    for (const QString &statement : statements) {
        if (!executeStatement(statement, error)) {
            if (error != nullptr) {
                *error = QStringLiteral("数据库版本升级失败（v1 → v2）：%1").arg(*error);
            }
            return false;
        }
    }
    return true;
}

bool DatabaseManager::validateSchemaV2(QString *error)
{
    if (!validateSchemaV1(error)) {
        return false;
    }
    QSet<QString> columns;
    if (!tableColumns(QStringLiteral("irrigation_records"), &columns, error)) {
        return false;
    }
    const QStringList extraColumns = {
        QStringLiteral("device_id"), QStringLiteral("command_id"),
        QStringLiteral("mode"), QStringLiteral("ack_result"),
        QStringLiteral("failure_reason")
    };
    for (const QString &column : extraColumns) {
        if (!columns.contains(column)) {
            if (error != nullptr) {
                *error = QStringLiteral("数据库表结构校验失败：表 irrigation_records 缺少列 %1")
                             .arg(column);
            }
            return false;
        }
    }
    QSet<QString> indexes;
    if (!tableIndexes(QStringLiteral("irrigation_records"), &indexes, error)) {
        return false;
    }
    const QStringList extraIndexes = {
        QStringLiteral("idx_irrigation_device_timestamp"),
        QStringLiteral("idx_irrigation_command_id")
    };
    for (const QString &index : extraIndexes) {
        if (!indexes.contains(index)) {
            if (error != nullptr) {
                *error = QStringLiteral("数据库表结构校验失败：表 irrigation_records 缺少索引 %1")
                             .arg(index);
            }
            return false;
        }
    }
    return true;
}

bool DatabaseManager::migrateToV3(QString *error)
{
    // Schema v3 adds persisted alarm history (water shortage trigger/recovery
    // and external MQTT alarm messages) as a new table. Existing tables and
    // rows are untouched.
    const QStringList statements = {
        QStringLiteral(
            "CREATE TABLE IF NOT EXISTS alarm_records ("
            " id INTEGER PRIMARY KEY AUTOINCREMENT,"
            " timestamp TEXT NOT NULL,"
            " device_id TEXT NOT NULL CHECK(length(device_id) >= 1 AND length(device_id) <= 64),"
            " alarm_type TEXT NOT NULL CHECK(alarm_type IN ('water_shortage', 'mqtt_alarm')),"
            " event TEXT NOT NULL CHECK(event IN ('triggered', 'recovered')),"
            " level TEXT NOT NULL CHECK(level IN ('info', 'warning', 'critical')),"
            " source TEXT NOT NULL CHECK(source IN ('hardware', 'simulation')),"
            " soil_moisture REAL,"
            " threshold REAL,"
            " message TEXT NOT NULL CHECK(length(trim(message)) > 0),"
            " created_at TEXT NOT NULL,"
            " CHECK(soil_moisture IS NULL OR (soil_moisture >= 0 AND soil_moisture <= 100)),"
            " CHECK(threshold IS NULL OR (threshold >= 0 AND threshold <= 100)),"
            " CHECK(alarm_type <> 'water_shortage' OR (soil_moisture IS NOT NULL"
            " AND threshold IS NOT NULL AND source = 'simulation'))"
            ")"),
        QStringLiteral("CREATE INDEX IF NOT EXISTS idx_alarm_timestamp"
                       " ON alarm_records(timestamp)"),
        QStringLiteral("CREATE INDEX IF NOT EXISTS idx_alarm_device_timestamp"
                       " ON alarm_records(device_id, timestamp)")
    };
    for (const QString &statement : statements) {
        if (!executeStatement(statement, error)) {
            if (error != nullptr) {
                *error = QStringLiteral("数据库版本升级失败（v2 → v3）：%1").arg(*error);
            }
            return false;
        }
    }
    return true;
}

bool DatabaseManager::validateSchemaV3(QString *error)
{
    if (!validateSchemaV2(error)) {
        return false;
    }
    QSet<QString> columns;
    if (!tableColumns(QStringLiteral("alarm_records"), &columns, error)) {
        return false;
    }
    const QStringList requiredColumns = {
        QStringLiteral("id"), QStringLiteral("timestamp"), QStringLiteral("device_id"),
        QStringLiteral("alarm_type"), QStringLiteral("event"), QStringLiteral("level"),
        QStringLiteral("source"), QStringLiteral("soil_moisture"), QStringLiteral("threshold"),
        QStringLiteral("message"), QStringLiteral("created_at")
    };
    for (const QString &column : requiredColumns) {
        if (!columns.contains(column)) {
            if (error != nullptr) {
                *error = QStringLiteral("数据库表结构校验失败：表 alarm_records 缺少列 %1")
                             .arg(column);
            }
            return false;
        }
    }
    QSet<QString> indexes;
    if (!tableIndexes(QStringLiteral("alarm_records"), &indexes, error)) {
        return false;
    }
    const QStringList requiredIndexes = {
        QStringLiteral("idx_alarm_timestamp"),
        QStringLiteral("idx_alarm_device_timestamp")
    };
    for (const QString &index : requiredIndexes) {
        if (!indexes.contains(index)) {
            if (error != nullptr) {
                *error = QStringLiteral("数据库表结构校验失败：表 alarm_records 缺少索引 %1")
                             .arg(index);
            }
            return false;
        }
    }
    return true;
}

bool DatabaseManager::migrateOrInitialize(QString *error)
{
    int version = 0;
    if (!readUserVersion(&version, error)) {
        return false;
    }
    if (version > kSchemaVersion) {
        if (error != nullptr) {
            *error = QStringLiteral("数据库版本 %1 高于当前程序支持的版本 %2，无法打开")
                         .arg(version).arg(kSchemaVersion);
        }
        return false;
    }
    if (version == kSchemaVersion) {
        // Re-validate every existing database, do not recreate or clear it.
        return validateSchemaV3(error);
    }
    // Validate the existing layout before upgrading so a corrupt older database
    // fails with a precise "缺少列/索引" error instead of a raw migration error.
    if (version == 1 && !validateSchemaV1(error)) {
        return false;
    }
    if (version == 2 && !validateSchemaV2(error)) {
        return false;
    }

    if (!m_db.transaction()) {
        if (error != nullptr) {
            *error = formatSqlError(QStringLiteral("数据库升级事务启动失败"), m_db.lastError());
        }
        return false;
    }
    m_inTransaction = true;

    bool ok = true;
    if (version == 0) {
        ok = migrateToV1(error);
        if (ok) {
            ok = validateSchemaV1(error);
        }
        if (ok) {
            ok = migrateToV2(error);
        }
        if (ok) {
            ok = validateSchemaV2(error);
        }
        if (ok) {
            ok = migrateToV3(error);
        }
        if (ok) {
            ok = validateSchemaV3(error);
        }
    } else if (version == 1) {
        ok = migrateToV2(error);
        if (ok) {
            ok = validateSchemaV2(error);
        }
        if (ok) {
            ok = migrateToV3(error);
        }
        if (ok) {
            ok = validateSchemaV3(error);
        }
    } else if (version == 2) {
        ok = migrateToV3(error);
        if (ok) {
            ok = validateSchemaV3(error);
        }
    }
    if (ok) {
        ok = executeStatement(QStringLiteral("PRAGMA user_version = %1").arg(kSchemaVersion),
                              error);
        if (!ok && error != nullptr) {
            *error = QStringLiteral("数据库版本更新失败：%1").arg(*error);
        }
    }
    if (!ok) {
        rollbackTransaction();
        return false;
    }
    if (!commitTransaction(error)) {
        if (error != nullptr) {
            *error = QStringLiteral("数据库升级提交失败：%1").arg(*error);
        }
        return false;
    }
    return true;
}

bool DatabaseManager::beginTransaction(QString *error)
{
    if (!isOpen()) {
        if (error != nullptr) {
            *error = QStringLiteral("数据库尚未打开");
        }
        return false;
    }
    if (m_inTransaction) {
        if (error != nullptr) {
            *error = QStringLiteral("数据库事务已处于活动状态，不支持嵌套事务");
        }
        return false;
    }
    if (!m_db.transaction()) {
        if (error != nullptr) {
            *error = formatSqlError(QStringLiteral("启动数据库事务失败"), m_db.lastError());
        }
        return false;
    }
    m_inTransaction = true;
    return true;
}

bool DatabaseManager::commitTransaction(QString *error)
{
    if (!isOpen() || !m_inTransaction) {
        if (error != nullptr) {
            *error = QStringLiteral("当前没有可提交的数据库事务");
        }
        return false;
    }
    if (!m_db.commit()) {
        if (error != nullptr) {
            *error = formatSqlError(QStringLiteral("提交数据库事务失败"), m_db.lastError());
        }
        rollbackTransaction();
        return false;
    }
    m_inTransaction = false;
    return true;
}

bool DatabaseManager::rollbackTransaction()
{
    if (!isOpen() || !m_inTransaction) {
        m_inTransaction = false;
        return false;
    }
    const bool ok = m_db.rollback();
    m_inTransaction = false;
    return ok;
}

} // namespace PlantCare
