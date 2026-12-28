#include "thresholdrepository.h"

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

ThresholdRepository::ThresholdRepository(DatabaseManager *database, QObject *parent)
    : QObject(parent)
    , m_database(database)
{
}

bool ThresholdRepository::load(CareThresholds *thresholds, bool *found, QString *error)
{
    if (thresholds == nullptr) {
        if (error != nullptr) {
            *error = QStringLiteral("读取养护阈值失败：输出参数为空");
        }
        return false;
    }
    if (found != nullptr) {
        *found = false;
    }
    if (m_database == nullptr || !m_database->isOpen()) {
        if (error != nullptr) {
            *error = QStringLiteral("读取养护阈值失败：数据库尚未打开");
        }
        return false;
    }

    QSqlQuery query(m_database->database());
    if (!query.exec(QStringLiteral(
            "SELECT temperature_min, temperature_max, air_humidity_min, air_humidity_max,"
            " soil_moisture_min, soil_moisture_max, light_min, light_max"
            " FROM threshold_config WHERE id = 1"))) {
        if (error != nullptr) {
            *error = DatabaseManager::formatSqlError(
                QStringLiteral("读取养护阈值失败"), query.lastError());
        }
        return false;
    }
    if (!query.next()) {
        if (error != nullptr) {
            error->clear();
        }
        return true;
    }

    CareThresholds loaded;
    loaded.tempMin = query.value(0).toDouble();
    loaded.tempMax = query.value(1).toDouble();
    loaded.airHumidityMin = query.value(2).toDouble();
    loaded.airHumidityMax = query.value(3).toDouble();
    loaded.soilMoistureMin = query.value(4).toDouble();
    loaded.soilMoistureMax = query.value(5).toDouble();
    loaded.lightMin = query.value(6).toDouble();
    loaded.lightMax = query.value(7).toDouble();
    const QString validationError = validateThresholds(loaded);
    if (!validationError.isEmpty()) {
        if (error != nullptr) {
            *error = QStringLiteral("读取养护阈值失败：数据库中的阈值非法：%1")
                         .arg(validationError);
        }
        return false;
    }
    *thresholds = loaded;
    if (found != nullptr) {
        *found = true;
    }
    if (error != nullptr) {
        error->clear();
    }
    return true;
}

bool ThresholdRepository::loadOrInitializeDefaults(const CareThresholds &defaults,
                                                    CareThresholds *thresholds,
                                                    bool *initializedDefaults,
                                                    QString *error)
{
    if (initializedDefaults != nullptr) {
        *initializedDefaults = false;
    }
    const QString defaultValidation = validateThresholds(defaults);
    if (!defaultValidation.isEmpty()) {
        if (error != nullptr) {
            *error = QStringLiteral("默认养护阈值非法：%1").arg(defaultValidation);
        }
        return false;
    }

    bool found = false;
    CareThresholds loaded;
    if (!load(&loaded, &found, error)) {
        return false;
    }
    if (found) {
        if (thresholds != nullptr) {
            *thresholds = loaded;
        }
        return true;
    }

    if (!save(defaults, error)) {
        return false;
    }
    if (thresholds != nullptr) {
        *thresholds = defaults;
    }
    if (initializedDefaults != nullptr) {
        *initializedDefaults = true;
    }
    return true;
}

bool ThresholdRepository::save(const CareThresholds &thresholds, QString *error)
{
    const QString validationError = validateThresholds(thresholds);
    if (!validationError.isEmpty()) {
        if (error != nullptr) {
            *error = QStringLiteral("养护阈值数据非法：%1").arg(validationError);
        }
        return false;
    }
    if (m_database == nullptr || !m_database->isOpen()) {
        if (error != nullptr) {
            *error = QStringLiteral("保存养护阈值失败：数据库尚未打开");
        }
        return false;
    }
    if (!m_database->beginTransaction(error)) {
        if (error != nullptr) {
            *error = QStringLiteral("保存养护阈值失败：%1").arg(*error);
        }
        return false;
    }

    QSqlQuery query(m_database->database());
    if (!query.prepare(QStringLiteral(
            "UPDATE threshold_config SET temperature_min = :temperature_min,"
            " temperature_max = :temperature_max, air_humidity_min = :air_humidity_min,"
            " air_humidity_max = :air_humidity_max, soil_moisture_min = :soil_moisture_min,"
            " soil_moisture_max = :soil_moisture_max, light_min = :light_min,"
            " light_max = :light_max, updated_at = :updated_at WHERE id = 1"))) {
        if (error != nullptr) {
            *error = DatabaseManager::formatSqlError(
                QStringLiteral("保存养护阈值失败（准备 SQL）"), query.lastError());
        }
        m_database->rollbackTransaction();
        return false;
    }
    query.bindValue(QStringLiteral(":temperature_min"), thresholds.tempMin);
    query.bindValue(QStringLiteral(":temperature_max"), thresholds.tempMax);
    query.bindValue(QStringLiteral(":air_humidity_min"), thresholds.airHumidityMin);
    query.bindValue(QStringLiteral(":air_humidity_max"), thresholds.airHumidityMax);
    query.bindValue(QStringLiteral(":soil_moisture_min"), thresholds.soilMoistureMin);
    query.bindValue(QStringLiteral(":soil_moisture_max"), thresholds.soilMoistureMax);
    query.bindValue(QStringLiteral(":light_min"), thresholds.lightMin);
    query.bindValue(QStringLiteral(":light_max"), thresholds.lightMax);
    query.bindValue(QStringLiteral(":updated_at"), nowText());
    if (!query.exec()) {
        if (error != nullptr) {
            *error = DatabaseManager::formatSqlError(
                QStringLiteral("保存养护阈值失败"), query.lastError());
        }
        m_database->rollbackTransaction();
        return false;
    }

    if (query.numRowsAffected() == 0) {
        QSqlQuery insert(m_database->database());
        if (!insert.prepare(QStringLiteral(
                "INSERT INTO threshold_config (id, temperature_min, temperature_max,"
                " air_humidity_min, air_humidity_max, soil_moisture_min, soil_moisture_max,"
                " light_min, light_max, updated_at)"
                " VALUES (1, :temperature_min, :temperature_max, :air_humidity_min,"
                " :air_humidity_max, :soil_moisture_min, :soil_moisture_max, :light_min,"
                " :light_max, :updated_at)"))) {
            if (error != nullptr) {
                *error = DatabaseManager::formatSqlError(
                    QStringLiteral("保存养护阈值失败（准备 SQL）"), insert.lastError());
            }
            m_database->rollbackTransaction();
            return false;
        }
        insert.bindValue(QStringLiteral(":temperature_min"), thresholds.tempMin);
        insert.bindValue(QStringLiteral(":temperature_max"), thresholds.tempMax);
        insert.bindValue(QStringLiteral(":air_humidity_min"), thresholds.airHumidityMin);
        insert.bindValue(QStringLiteral(":air_humidity_max"), thresholds.airHumidityMax);
        insert.bindValue(QStringLiteral(":soil_moisture_min"), thresholds.soilMoistureMin);
        insert.bindValue(QStringLiteral(":soil_moisture_max"), thresholds.soilMoistureMax);
        insert.bindValue(QStringLiteral(":light_min"), thresholds.lightMin);
        insert.bindValue(QStringLiteral(":light_max"), thresholds.lightMax);
        insert.bindValue(QStringLiteral(":updated_at"), nowText());
        if (!insert.exec()) {
            if (error != nullptr) {
                *error = DatabaseManager::formatSqlError(
                    QStringLiteral("保存养护阈值失败"), insert.lastError());
            }
            m_database->rollbackTransaction();
            return false;
        }
    }

    QString commitError;
    if (!m_database->commitTransaction(&commitError)) {
        if (error != nullptr) {
            *error = QStringLiteral("保存养护阈值失败：%1").arg(commitError);
        }
        return false;
    }
    if (error != nullptr) {
        error->clear();
    }
    return true;
}

} // namespace PlantCare
