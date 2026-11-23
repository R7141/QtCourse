#ifndef PATIENTEDITPAGE_H
#define PATIENTEDITPAGE_H

#include <QWidget>

namespace Ui {
class PatientEditPage;
}

class PatientEditPage : public QWidget
{
    Q_OBJECT

public:
    explicit PatientEditPage(QWidget *parent = nullptr);
    ~PatientEditPage() override;

    void beginAdd();
    void beginEdit();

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
