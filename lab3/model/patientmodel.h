#ifndef PATIENTMODEL_H
#define PATIENTMODEL_H

#include <QSqlTableModel>

struct PatientInput
{
    QString idCard;
    QString name;
    int sex = 0;
    QString dob; // yyyy-MM-dd
    double height = 0.0;
    double weight = 0.0;
    QString mobile;
    int age = 0;
};

class PatientModel : public QSqlTableModel
{
    Q_OBJECT

public:
    explicit PatientModel(QObject *parent = nullptr);

    bool addPatient(const PatientInput &input, int *newId, QString *errorMessage);
    bool updatePatient(int id, const PatientInput &input, QString *errorMessage);
    bool deletePatient(int id, QString *errorMessage);
    bool idCardExists(const QString &idCard, int excludeId, QString *errorMessage) const;

    int sexColumn() const;

    QVariant data(const QModelIndex &index, int role = Qt::DisplayRole) const override;
    Qt::ItemFlags flags(const QModelIndex &index) const override;

private:
    void setHeaderTitles();
};

#endif // PATIENTMODEL_H
