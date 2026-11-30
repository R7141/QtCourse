#include "doctormodel.h"

#include "db/databasemanager.h"

#include <QSqlError>
#include <QSqlQuery>
#include <QSqlRelation>
#include <QVariant>

DoctorModel::DoctorModel(QObject *parent)
    : QSqlRelationalTableModel(parent, DatabaseManager::instance().database())
{
    setTable(QStringLiteral("Doctor"));
    setEditStrategy(QSqlTableModel::OnManualSubmit);
    select();

    const int departmentIndex = fieldIndex(QStringLiteral("DEPARTMENT_ID"));
    m_departmentColumn = departmentIndex;
    if (departmentIndex >= 0) {
        setRelation(departmentIndex,
                    QSqlRelation(QStringLiteral("Department"), QStringLiteral("ID"),
                                 QStringLiteral("NAME")));
    }
    select();
    setHeaderTitles();
}

void DoctorModel::setHeaderTitles()
{
    setHeaderData(fieldIndex(QStringLiteral("ID")), Qt::Horizontal, QStringLiteral("编号"));
    setHeaderData(fieldIndex(QStringLiteral("EMPLOYEENO")), Qt::Horizontal,
                  QStringLiteral("工号"));
    setHeaderData(fieldIndex(QStringLiteral("NAME")), Qt::Horizontal, QStringLiteral("姓名"));
    if (m_departmentColumn >= 0) {
        setHeaderData(m_departmentColumn, Qt::Horizontal, QStringLiteral("科室"));
    }
    setHeaderData(fieldIndex(QStringLiteral("SEX")), Qt::Horizontal, QStringLiteral("性别"));
    setHeaderData(fieldIndex(QStringLiteral("AGE")), Qt::Horizontal, QStringLiteral("年龄"));
}

int DoctorModel::departmentColumn() const
{
    return m_departmentColumn;
}

int DoctorModel::sexColumn() const
{
    return fieldIndex(QStringLiteral("SEX"));
}

QVariant DoctorModel::data(const QModelIndex &index, int role) const
{
    if (index.column() == sexColumn()
        && (role == Qt::DisplayRole || role == Qt::ToolTipRole)) {
        const int sex = QSqlRelationalTableModel::data(index, Qt::EditRole).toInt();
        return sex == 0 ? QStringLiteral("男") : QStringLiteral("女");
    }
    if (role == Qt::TextAlignmentRole) {
        return static_cast<int>(Qt::AlignCenter);
    }
    return QSqlRelationalTableModel::data(index, role);
}

bool DoctorModel::addDoctor(const DoctorInput &input, int *newId, QString *errorMessage)
{
    QSqlQuery query(DatabaseManager::instance().database());
    query.prepare(QStringLiteral(
        "INSERT INTO Doctor (EMPLOYEENO, NAME, DEPARTMENT_ID, SEX, AGE) "
        "VALUES (?, ?, ?, ?, ?)"));
    query.addBindValue(input.employeeNo);
    query.addBindValue(input.name);
    query.addBindValue(input.departmentId);
    query.addBindValue(input.sex);
    query.addBindValue(input.age);
    if (!query.exec()) {
        if (errorMessage) {
            *errorMessage = QStringLiteral("新增医生失败：%1").arg(query.lastError().text());
        }
        return false;
    }
    if (newId) {
        *newId = query.lastInsertId().toInt();
    }
    select();
    return true;
}

bool DoctorModel::updateDoctor(int id, const DoctorInput &input, QString *errorMessage)
{
    QSqlQuery query(DatabaseManager::instance().database());
    query.prepare(QStringLiteral(
        "UPDATE Doctor SET EMPLOYEENO = ?, NAME = ?, DEPARTMENT_ID = ?, "
        "SEX = ?, AGE = ? WHERE ID = ?"));
    query.addBindValue(input.employeeNo);
    query.addBindValue(input.name);
    query.addBindValue(input.departmentId);
    query.addBindValue(input.sex);
    query.addBindValue(input.age);
    query.addBindValue(id);
    if (!query.exec()) {
        if (errorMessage) {
            *errorMessage = QStringLiteral("修改医生失败：%1").arg(query.lastError().text());
        }
        return false;
    }
    if (query.numRowsAffected() == 0) {
        if (errorMessage) {
            *errorMessage = QStringLiteral("未找到要修改的医生记录。");
        }
        return false;
    }
    select();
    return true;
}

bool DoctorModel::deleteDoctor(int id, QString *errorMessage)
{
    QSqlQuery query(DatabaseManager::instance().database());
    query.prepare(QStringLiteral("DELETE FROM Doctor WHERE ID = ?"));
    query.addBindValue(id);
    if (!query.exec()) {
        if (errorMessage) {
            *errorMessage = QStringLiteral("删除医生失败：%1").arg(query.lastError().text());
        }
        return false;
    }
    if (query.numRowsAffected() == 0) {
        if (errorMessage) {
            *errorMessage = QStringLiteral("未找到要删除的医生记录。");
        }
        return false;
    }
    select();
    return true;
}

bool DoctorModel::employeeNoExists(const QString &employeeNo, int excludeId,
                                   QString *errorMessage) const
{
    QSqlQuery query(DatabaseManager::instance().database());
    QString sql = QStringLiteral("SELECT COUNT(*) FROM Doctor WHERE EMPLOYEENO = ?");
    if (excludeId > 0) {
        sql += QStringLiteral(" AND ID <> ?");
    }
    query.prepare(sql);
    query.addBindValue(employeeNo);
    if (excludeId > 0) {
        query.addBindValue(excludeId);
    }
    if (!query.exec() || !query.next()) {
        if (errorMessage) {
            *errorMessage = QStringLiteral("检查医生工号失败：%1").arg(query.lastError().text());
        }
        return false;
    }
    return query.value(0).toInt() > 0;
}

bool DoctorModel::departmentExists(int departmentId, QString *errorMessage) const
{
    QSqlQuery query(DatabaseManager::instance().database());
    query.prepare(QStringLiteral("SELECT COUNT(*) FROM Department WHERE ID = ?"));
    query.addBindValue(departmentId);
    if (!query.exec() || !query.next()) {
        if (errorMessage) {
            *errorMessage = QStringLiteral("检查科室失败：%1").arg(query.lastError().text());
        }
        return false;
    }
    return query.value(0).toInt() > 0;
}

int DoctorModel::departmentIdForDoctor(int doctorId, QString *errorMessage) const
{
    QSqlQuery query(DatabaseManager::instance().database());
    query.prepare(QStringLiteral("SELECT DEPARTMENT_ID FROM Doctor WHERE ID = ?"));
    query.addBindValue(doctorId);
    if (!query.exec() || !query.next()) {
        if (errorMessage) {
            *errorMessage = QStringLiteral("读取医生科室失败：%1").arg(query.lastError().text());
        }
        return 0;
    }
    return query.value(0).toInt();
}
