#include "doctordialog.h"
#include "ui_doctordialog.h"

#include "db/databasemanager.h"

#include <QComboBox>
#include <QLineEdit>
#include <QRegularExpression>
#include <QSqlError>
#include <QSqlQuery>
#include <QVariant>

DoctorDialog::DoctorDialog(DoctorModel *model, int doctorId,
                           const QString &employeeNo, const QString &name,
                           int sex, int age, int departmentId, QWidget *parent)
    : QDialog(parent)
    , ui(new Ui::DoctorDialog)
    , m_model(model)
    , m_doctorId(doctorId)
{
    ui->setupUi(this);
    setAttribute(Qt::WA_StyledBackground, true);

    if (m_doctorId > 0) {
        setWindowTitle(QStringLiteral("编辑医生"));
        ui->dialogTitle->setText(QStringLiteral("编辑医生"));
    }
    ui->employeeEdit->setText(employeeNo);
    ui->nameEdit->setText(name);
    ui->sexCombo->setCurrentIndex(sex == 0 ? 0 : 1);
    ui->ageSpin->setValue(age);

    loadDepartments();
    if (departmentId > 0) {
        const int index = ui->departmentCombo->findData(departmentId);
        if (index >= 0) {
            ui->departmentCombo->setCurrentIndex(index);
        }
    }

    connect(ui->cancelButton, &QPushButton::clicked, this, &QDialog::reject);
    connect(ui->saveButton, &QPushButton::clicked, this, &DoctorDialog::accept);

    ui->employeeEdit->setFocus();
    ui->employeeEdit->selectAll();
}

DoctorDialog::~DoctorDialog()
{
    delete ui;
}

void DoctorDialog::loadDepartments()
{
    ui->departmentCombo->clear();
    QSqlQuery query(DatabaseManager::instance().database());
    if (!query.exec(QStringLiteral("SELECT ID, NAME FROM Department ORDER BY ID"))) {
        showError(QStringLiteral("读取科室失败：%1").arg(query.lastError().text()));
        return;
    }
    while (query.next()) {
        ui->departmentCombo->addItem(query.value(1).toString(), query.value(0).toInt());
    }
}

DoctorInput DoctorDialog::input() const
{
    DoctorInput data;
    data.employeeNo = ui->employeeEdit->text().trimmed();
    data.name = ui->nameEdit->text().trimmed();
    data.sex = ui->sexCombo->currentIndex();
    data.age = ui->ageSpin->value();
    data.departmentId = ui->departmentCombo->currentData().toInt();
    return data;
}

void DoctorDialog::accept()
{
    const DoctorInput data = input();
    if (data.employeeNo.isEmpty()) {
        showError(QStringLiteral("请输入医生工号"));
        ui->employeeEdit->setFocus();
        return;
    }
    static const QRegularExpression employeePattern(
        QStringLiteral("^[A-Za-z0-9_-]{2,20}$"));
    if (!employeePattern.match(data.employeeNo).hasMatch()) {
        showError(QStringLiteral("工号只能包含字母、数字、下划线或短横线，长度 2-20"));
        ui->employeeEdit->setFocus();
        return;
    }
    if (data.name.isEmpty()) {
        showError(QStringLiteral("请输入医生姓名"));
        ui->nameEdit->setFocus();
        return;
    }
    if (data.sex < 0 || data.sex > 1) {
        showError(QStringLiteral("请选择性别"));
        ui->sexCombo->setFocus();
        return;
    }
    if (data.age < 0 || data.age > 120) {
        showError(QStringLiteral("年龄应在 0-120 之间"));
        ui->ageSpin->setFocus();
        return;
    }
    if (data.departmentId <= 0) {
        showError(QStringLiteral("请选择科室"));
        ui->departmentCombo->setFocus();
        return;
    }

    QString error;
    if (m_model->employeeNoExists(data.employeeNo, m_doctorId, &error)) {
        showError(QStringLiteral("工号已存在，请更换"));
        ui->employeeEdit->selectAll();
        ui->employeeEdit->setFocus();
        return;
    }
    if (!error.isEmpty()) {
        showError(error);
        return;
    }
    if (!m_model->departmentExists(data.departmentId, &error)) {
        showError(error.isEmpty() ? QStringLiteral("科室不存在") : error);
        return;
    }

    QDialog::accept();
}

void DoctorDialog::showError(const QString &message)
{
    ui->errorLabel->setText(message);
}
