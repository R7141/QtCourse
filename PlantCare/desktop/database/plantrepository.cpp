#include "plantrepository.h"

#include "databasemanager.h"

#include <QDateTime>
#include <QSqlError>
#include <QSqlQuery>
#include <QVariant>

namespace PlantCare {

namespace {

QString nowText()
{
    return QDateTime::currentDateTime().toString(Qt::ISODateWithMs);
}

} // namespace

PlantRepository::PlantRepository(DatabaseManager *database, QObject *parent)
    : QObject(parent)
    , m_database(database)
{
}

bool PlantRepository::loadAll(QVector<PlantProfile> *plants, QString *error)
{
    if (plants == nullptr) {
        if (error != nullptr) {
            *error = QStringLiteral("植物档案输出参数为空");
        }
        return false;
    }
    plants->clear();
    if (m_database == nullptr || !m_database->isOpen()) {
        if (error != nullptr) {
            *error = QStringLiteral("读取植物档案失败：数据库尚未打开");
        }
        return false;
    }

    QSqlQuery query(m_database->database());
    if (!query.exec(QStringLiteral(
            "SELECT id, name, type, temperature_min, temperature_max,"
            " air_humidity_min, air_humidity_max, soil_moisture_min, soil_moisture_max,"
            " light_requirement, remark, created_at, updated_at"
            " FROM plants ORDER BY id ASC"))) {
        if (error != nullptr) {
            *error = DatabaseManager::formatSqlError(
                QStringLiteral("读取植物档案失败"), query.lastError());
        }
        return false;
    }

    QVector<PlantProfile> loaded;
    while (query.next()) {
        PlantProfile profile;
        profile.id = query.value(0).toLongLong();
        profile.name = query.value(1).toString();
        profile.type = query.value(2).toString();
        profile.tempMin = query.value(3).toDouble();
        profile.tempMax = query.value(4).toDouble();
        profile.airHumidityMin = query.value(5).toDouble();
        profile.airHumidityMax = query.value(6).toDouble();
        profile.soilMoistureMin = query.value(7).toDouble();
        profile.soilMoistureMax = query.value(8).toDouble();
        profile.lightRequirement = query.value(9).toString();
        profile.notes = query.value(10).toString();
        profile.createdAt = query.value(11).toString();
        profile.updatedAt = query.value(12).toString();
        const QString validationError = validatePlantProfile(profile);
        if (!validationError.isEmpty()) {
            if (error != nullptr) {
                *error = QStringLiteral("读取植物档案失败：数据库中存在非法档案（id=%1）：%2")
                             .arg(profile.id).arg(validationError);
            }
            return false;
        }
        loaded.append(profile);
    }
    *plants = loaded;
    if (error != nullptr) {
        error->clear();
    }
    return true;
}

bool PlantRepository::insert(PlantProfile *profile, QString *error)
{
    if (profile == nullptr) {
        if (error != nullptr) {
            *error = QStringLiteral("写入植物档案失败：参数为空");
        }
        return false;
    }
    const QString validationError = validatePlantProfile(*profile);
    if (!validationError.isEmpty()) {
        if (error != nullptr) {
            *error = QStringLiteral("植物档案数据非法：%1").arg(validationError);
        }
        return false;
    }
    if (m_database == nullptr || !m_database->isOpen()) {
        if (error != nullptr) {
            *error = QStringLiteral("写入植物档案失败：数据库尚未打开");
        }
        return false;
    }

    const QString now = nowText();
    PlantProfile candidate = *profile;
    candidate.id = -1;
    candidate.createdAt = now;
    candidate.updatedAt = now;
    if (!m_database->beginTransaction(error)) {
        if (error != nullptr) {
            *error = QStringLiteral("写入植物档案失败：%1").arg(*error);
        }
        return false;
    }

    QSqlQuery query(m_database->database());
    if (!query.prepare(QStringLiteral(
            "INSERT INTO plants (name, type, temperature_min, temperature_max,"
            " air_humidity_min, air_humidity_max, soil_moisture_min, soil_moisture_max,"
            " light_requirement, remark, created_at, updated_at)"
            " VALUES (:name, :type, :temperature_min, :temperature_max,"
            " :air_humidity_min, :air_humidity_max, :soil_moisture_min, :soil_moisture_max,"
            " :light_requirement, :remark, :created_at, :updated_at)"))) {
        if (error != nullptr) {
            *error = DatabaseManager::formatSqlError(
                QStringLiteral("写入植物档案失败（准备 SQL）"), query.lastError());
        }
        m_database->rollbackTransaction();
        return false;
    }
    query.bindValue(QStringLiteral(":name"), candidate.name);
    query.bindValue(QStringLiteral(":type"), candidate.type);
    query.bindValue(QStringLiteral(":temperature_min"), candidate.tempMin);
    query.bindValue(QStringLiteral(":temperature_max"), candidate.tempMax);
    query.bindValue(QStringLiteral(":air_humidity_min"), candidate.airHumidityMin);
    query.bindValue(QStringLiteral(":air_humidity_max"), candidate.airHumidityMax);
    query.bindValue(QStringLiteral(":soil_moisture_min"), candidate.soilMoistureMin);
    query.bindValue(QStringLiteral(":soil_moisture_max"), candidate.soilMoistureMax);
    query.bindValue(QStringLiteral(":light_requirement"), candidate.lightRequirement);
    query.bindValue(QStringLiteral(":remark"), candidate.notes);
    query.bindValue(QStringLiteral(":created_at"), candidate.createdAt);
    query.bindValue(QStringLiteral(":updated_at"), candidate.updatedAt);

    if (!query.exec()) {
        if (error != nullptr) {
            *error = DatabaseManager::formatSqlError(
                QStringLiteral("写入植物档案失败"), query.lastError());
        }
        m_database->rollbackTransaction();
        return false;
    }
    const qint64 id = query.lastInsertId().toLongLong();
    if (id <= 0) {
        if (error != nullptr) {
            *error = QStringLiteral("写入植物档案失败：未能取得新记录主键");
        }
        m_database->rollbackTransaction();
        return false;
    }
    QString commitError;
    if (!m_database->commitTransaction(&commitError)) {
        if (error != nullptr) {
            *error = QStringLiteral("写入植物档案失败：%1").arg(commitError);
        }
        return false;
    }

    candidate.id = id;
    *profile = candidate;
    if (error != nullptr) {
        error->clear();
    }
    return true;
}

bool PlantRepository::update(PlantProfile *profile, QString *error)
{
    if (profile == nullptr || profile->id <= 0) {
        if (error != nullptr) {
            *error = QStringLiteral("更新植物档案失败：缺少有效的记录 ID");
        }
        return false;
    }
    const QString validationError = validatePlantProfile(*profile);
    if (!validationError.isEmpty()) {
        if (error != nullptr) {
            *error = QStringLiteral("植物档案数据非法：%1").arg(validationError);
        }
        return false;
    }
    if (m_database == nullptr || !m_database->isOpen()) {
        if (error != nullptr) {
            *error = QStringLiteral("更新植物档案失败：数据库尚未打开");
        }
        return false;
    }

    PlantProfile candidate = *profile;
    candidate.updatedAt = nowText();
    if (!m_database->beginTransaction(error)) {
        if (error != nullptr) {
            *error = QStringLiteral("更新植物档案失败：%1").arg(*error);
        }
        return false;
    }

    QSqlQuery query(m_database->database());
    if (!query.prepare(QStringLiteral(
            "UPDATE plants SET name = :name, type = :type,"
            " temperature_min = :temperature_min, temperature_max = :temperature_max,"
            " air_humidity_min = :air_humidity_min, air_humidity_max = :air_humidity_max,"
            " soil_moisture_min = :soil_moisture_min, soil_moisture_max = :soil_moisture_max,"
            " light_requirement = :light_requirement, remark = :remark,"
            " updated_at = :updated_at WHERE id = :id"))) {
        if (error != nullptr) {
            *error = DatabaseManager::formatSqlError(
                QStringLiteral("更新植物档案失败（准备 SQL）"), query.lastError());
        }
        m_database->rollbackTransaction();
        return false;
    }
    query.bindValue(QStringLiteral(":name"), candidate.name);
    query.bindValue(QStringLiteral(":type"), candidate.type);
    query.bindValue(QStringLiteral(":temperature_min"), candidate.tempMin);
    query.bindValue(QStringLiteral(":temperature_max"), candidate.tempMax);
    query.bindValue(QStringLiteral(":air_humidity_min"), candidate.airHumidityMin);
    query.bindValue(QStringLiteral(":air_humidity_max"), candidate.airHumidityMax);
    query.bindValue(QStringLiteral(":soil_moisture_min"), candidate.soilMoistureMin);
    query.bindValue(QStringLiteral(":soil_moisture_max"), candidate.soilMoistureMax);
    query.bindValue(QStringLiteral(":light_requirement"), candidate.lightRequirement);
    query.bindValue(QStringLiteral(":remark"), candidate.notes);
    query.bindValue(QStringLiteral(":updated_at"), candidate.updatedAt);
    query.bindValue(QStringLiteral(":id"), candidate.id);
    if (!query.exec()) {
        if (error != nullptr) {
            *error = DatabaseManager::formatSqlError(
                QStringLiteral("更新植物档案失败"), query.lastError());
        }
        m_database->rollbackTransaction();
        return false;
    }

    // SQLite may report 0 changed rows when values are identical. Confirm the
    // row still exists before treating the update as successful.
    QSqlQuery exists(m_database->database());
    exists.prepare(QStringLiteral("SELECT 1 FROM plants WHERE id = :id"));
    exists.bindValue(QStringLiteral(":id"), candidate.id);
    if (!exists.exec() || !exists.next()) {
        if (error != nullptr) {
            *error = QStringLiteral("更新植物档案失败：记录不存在或已被删除（id=%1）")
                         .arg(candidate.id);
        }
        m_database->rollbackTransaction();
        return false;
    }
    QString commitError;
    if (!m_database->commitTransaction(&commitError)) {
        if (error != nullptr) {
            *error = QStringLiteral("更新植物档案失败：%1").arg(commitError);
        }
        return false;
    }

    *profile = candidate;
    if (error != nullptr) {
        error->clear();
    }
    return true;
}

bool PlantRepository::remove(qint64 id, QString *error)
{
    if (id <= 0) {
        if (error != nullptr) {
            *error = QStringLiteral("删除植物档案失败：缺少有效的记录 ID");
        }
        return false;
    }
    if (m_database == nullptr || !m_database->isOpen()) {
        if (error != nullptr) {
            *error = QStringLiteral("删除植物档案失败：数据库尚未打开");
        }
        return false;
    }
    if (!m_database->beginTransaction(error)) {
        if (error != nullptr) {
            *error = QStringLiteral("删除植物档案失败：%1").arg(*error);
        }
        return false;
    }

    QSqlQuery query(m_database->database());
    if (!query.prepare(QStringLiteral("DELETE FROM plants WHERE id = :id"))) {
        if (error != nullptr) {
            *error = DatabaseManager::formatSqlError(
                QStringLiteral("删除植物档案失败（准备 SQL）"), query.lastError());
        }
        m_database->rollbackTransaction();
        return false;
    }
    query.bindValue(QStringLiteral(":id"), id);
    if (!query.exec()) {
        if (error != nullptr) {
            *error = DatabaseManager::formatSqlError(
                QStringLiteral("删除植物档案失败"), query.lastError());
        }
        m_database->rollbackTransaction();
        return false;
    }
    if (query.numRowsAffected() != 1) {
        if (error != nullptr) {
            *error = QStringLiteral("删除植物档案失败：记录不存在或已被删除（id=%1）").arg(id);
        }
        m_database->rollbackTransaction();
        return false;
    }
    QString commitError;
    if (!m_database->commitTransaction(&commitError)) {
        if (error != nullptr) {
            *error = QStringLiteral("删除植物档案失败：%1").arg(commitError);
        }
        return false;
    }
    if (error != nullptr) {
        error->clear();
    }
    return true;
}

} // namespace PlantCare
