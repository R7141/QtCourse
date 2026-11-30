#ifndef DOCTORMODEL_H
#define DOCTORMODEL_H

#include <QSqlRelationalTableModel>

struct DoctorInput
{
    QString employeeNo;
    QString name;
    int sex = 0;
    int age = 0;
    int departmentId = -1;
};

class DoctorModel : public QSqlRelationalTableModel
{
    Q_OBJECT

public:
    explicit DoctorModel(QObject *parent = nullptr);

    bool addDoctor(const DoctorInput &input, int *newId, QString *errorMessage);
    bool updateDoctor(int id, const DoctorInput &input, QString *errorMessage);
    bool deleteDoctor(int id, QString *errorMessage);
    bool employeeNoExists(const QString &employeeNo, int excludeId,
                          QString *errorMessage) const;
    bool departmentExists(int departmentId, QString *errorMessage) const;
    int departmentIdForDoctor(int doctorId, QString *errorMessage) const;
    int departmentColumn() const;
    int sexColumn() const;

    QVariant data(const QModelIndex &index, int role = Qt::DisplayRole) const override;

private:
    void setHeaderTitles();

    int m_departmentColumn = -1;
};

#endif // DOCTORMODEL_H
