#include "departmentmodel.h"

#include "db/databasemanager.h"

#include <QSqlError>
#include <QSqlQuery>
#include <QVariant>

DepartmentModel::DepartmentModel(QObject *parent)
    : QSqlQueryModel(parent)
{
    refresh();
}

void DepartmentModel::refresh()
{
    setQuery(QStringLiteral(
                 "SELECT d.ID AS ID, d.NAME AS NAME, "
                 "COALESCE(GROUP_CONCAT(doc.NAME, '、'), '暂无') AS DOCTORS "
                 "FROM Department d "
                 "LEFT JOIN Doctor doc ON doc.DEPARTMENT_ID = d.ID "
                 "GROUP BY d.ID, d.NAME "
                 "ORDER BY d.ID"),
             DatabaseManager::instance().database());
    setHeaderTitles();
}

void DepartmentModel::setHeaderTitles()
{
    setHeaderData(0, Qt::Horizontal, QStringLiteral("编号"));
    setHeaderData(1, Qt::Horizontal, QStringLiteral("科室名称"));
    setHeaderData(2, Qt::Horizontal, QStringLiteral("医生"));
}

QVariant DepartmentModel::data(const QModelIndex &index, int role) const
{
    if (role == Qt::TextAlignmentRole) {
        return static_cast<int>(Qt::AlignCenter);
    }
    return QSqlQueryModel::data(index, role);
}

bool DepartmentModel::addDepartment(const QString &name, int *newId, QString *errorMessage)
{
    QSqlQuery query(DatabaseManager::instance().database());
    query.prepare(QStringLiteral("INSERT INTO Department (NAME) VALUES (?)"));
    query.addBindValue(name);
    if (!query.exec()) {
        if (errorMessage) {
            *errorMessage = QStringLiteral("新增科室失败：%1").arg(query.lastError().text());
        }
        return false;
    }
    if (newId) {
        *newId = query.lastInsertId().toInt();
    }
    refresh();
    return true;
}

bool DepartmentModel::updateDepartment(int id, const QString &name, QString *errorMessage)
{
    QSqlQuery query(DatabaseManager::instance().database());
    query.prepare(QStringLiteral("UPDATE Department SET NAME = ? WHERE ID = ?"));
    query.addBindValue(name);
    query.addBindValue(id);
    if (!query.exec()) {
        if (errorMessage) {
            *errorMessage = QStringLiteral("修改科室失败：%1").arg(query.lastError().text());
        }
        return false;
    }
    if (query.numRowsAffected() == 0) {
        if (errorMessage) {
            *errorMessage = QStringLiteral("未找到要修改的科室记录。");
        }
        return false;
    }
    refresh();
    return true;
}

bool DepartmentModel::deleteDepartment(int id, QString *errorMessage)
{
    QString countError;
    const int count = doctorCount(id, &countError);
    if (!countError.isEmpty()) {
        if (errorMessage) {
            *errorMessage = countError;
        }
        return false;
    }
    if (count > 0) {
        if (errorMessage) {
            *errorMessage = QStringLiteral("该科室下还有 %1 名医生，请先删除或转移医生。")
                                .arg(count);
        }
        return false;
    }

    QSqlQuery query(DatabaseManager::instance().database());
    query.prepare(QStringLiteral("DELETE FROM Department WHERE ID = ?"));
    query.addBindValue(id);
    if (!query.exec()) {
        if (errorMessage) {
            *errorMessage = QStringLiteral("删除科室失败：%1").arg(query.lastError().text());
        }
        return false;
    }
    if (query.numRowsAffected() == 0) {
        if (errorMessage) {
            *errorMessage = QStringLiteral("未找到要删除的科室记录。");
        }
        return false;
    }
    refresh();
    return true;
}

bool DepartmentModel::nameExists(const QString &name, int excludeId, QString *errorMessage) const
{
    QSqlQuery query(DatabaseManager::instance().database());
    QString sql = QStringLiteral("SELECT COUNT(*) FROM Department WHERE NAME = ?");
    if (excludeId > 0) {
        sql += QStringLiteral(" AND ID <> ?");
    }
    query.prepare(sql);
    query.addBindValue(name);
    if (excludeId > 0) {
        query.addBindValue(excludeId);
    }
    if (!query.exec() || !query.next()) {
        if (errorMessage) {
            *errorMessage = QStringLiteral("检查科室名称失败：%1").arg(query.lastError().text());
        }
        return false;
    }
    return query.value(0).toInt() > 0;
}

int DepartmentModel::doctorCount(int departmentId, QString *errorMessage) const
{
    QSqlQuery query(DatabaseManager::instance().database());
    query.prepare(QStringLiteral("SELECT COUNT(*) FROM Doctor WHERE DEPARTMENT_ID = ?"));
    query.addBindValue(departmentId);
    if (!query.exec() || !query.next()) {
        if (errorMessage) {
            *errorMessage = QStringLiteral("检查科室医生失败：%1").arg(query.lastError().text());
        }
        return 0;
    }
    return query.value(0).toInt();
}
