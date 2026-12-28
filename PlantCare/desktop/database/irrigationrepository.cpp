#include "irrigationrepository.h"

#include "databasemanager.h"

#include <QSqlError>
#include <QSqlQuery>
#include <QVariant>

namespace PlantCare {

IrrigationRepository::IrrigationRepository(DatabaseManager *database, QObject *parent)
    : QObject(parent)
    , m_database(database)
{
}

bool IrrigationRepository::insert(IrrigationRecord *record, QString *error)
{
    if (record == nullptr) {
        if (error != nullptr) {
            *error = QStringLiteral("写入灌溉记录失败：参数为空");
        }
        return false;
    }
    const QString validationError = validateIrrigationRecord(*record);
    if (!validationError.isEmpty()) {
        if (error != nullptr) {
            *error = QStringLiteral("灌溉记录数据非法：%1").arg(validationError);
        }
        return false;
    }
    if (m_database == nullptr || !m_database->isOpen()) {
        if (error != nullptr) {
            *error = QStringLiteral("写入灌溉记录失败：数据库尚未打开");
        }
        return false;
    }
    if (!m_database->beginTransaction(error)) {
        if (error != nullptr) {
            *error = QStringLiteral("写入灌溉记录失败：%1").arg(*error);
        }
        return false;
    }

    QSqlQuery query(m_database->database());
    if (!query.prepare(QStringLiteral(
            "INSERT INTO irrigation_records (timestamp, trigger_type, duration, result,"
            " source, remark, device_id, command_id, mode, ack_result, failure_reason)"
            " VALUES (:timestamp, :trigger_type, :duration, :result, :source, :remark,"
            " :device_id, :command_id, :mode, :ack_result, :failure_reason)"))) {
        if (error != nullptr) {
            *error = DatabaseManager::formatSqlError(
                QStringLiteral("写入灌溉记录失败（准备 SQL）"), query.lastError());
        }
        m_database->rollbackTransaction();
        return false;
    }
    query.bindValue(QStringLiteral(":timestamp"), record->timestamp);
    query.bindValue(QStringLiteral(":trigger_type"), record->triggerType);
    query.bindValue(QStringLiteral(":duration"),
                    record->hasDuration ? QVariant(record->durationSeconds)
                                        : QVariant(QVariant::Int));
    query.bindValue(QStringLiteral(":result"), record->result);
    query.bindValue(QStringLiteral(":source"), record->source);
    // Normalize null QString values to empty non-null strings; SQLite would
    // otherwise bind them as NULL and violate the NOT NULL v2 columns.
    const auto nonNull = [](const QString &value) {
        return value.isNull() ? QStringLiteral("") : value;
    };
    query.bindValue(QStringLiteral(":remark"), nonNull(record->remark));
    query.bindValue(QStringLiteral(":device_id"), nonNull(record->deviceId));
    query.bindValue(QStringLiteral(":command_id"), nonNull(record->commandId));
    query.bindValue(QStringLiteral(":mode"),
                    record->mode.isEmpty() ? QStringLiteral("manual") : record->mode);
    query.bindValue(QStringLiteral(":ack_result"), nonNull(record->ackResult));
    query.bindValue(QStringLiteral(":failure_reason"), nonNull(record->failureReason));
    if (!query.exec()) {
        if (error != nullptr) {
            *error = DatabaseManager::formatSqlError(
                QStringLiteral("写入灌溉记录失败"), query.lastError());
        }
        m_database->rollbackTransaction();
        return false;
    }
    const qint64 id = query.lastInsertId().toLongLong();
    if (id <= 0) {
        if (error != nullptr) {
            *error = QStringLiteral("写入灌溉记录失败：未能取得新记录主键");
        }
        m_database->rollbackTransaction();
        return false;
    }
    QString commitError;
    if (!m_database->commitTransaction(&commitError)) {
        if (error != nullptr) {
            *error = QStringLiteral("写入灌溉记录失败：%1").arg(commitError);
        }
        return false;
    }

    record->id = id;
    if (record->mode.isEmpty()) {
        record->mode = QStringLiteral("manual");
    }
    if (error != nullptr) {
        error->clear();
    }
    return true;
}

bool IrrigationRepository::loadRecent(int limit, QVector<IrrigationRecord> *records,
                                      QString *error)
{
    if (records == nullptr) {
        if (error != nullptr) {
            *error = QStringLiteral("读取灌溉记录失败：输出参数为空");
        }
        return false;
    }
    records->clear();
    if (limit <= 0 || limit > 1000) {
        if (error != nullptr) {
            *error = QStringLiteral("读取灌溉记录失败：单次查询条数必须在 1~1000 之间");
        }
        return false;
    }
    if (m_database == nullptr || !m_database->isOpen()) {
        if (error != nullptr) {
            *error = QStringLiteral("读取灌溉记录失败：数据库尚未打开");
        }
        return false;
    }

    QSqlQuery query(m_database->database());
    if (!query.prepare(QStringLiteral(
            "SELECT id, timestamp, trigger_type, duration, result, source, remark,"
            " device_id, command_id, mode, ack_result, failure_reason"
            " FROM irrigation_records ORDER BY timestamp DESC, id DESC LIMIT :limit"))) {
        if (error != nullptr) {
            *error = DatabaseManager::formatSqlError(
                QStringLiteral("读取灌溉记录失败（准备 SQL）"), query.lastError());
        }
        return false;
    }
    query.bindValue(QStringLiteral(":limit"), limit);
    if (!query.exec()) {
        if (error != nullptr) {
            *error = DatabaseManager::formatSqlError(
                QStringLiteral("读取灌溉记录失败"), query.lastError());
        }
        return false;
    }
    QVector<IrrigationRecord> loaded;
    while (query.next()) {
        IrrigationRecord record;
        record.id = query.value(0).toLongLong();
        record.timestamp = query.value(1).toString();
        record.triggerType = query.value(2).toString();
        record.hasDuration = !query.value(3).isNull();
        record.durationSeconds = record.hasDuration ? query.value(3).toInt() : 0;
        record.result = query.value(4).toString();
        record.source = query.value(5).toString();
        record.remark = query.value(6).toString();
        record.deviceId = query.value(7).toString();
        record.commandId = query.value(8).toString();
        record.mode = query.value(9).toString();
        record.ackResult = query.value(10).toString();
        record.failureReason = query.value(11).toString();
        const QString validationError = validateIrrigationRecord(record);
        if (!validationError.isEmpty()) {
            if (error != nullptr) {
                *error = QStringLiteral("读取灌溉记录失败：数据库中存在非法记录（id=%1）：%2")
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
