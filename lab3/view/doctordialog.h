#ifndef DOCTORDIALOG_H
#define DOCTORDIALOG_H

#include "model/doctormodel.h"

#include <QDialog>

namespace Ui {
class DoctorDialog;
}

class DoctorDialog : public QDialog
{
    Q_OBJECT

public:
    explicit DoctorDialog(DoctorModel *model, int doctorId,
                          const QString &employeeNo, const QString &name,
                          int sex, int age, int departmentId,
                          QWidget *parent = nullptr);
    ~DoctorDialog() override;

    DoctorInput input() const;

public slots:
    void accept() override;

private:
    void loadDepartments();
    void showError(const QString &message);

    Ui::DoctorDialog *ui;
    DoctorModel *m_model = nullptr;
    int m_doctorId = -1;
};

#endif // DOCTORDIALOG_H
