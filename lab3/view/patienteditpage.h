#ifndef PATIENTEDITPAGE_H
#define PATIENTEDITPAGE_H

#include "model/patientmodel.h"

#include <QSqlRecord>
#include <QWidget>

namespace Ui {
class PatientEditPage;
}

class PatientEditPage : public QWidget
{
    Q_OBJECT

public:
    explicit PatientEditPage(PatientModel *model, QWidget *parent = nullptr);
    ~PatientEditPage() override;

    void beginAdd();
    void beginEdit(const QSqlRecord &record);

signals:
    void saved(int id);
    void cancelled();

private slots:
    void save();

private:
    bool validate(QString *errorMessage, QWidget **focusWidget);
    PatientInput input() const;

    Ui::PatientEditPage *ui;
    PatientModel *m_model = nullptr;
    int m_patientId = -1;
};

#endif // PATIENTEDITPAGE_H
