#include "alarmrepository.h"

#include "databasemanager.h"

#include <QSqlError>
#include <QSqlQuery>
#include <QVariant>

namespace PlantCare {

AlarmRepository::AlarmRepository(DatabaseManager *database, QObject *parent)
    : QObject(parent)
    , m_database(database)
{
}

bool AlarmRepository::insert(AlarmRecord *record, QString *error)
{
    if (record == nullptr) {
        if (error != nullptr) {
            *error = QStringLiteral("写入告警记录失败：参数为空");
        }
        return false;
    }
    const QString validationError = validateAlarmRecord(*record);
    if (!validationError.isEmpty()) {
        if (error != nullptr) {
            *error = QStringLiteral("告警记录数据非法：%1").arg(validationError);
        }
        return false;
    }
    if (m_database == nullptr || !m_database->isOpen()) {
        if (error != nullptr) {
            *error = QStringLiteral("写入告警记录失败：数据库尚未打开");
        }
        return false;
    }
    if (!m_database->beginTransaction(error)) {
        if (error != nullptr) {
            *error = QStringLiteral("写入告警记录失败：%1").arg(*error);
        }
        return false;
    }

    QSqlQuery query(m_database->database());
    if (!query.prepare(QStringLiteral(
            "INSERT INTO alarm_records (timestamp, device_id, alarm_type, event, level,"
            " source, soil_moisture, threshold, message, created_at)"
            " VALUES (:timestamp, :device_id, :alarm_type, :event, :level,"
            " :source, :soil_moisture, :threshold, :message, :created_at)"))) {
        if (error != nullptr) {
            *error = DatabaseManager::formatSqlError(
                QStringLiteral("写入告警记录失败（准备 SQL）"), query.lastError());
        }
        m_database->rollbackTransaction();
        return false;
    }
    const auto nonNull = [](const QString &value) {
        return value.isNull() ? QStringLiteral("") : value;
    };
    query.bindValue(QStringLiteral(":timestamp"), nonNull(record->timestamp));
    query.bindValue(QStringLiteral(":device_id"), nonNull(record->deviceId));
    query.bindValue(QStringLiteral(":alarm_type"), nonNull(record->alarmType));
    query.bindValue(QStringLiteral(":event"), nonNull(record->event));
    query.bindValue(QStringLiteral(":level"), nonNull(record->level));
    query.bindValue(QStringLiteral(":source"), nonNull(record->source));
    query.bindValue(QStringLiteral(":soil_moisture"),
                    record->hasSoilMoisture ? QVariant(record->soilMoisture)
                                            : QVariant(QVariant::Double));
    query.bindValue(QStringLiteral(":threshold"),
                    record->hasThreshold ? QVariant(record->threshold)
                                         : QVariant(QVariant::Double));
    query.bindValue(QStringLiteral(":message"), nonNull(record->message));
    query.bindValue(QStringLiteral(":created_at"), nonNull(record->createdAt));
    if (!query.exec()) {
        if (error != nullptr) {
            *error = DatabaseManager::formatSqlError(
                QStringLiteral("写入告警记录失败"), query.lastError());
        }
        m_database->rollbackTransaction();
        return false;
    }
    const qint64 id = query.lastInsertId().toLongLong();
    if (id <= 0) {
        if (error != nullptr) {
            *error = QStringLiteral("写入告警记录失败：未能取得新记录主键");
        }
        m_database->rollbackTransaction();
        return false;
    }
    QString commitError;
    if (!m_database->commitTransaction(&commitError)) {
        if (error != nullptr) {
            *error = QStringLiteral("写入告警记录失败：%1").arg(commitError);
        }
        return false;
    }

    record->id = id;
    if (error != nullptr) {
        error->clear();
    }
    return true;
}

bool AlarmRepository::loadRecent(int limit, QVector<AlarmRecord> *records, QString *error)
{
    if (records == nullptr) {
        if (error != nullptr) {
            *error = QStringLiteral("读取告警记录失败：输出参数为空");
        }
        return false;
    }
    records->clear();
    if (limit <= 0 || limit > 1000) {
        if (error != nullptr) {
            *error = QStringLiteral("读取告警记录失败：单次查询条数必须在 1~1000 之间");
        }
        return false;
    }
    if (m_database == nullptr || !m_database->isOpen()) {
        if (error != nullptr) {
            *error = QStringLiteral("读取告警记录失败：数据库尚未打开");
        }
        return false;
    }

    QSqlQuery query(m_database->database());
    if (!query.prepare(QStringLiteral(
            "SELECT id, timestamp, device_id, alarm_type, event, level, source,"
            " soil_moisture, threshold, message, created_at"
            " FROM alarm_records ORDER BY timestamp DESC, id DESC LIMIT :limit"))) {
        if (error != nullptr) {
            *error = DatabaseManager::formatSqlError(
                QStringLiteral("读取告警记录失败（准备 SQL）"), query.lastError());
        }
        return false;
    }
    query.bindValue(QStringLiteral(":limit"), limit);
    if (!query.exec()) {
        if (error != nullptr) {
            *error = DatabaseManager::formatSqlError(
                QStringLiteral("读取告警记录失败"), query.lastError());
        }
        return false;
    }
    QVector<AlarmRecord> loaded;
    while (query.next()) {
        AlarmRecord record;
        record.id = query.value(0).toLongLong();
        record.timestamp = query.value(1).toString();
        record.deviceId = query.value(2).toString();
        record.alarmType = query.value(3).toString();
        record.event = query.value(4).toString();
        record.level = query.value(5).toString();
        record.source = query.value(6).toString();
        record.hasSoilMoisture = !query.value(7).isNull();
        record.soilMoisture = record.hasSoilMoisture ? query.value(7).toDouble() : 0.0;
        record.hasThreshold = !query.value(8).isNull();
        record.threshold = record.hasThreshold ? query.value(8).toDouble() : 0.0;
        record.message = query.value(9).toString();
        record.createdAt = query.value(10).toString();
        const QString validationError = validateAlarmRecord(record);
        if (!validationError.isEmpty()) {
            if (error != nullptr) {
                *error = QStringLiteral("读取告警记录失败：数据库中存在非法记录（id=%1）：%2")
                             .arg(record.id).arg(validationError);
            }
            return false;
        }
        loaded.append(record);
    }
    *records = loaded;
    if (error != nullptr) {
        error->clear();
    }
    return true;
}

} // namespace PlantCare
