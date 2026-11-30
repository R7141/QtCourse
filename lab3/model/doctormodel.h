#ifndef DOCTORMODEL_H
#define DOCTORMODEL_H

#include <QSqlRelationalTableModel>

struct DoctorInput
{
    QString employeeNo;
    QString name;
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

    QVariant data(const QModelIndex &index, int role = Qt::DisplayRole) const override;

private:
    void setHeaderTitles();
};

#endif // DOCTORMODEL_H
