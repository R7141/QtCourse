#include "patientmodel.h"

#include "db/databasemanager.h"

#include <QSqlError>
#include <QSqlQuery>
#include <QVariant>

PatientModel::PatientModel(QObject *parent)
    : QSqlTableModel(parent, DatabaseManager::instance().database())
{
    setTable(QStringLiteral("Patient"));
    setEditStrategy(QSqlTableModel::OnFieldChange);
    select();
    setHeaderTitles();
}

void PatientModel::setHeaderTitles()
{
    setHeaderData(fieldIndex(QStringLiteral("ID")), Qt::Horizontal, QStringLiteral("编号"));
    setHeaderData(fieldIndex(QStringLiteral("ID_CARD")), Qt::Horizontal, QStringLiteral("身份证号"));
    setHeaderData(fieldIndex(QStringLiteral("NAME")), Qt::Horizontal, QStringLiteral("姓名"));
    setHeaderData(fieldIndex(QStringLiteral("SEX")), Qt::Horizontal, QStringLiteral("性别"));
    setHeaderData(fieldIndex(QStringLiteral("DOB")), Qt::Horizontal, QStringLiteral("出生日期"));
    setHeaderData(fieldIndex(QStringLiteral("HEIGHT")), Qt::Horizontal, QStringLiteral("身高(cm)"));
    setHeaderData(fieldIndex(QStringLiteral("WEIGHT")), Qt::Horizontal, QStringLiteral("体重(kg)"));
    setHeaderData(fieldIndex(QStringLiteral("MOBILEPHONE")), Qt::Horizontal, QStringLiteral("手机号"));
    setHeaderData(fieldIndex(QStringLiteral("AGE")), Qt::Horizontal, QStringLiteral("年龄"));
    setHeaderData(fieldIndex(QStringLiteral("CREATEDTIMESTAMP")), Qt::Horizontal,
                  QStringLiteral("创建时间"));
}

QVariant PatientModel::data(const QModelIndex &index, int role) const
{
    const int sexCol = fieldIndex(QStringLiteral("SEX"));
    if (index.column() == sexCol && (role == Qt::DisplayRole || role == Qt::ToolTipRole)) {
        const int sex = QSqlTableModel::data(index, Qt::EditRole).toInt();
        return sex == 0 ? QStringLiteral("男") : QStringLiteral("女");
    }

    if (role == Qt::TextAlignmentRole) {
        return static_cast<int>(Qt::AlignCenter);
    }

    return QSqlTableModel::data(index, role);
}

Qt::ItemFlags PatientModel::flags(const QModelIndex &index) const
{
    Qt::ItemFlags itemFlags = QSqlTableModel::flags(index);
    // 表格中只允许通过下拉代理直接修改性别，其余字段走编辑对话框。
    if (index.column() != fieldIndex(QStringLiteral("SEX"))) {
        itemFlags &= ~Qt::ItemIsEditable;
    }
    return itemFlags;
}

int PatientModel::sexColumn() const
{
    return fieldIndex(QStringLiteral("SEX"));
}

bool PatientModel::addPatient(const PatientInput &input, int *newId, QString *errorMessage)
{
    QSqlQuery query(DatabaseManager::instance().database());
    query.prepare(QStringLiteral(
        "INSERT INTO Patient (ID_CARD, NAME, SEX, DOB, HEIGHT, WEIGHT, MOBILEPHONE, AGE) "
        "VALUES (?, ?, ?, ?, ?, ?, ?, ?)"));
    query.addBindValue(input.idCard);
    query.addBindValue(input.name);
    query.addBindValue(input.sex);
    query.addBindValue(input.dob);
    query.addBindValue(input.height);
    query.addBindValue(input.weight);
    query.addBindValue(input.mobile);
    query.addBindValue(input.age);

    if (!query.exec()) {
        if (errorMessage) {
            *errorMessage = QStringLiteral("新增患者失败：%1").arg(query.lastError().text());
        }
        return false;
    }

    if (newId) {
        *newId = query.lastInsertId().toInt();
    }
    select();
    return true;
}

bool PatientModel::updatePatient(int id, const PatientInput &input, QString *errorMessage)
{
    QSqlQuery query(DatabaseManager::instance().database());
    query.prepare(QStringLiteral(
        "UPDATE Patient SET ID_CARD = ?, NAME = ?, SEX = ?, DOB = ?, HEIGHT = ?, "
        "WEIGHT = ?, MOBILEPHONE = ?, AGE = ? WHERE ID = ?"));
    query.addBindValue(input.idCard);
    query.addBindValue(input.name);
    query.addBindValue(input.sex);
    query.addBindValue(input.dob);
    query.addBindValue(input.height);
    query.addBindValue(input.weight);
    query.addBindValue(input.mobile);
    query.addBindValue(input.age);
    query.addBindValue(id);

    if (!query.exec()) {
        if (errorMessage) {
            *errorMessage = QStringLiteral("修改患者失败：%1").arg(query.lastError().text());
        }
        return false;
    }

    if (query.numRowsAffected() == 0) {
        if (errorMessage) {
            *errorMessage = QStringLiteral("未找到要修改的患者记录，该记录可能已被删除。");
        }
        return false;
    }

    select();
    return true;
}

bool PatientModel::deletePatient(int id, QString *errorMessage)
{
    QSqlQuery query(DatabaseManager::instance().database());
    query.prepare(QStringLiteral("DELETE FROM Patient WHERE ID = ?"));
    query.addBindValue(id);

    if (!query.exec()) {
        if (errorMessage) {
            *errorMessage = QStringLiteral("删除患者失败：%1").arg(query.lastError().text());
        }
        return false;
    }

    if (query.numRowsAffected() == 0) {
        if (errorMessage) {
            *errorMessage = QStringLiteral("未找到要删除的患者记录，该记录可能已被删除。");
        }
        return false;
    }

    select();
    return true;
}

bool PatientModel::idCardExists(const QString &idCard, int excludeId, QString *errorMessage) const
{
    QSqlQuery query(DatabaseManager::instance().database());
    QString sql = QStringLiteral("SELECT COUNT(*) FROM Patient WHERE ID_CARD = ?");
    if (excludeId > 0) {
        sql += QStringLiteral(" AND ID <> ?");
    }
    query.prepare(sql);
    query.addBindValue(idCard);
    if (excludeId > 0) {
        query.addBindValue(excludeId);
    }

    if (!query.exec() || !query.next()) {
        if (errorMessage) {
            *errorMessage = QStringLiteral("检查身份证号失败：%1").arg(query.lastError().text());
        }
        return false;
    }
    return query.value(0).toInt() > 0;
}
