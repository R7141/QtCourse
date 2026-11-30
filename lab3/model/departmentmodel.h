#ifndef DEPARTMENTMODEL_H
#define DEPARTMENTMODEL_H

#include <QSqlQueryModel>

class DepartmentModel : public QSqlQueryModel
{
    Q_OBJECT

public:
    explicit DepartmentModel(QObject *parent = nullptr);

    void refresh();
    bool addDepartment(const QString &name, int *newId, QString *errorMessage);
    bool updateDepartment(int id, const QString &name, QString *errorMessage);
    bool deleteDepartment(int id, QString *errorMessage);
    bool nameExists(const QString &name, int excludeId, QString *errorMessage) const;
    int doctorCount(int departmentId, QString *errorMessage) const;

    QVariant data(const QModelIndex &index, int role = Qt::DisplayRole) const override;

private:
    void setHeaderTitles();
};

#endif // DEPARTMENTMODEL_H
