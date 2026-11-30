#ifndef DEPARTMENTDIALOG_H
#define DEPARTMENTDIALOG_H

#include <QDialog>

class DepartmentModel;

namespace Ui {
class DepartmentDialog;
}

class DepartmentDialog : public QDialog
{
    Q_OBJECT

public:
    explicit DepartmentDialog(DepartmentModel *model, int departmentId,
                              const QString &currentName, QWidget *parent = nullptr);
    ~DepartmentDialog() override;

    QString name() const;

public slots:
    void accept() override;

private:
    void showError(const QString &message);

    Ui::DepartmentDialog *ui;
    DepartmentModel *m_model = nullptr;
    int m_departmentId = -1;
};

#endif // DEPARTMENTDIALOG_H
