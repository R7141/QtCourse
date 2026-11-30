#include "departmentdialog.h"
#include "ui_departmentdialog.h"

#include "model/departmentmodel.h"

DepartmentDialog::DepartmentDialog(DepartmentModel *model, int departmentId,
                                   const QString &currentName, QWidget *parent)
    : QDialog(parent)
    , ui(new Ui::DepartmentDialog)
    , m_model(model)
    , m_departmentId(departmentId)
{
    ui->setupUi(this);
    setAttribute(Qt::WA_StyledBackground, true);

    if (m_departmentId > 0) {
        setWindowTitle(QStringLiteral("编辑科室"));
        ui->dialogTitle->setText(QStringLiteral("编辑科室"));
    }
    ui->nameEdit->setText(currentName);
    ui->nameEdit->selectAll();
    ui->nameEdit->setFocus();

    connect(ui->cancelButton, &QPushButton::clicked, this, &QDialog::reject);
    connect(ui->saveButton, &QPushButton::clicked, this, &DepartmentDialog::accept);
}

DepartmentDialog::~DepartmentDialog()
{
    delete ui;
}

QString DepartmentDialog::name() const
{
    return ui->nameEdit->text().trimmed();
}

void DepartmentDialog::accept()
{
    if (name().isEmpty()) {
        showError(QStringLiteral("请输入科室名称"));
        ui->nameEdit->setFocus();
        return;
    }

    QString error;
    if (m_model->nameExists(name(), m_departmentId, &error)) {
        showError(QStringLiteral("科室名称已存在"));
        ui->nameEdit->selectAll();
        ui->nameEdit->setFocus();
        return;
    }
    if (!error.isEmpty()) {
        showError(error);
        return;
    }

    QDialog::accept();
}

void DepartmentDialog::showError(const QString &message)
{
    ui->errorLabel->setText(message);
}
