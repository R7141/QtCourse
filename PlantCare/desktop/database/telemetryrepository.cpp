#include "telemetryrepository.h"

#include "databasemanager.h"

#include <QDateTime>
#include <QMap>
#include <QSqlError>
#include <QSqlQuery>
#include <QStringList>
#include <QVariant>

namespace PlantCare {

namespace {

const qint64 kMaxTimestampSec = Q_INT64_C(253402300799);

QString sourceText(MqttSource source)
{
    return source == MqttSource::Hardware
        ? QStringLiteral("hardware")
        : QStringLiteral("simulation");
}

QVariant nullDouble()
{
    // A typed null QVariant is bound to SQL NULL by the QSQLITE driver.
    return QVariant(QVariant::Double);
}

void bindFilterValues(QSqlQuery &query, const QMap<QString, QVariant> &binds)
{
    for (auto it = binds.constBegin(); it != binds.constEnd(); ++it) {
        query.bindValue(it.key(), it.value());
    }
}

} // namespace

TelemetryRepository::TelemetryRepository(DatabaseManager *database, QObject *parent)
    : QObject(parent)
    , m_database(database)
{
}

void TelemetryRepository::bindRecord(QSqlQuery &query, const TelemetryRecord &record,
                                     const QString &receivedAt) const
{
    query.bindValue(QStringLiteral(":device_id"), record.deviceId);
    query.bindValue(QStringLiteral(":source"), sourceText(record.source));
    query.bindValue(QStringLiteral(":timestamp"), record.timestamp);
    query.bindValue(QStringLiteral(":seq"), record.seq);
    query.bindValue(QStringLiteral(":temperature"),
                    record.hasTemperature ? QVariant(record.temperature) : nullDouble());
    query.bindValue(QStringLiteral(":air_humidity"),
                    record.hasAirHumidity ? QVariant(record.airHumidity) : nullDouble());
    query.bindValue(QStringLiteral(":light"),
                    record.hasLight ? QVariant(record.light) : nullDouble());
    query.bindValue(QStringLiteral(":soil_moisture"),
                    record.hasSoilMoisture ? QVariant(record.soilMoisture) : nullDouble());
    query.bindValue(QStringLiteral(":has_temperature"), record.hasTemperature ? 1 : 0);
    query.bindValue(QStringLiteral(":has_air_humidity"), record.hasAirHumidity ? 1 : 0);
    query.bindValue(QStringLiteral(":has_light"), record.hasLight ? 1 : 0);
    query.bindValue(QStringLiteral(":has_soil_moisture"), record.hasSoilMoisture ? 1 : 0);
    query.bindValue(QStringLiteral(":received_at"), receivedAt);
}

TelemetryRecord TelemetryRepository::readRecord(const QSqlQuery &query) const
{
    TelemetryRecord record;
    record.id = query.value(0).toLongLong();
    record.deviceId = query.value(1).toString();
    MqttSource source = MqttSource::Simulation;
    sourceFromString(query.value(2).toString(), &source);
    record.source = source;
    record.timestamp = query.value(3).toLongLong();
    record.seq = query.value(4).toLongLong();
    record.hasTemperature = query.value(9).toInt() != 0;
    record.temperature = record.hasTemperature ? query.value(5).toDouble() : 0.0;
    record.hasAirHumidity = query.value(10).toInt() != 0;
    record.airHumidity = record.hasAirHumidity ? query.value(6).toDouble() : 0.0;
    record.hasLight = query.value(11).toInt() != 0;
    record.light = record.hasLight ? query.value(7).toDouble() : 0.0;
    record.hasSoilMoisture = query.value(12).toInt() != 0;
    record.soilMoisture = record.hasSoilMoisture ? query.value(8).toDouble() : 0.0;
    record.receivedAt = query.value(13).toString();
    return record;
}

bool TelemetryRepository::insert(const TelemetryRecord &record, qint64 *insertedId,
                                 QString *error)
{
    if (insertedId != nullptr) {
        *insertedId = -1;
    }
    const QString validationError = validateTelemetryRecord(record);
    if (!validationError.isEmpty()) {
        if (error != nullptr) {
            *error = QStringLiteral("遥测记录数据非法：%1").arg(validationError);
        }
        return false;
    }
    if (m_database == nullptr || !m_database->isOpen()) {
        if (error != nullptr) {
            *error = QStringLiteral("写入遥测记录失败：数据库尚未打开");
        }
        return false;
    }
    if (!m_database->beginTransaction(error)) {
        if (error != nullptr) {
            *error = QStringLiteral("写入遥测记录失败：%1").arg(*error);
        }
        return false;
    }

    QSqlQuery query(m_database->database());
    if (!query.prepare(QStringLiteral(
            "INSERT INTO telemetry_records (device_id, source, timestamp, seq,"
            " temperature, air_humidity, light, soil_moisture,"
            " has_temperature, has_air_humidity, has_light, has_soil_moisture, received_at)"
            " VALUES (:device_id, :source, :timestamp, :seq,"
            " :temperature, :air_humidity, :light, :soil_moisture,"
            " :has_temperature, :has_air_humidity, :has_light, :has_soil_moisture, :received_at)"))) {
        if (error != nullptr) {
            *error = DatabaseManager::formatSqlError(
                QStringLiteral("写入遥测记录失败（准备 SQL）"), query.lastError());
        }
        m_database->rollbackTransaction();
        return false;
    }
    bindRecord(query,
               record,
               QDateTime::currentDateTime().toString(Qt::ISODateWithMs));
    if (!query.exec()) {
        if (error != nullptr) {
            *error = DatabaseManager::formatSqlError(
                QStringLiteral("写入遥测记录失败（设备 %1，seq=%2）")
                    .arg(record.deviceId).arg(record.seq),
                query.lastError());
        }
        m_database->rollbackTransaction();
        return false;
    }
    const qint64 id = query.lastInsertId().toLongLong();
    if (id <= 0) {
        if (error != nullptr) {
            *error = QStringLiteral("写入遥测记录失败：未能取得新记录主键");
        }
        m_database->rollbackTransaction();
        return false;
    }
    QString commitError;
    if (!m_database->commitTransaction(&commitError)) {
        if (error != nullptr) {
            *error = QStringLiteral("写入遥测记录失败：%1").arg(commitError);
        }
        return false;
    }
    if (insertedId != nullptr) {
        *insertedId = id;
    }
    if (error != nullptr) {
        error->clear();
    }
    return true;
}

bool TelemetryRepository::insertBatch(const QVector<TelemetryRecord> &records, QString *error)
{
    if (records.isEmpty()) {
        if (error != nullptr) {
            error->clear();
        }
        return true;
    }
    // Validate the complete batch before starting a transaction. Invalid data
    // is rejected as a whole; no valid subset is silently written.
    for (int i = 0; i < records.size(); ++i) {
        const QString validationError = validateTelemetryRecord(records.at(i));
        if (!validationError.isEmpty()) {
            if (error != nullptr) {
                *error = QStringLiteral("遥测记录数据非法（第 %1 条，设备 %2）：%3")
                             .arg(i + 1).arg(records.at(i).deviceId, validationError);
            }
            return false;
        }
    }
    if (m_database == nullptr || !m_database->isOpen()) {
        if (error != nullptr) {
            *error = QStringLiteral("写入遥测记录失败：数据库尚未打开");
        }
        return false;
    }
    if (!m_database->beginTransaction(error)) {
        if (error != nullptr) {
            *error = QStringLiteral("写入遥测记录失败：%1").arg(*error);
        }
        return false;
    }

    QSqlQuery query(m_database->database());
    if (!query.prepare(QStringLiteral(
            "INSERT INTO telemetry_records (device_id, source, timestamp, seq,"
            " temperature, air_humidity, light, soil_moisture,"
            " has_temperature, has_air_humidity, has_light, has_soil_moisture, received_at)"
            " VALUES (:device_id, :source, :timestamp, :seq,"
            " :temperature, :air_humidity, :light, :soil_moisture,"
            " :has_temperature, :has_air_humidity, :has_light, :has_soil_moisture, :received_at)"))) {
        if (error != nullptr) {
            *error = DatabaseManager::formatSqlError(
                QStringLiteral("写入遥测记录失败（准备 SQL）"), query.lastError());
        }
        m_database->rollbackTransaction();
        return false;
    }
    const QString receivedAt = QDateTime::currentDateTime().toString(Qt::ISODateWithMs);
    for (const TelemetryRecord &record : records) {
        bindRecord(query, record, receivedAt);
        if (!query.exec()) {
            if (error != nullptr) {
                *error = DatabaseManager::formatSqlError(
                    QStringLiteral("写入遥测记录失败（设备 %1，seq=%2）")
                        .arg(record.deviceId).arg(record.seq),
                    query.lastError());
            }
            m_database->rollbackTransaction();
            return false;
        }
    }
    QString commitError;
    if (!m_database->commitTransaction(&commitError)) {
        if (error != nullptr) {
            *error = QStringLiteral("写入遥测记录失败：%1").arg(commitError);
        }
        return false;
    }
    if (error != nullptr) {
        error->clear();
    }
    return true;
}

bool TelemetryRepository::distinctDeviceIds(QStringList *deviceIds, QString *error) const
{
    if (deviceIds == nullptr) {
        if (error != nullptr) {
            *error = QStringLiteral("读取遥测设备列表失败：输出参数为空");
        }
        return false;
    }
    deviceIds->clear();
    if (m_database == nullptr || !m_database->isOpen()) {
        if (error != nullptr) {
            *error = QStringLiteral("读取遥测设备列表失败：数据库尚未打开");
        }
        return false;
    }
    QSqlQuery query(m_database->database());
    if (!query.exec(QStringLiteral(
            "SELECT DISTINCT device_id FROM telemetry_records ORDER BY device_id ASC"))) {
        if (error != nullptr) {
            *error = DatabaseManager::formatSqlError(
                QStringLiteral("读取遥测设备列表失败"), query.lastError());
        }
        return false;
    }
    while (query.next()) {
        deviceIds->append(query.value(0).toString());
    }
    if (error != nullptr) {
        error->clear();
    }
    return true;
}

TelemetryQueryResult TelemetryRepository::query(const TelemetryQuery &request) const
{
    TelemetryQueryResult result;
    if (m_database == nullptr || !m_database->isOpen()) {
        result.error = QStringLiteral("查询遥测记录失败：数据库尚未打开");
        return result;
    }
    if (request.limit <= 0 || request.limit > 1000) {
        result.error = QStringLiteral("查询遥测记录失败：单次查询条数必须在 1~1000 之间");
        return result;
    }
    if (request.offset < 0) {
        result.error = QStringLiteral("查询遥测记录失败：分页偏移量不能为负数");
        return result;
    }
    const QString deviceId = request.deviceId.trimmed();
    if (!deviceId.isEmpty() && !isValidDeviceId(deviceId)) {
        result.error = QStringLiteral("查询遥测记录失败：设备 ID 格式无效");
        return result;
    }
    if (request.hasStartTimestamp
        && (request.startTimestamp < 0 || request.startTimestamp > kMaxTimestampSec)) {
        result.error = QStringLiteral("查询遥测记录失败：开始时间超出允许范围");
        return result;
    }
    if (request.hasEndTimestamp
        && (request.endTimestamp < 0 || request.endTimestamp > kMaxTimestampSec)) {
        result.error = QStringLiteral("查询遥测记录失败：结束时间超出允许范围");
        return result;
    }
    if (request.hasStartTimestamp && request.hasEndTimestamp
        && request.startTimestamp > request.endTimestamp) {
        result.error = QStringLiteral("查询遥测记录失败：开始时间不能晚于结束时间");
        return result;
    }

    QStringList clauses;
    QMap<QString, QVariant> binds;
    if (!deviceId.isEmpty()) {
        clauses.append(QStringLiteral("device_id = :device_id"));
        binds.insert(QStringLiteral(":device_id"), deviceId);
    }
    if (request.sourceFilter == TelemetrySourceFilter::Hardware) {
        clauses.append(QStringLiteral("source = :source"));
        binds.insert(QStringLiteral(":source"), QStringLiteral("hardware"));
    } else if (request.sourceFilter == TelemetrySourceFilter::Simulation) {
        clauses.append(QStringLiteral("source = :source"));
        binds.insert(QStringLiteral(":source"), QStringLiteral("simulation"));
    } else if (request.sourceFilter != TelemetrySourceFilter::All) {
        result.error = QStringLiteral("查询遥测记录失败：数据来源筛选条件无效");
        return result;
    }
    if (request.hasStartTimestamp) {
        clauses.append(QStringLiteral("timestamp >= :start_timestamp"));
        binds.insert(QStringLiteral(":start_timestamp"), request.startTimestamp);
    }
    if (request.hasEndTimestamp) {
        clauses.append(QStringLiteral("timestamp <= :end_timestamp"));
        binds.insert(QStringLiteral(":end_timestamp"), request.endTimestamp);
    }
    const QString where = clauses.isEmpty()
        ? QString()
        : QStringLiteral(" WHERE ") + clauses.join(QStringLiteral(" AND "));

    QSqlQuery countQuery(m_database->database());
    if (!countQuery.prepare(QStringLiteral("SELECT COUNT(*) FROM telemetry_records") + where)) {
        result.error = DatabaseManager::formatSqlError(
            QStringLiteral("查询遥测记录失败（准备计数 SQL）"), countQuery.lastError());
        return result;
    }
    bindFilterValues(countQuery, binds);
    if (!countQuery.exec() || !countQuery.next()) {
        result.error = DatabaseManager::formatSqlError(
            QStringLiteral("查询遥测记录失败（统计总数）"), countQuery.lastError());
        return result;
    }
    result.totalCount = countQuery.value(0).toInt();

    // Only the requested page is loaded into memory; unlimited history is
    // never read in one query. ORDER BY direction is chosen from a boolean,
    // never concatenated from user text.
    const QString order = request.ascending ? QStringLiteral("ASC") : QStringLiteral("DESC");
    const QString sql = QStringLiteral(
        "SELECT id, device_id, source, timestamp, seq,"
        " temperature, air_humidity, light, soil_moisture,"
        " has_temperature, has_air_humidity, has_light, has_soil_moisture, received_at"
        " FROM telemetry_records") + where
        + QStringLiteral(" ORDER BY timestamp ") + order
        + QStringLiteral(", id ") + order
        + QStringLiteral(" LIMIT :limit OFFSET :offset");

    QSqlQuery query(m_database->database());
    if (!query.prepare(sql)) {
        result.error = DatabaseManager::formatSqlError(
            QStringLiteral("查询遥测记录失败（准备 SQL）"), query.lastError());
        return result;
    }
    bindFilterValues(query, binds);
    query.bindValue(QStringLiteral(":limit"), request.limit);
    query.bindValue(QStringLiteral(":offset"), request.offset);
    if (!query.exec()) {
        result.error = DatabaseManager::formatSqlError(
            QStringLiteral("查询遥测记录失败"), query.lastError());
        return result;
    }
    while (query.next()) {
        result.records.append(readRecord(query));
    }
    result.ok = true;
    return result;
}

} // namespace PlantCare
