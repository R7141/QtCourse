#ifndef PATIENTEDITPAGE_H
#define PATIENTEDITPAGE_H

#include <QSqlRecord>
#include <QWidget>

namespace Ui {
class PatientEditPage;
}

class PatientModel;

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
    Ui::PatientEditPage *ui;
    int m_patientId = -1;
};

#endif // PATIENTEDITPAGE_H
