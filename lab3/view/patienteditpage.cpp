#include "patienteditpage.h"
#include "ui_patienteditpage.h"

#include <QDate>
#include <QLineEdit>
#include <QMessageBox>
#include <QRegularExpression>

namespace {

int ageFromDate(const QDate &dob, const QDate &today = QDate::currentDate())
{
    if (!dob.isValid() || dob > today) {
        return 0;
    }
    int age = today.year() - dob.year();
    if (today < dob.addYears(age)) {
        --age;
    }
    return age;
}

} // namespace

PatientEditPage::PatientEditPage(PatientModel *model, QWidget *parent)
    : QWidget(parent)
    , ui(new Ui::PatientEditPage)
    , m_model(model)
{
    ui->setupUi(this);
    setAttribute(Qt::WA_StyledBackground, true);

    ui->dobEdit->setMaximumDate(QDate::currentDate());
    ui->saveButton->setDefault(true);

    connect(ui->saveButton, &QPushButton::clicked, this, &PatientEditPage::save);
    connect(ui->cancelButton, &QPushButton::clicked, this, &PatientEditPage::cancelled);
}

PatientEditPage::~PatientEditPage()
{
    delete ui;
}

void PatientEditPage::beginAdd()
{
    m_patientId = -1;
    ui->idEdit->clear();
    ui->idEdit->setPlaceholderText(QStringLiteral("自动生成"));
    ui->nameEdit->clear();
    ui->idCardEdit->clear();
    ui->sexCombo->setCurrentIndex(0);
    ui->dobEdit->setDate(QDate(2000, 1, 1));
    ui->heightSpin->setValue(0.0);
    ui->weightSpin->setValue(0.0);
    ui->mobileEdit->clear();
    ui->nameEdit->setFocus();
}

void PatientEditPage::beginEdit(const QSqlRecord &record)
{
    m_patientId = record.value(QStringLiteral("ID")).toInt();
    ui->idEdit->setPlaceholderText(QString());
    ui->idEdit->setText(QString::number(m_patientId));
    ui->nameEdit->setText(record.value(QStringLiteral("NAME")).toString());
    ui->idCardEdit->setText(record.value(QStringLiteral("ID_CARD")).toString());

    const int sex = record.value(QStringLiteral("SEX")).toInt();
    ui->sexCombo->setCurrentIndex(sex == 0 ? 0 : 1);

    const QDate dob = QDate::fromString(
        record.value(QStringLiteral("DOB")).toString(), QStringLiteral("yyyy-MM-dd"));
    if (dob.isValid()) {
        ui->dobEdit->setDate(dob);
    }
    ui->heightSpin->setValue(record.value(QStringLiteral("HEIGHT")).toDouble());
    ui->weightSpin->setValue(record.value(QStringLiteral("WEIGHT")).toDouble());
    ui->mobileEdit->setText(record.value(QStringLiteral("MOBILEPHONE")).toString());

    ui->nameEdit->setFocus();
    ui->nameEdit->selectAll();
}

PatientInput PatientEditPage::input() const
{
    PatientInput data;
    data.name = ui->nameEdit->text().trimmed();
    data.idCard = ui->idCardEdit->text().trimmed().toUpper();
    data.sex = ui->sexCombo->currentIndex();
    data.dob = ui->dobEdit->date().toString(QStringLiteral("yyyy-MM-dd"));
    data.height = ui->heightSpin->value();
    data.weight = ui->weightSpin->value();
    data.mobile = ui->mobileEdit->text().trimmed();
    data.age = ageFromDate(ui->dobEdit->date());
    return data;
}

void PatientEditPage::save()
{
    QString error;
    QWidget *focusWidget = nullptr;
    if (!validate(&error, &focusWidget)) {
        QMessageBox::warning(this, QStringLiteral("输入有误"), error);
        if (focusWidget) {
            focusWidget->setFocus();
        }
        return;
    }

    const PatientInput data = input();
    if (m_patientId < 0) {
        int newId = -1;
        if (!m_model->addPatient(data, &newId, &error)) {
            QMessageBox::critical(this, QStringLiteral("新增失败"), error);
            return;
        }
        emit saved(newId);
    } else {
        if (!m_model->updatePatient(m_patientId, data, &error)) {
            QMessageBox::critical(this, QStringLiteral("修改失败"), error);
            return;
        }
        emit saved(m_patientId);
    }
}

bool PatientEditPage::validate(QString *errorMessage, QWidget **focusWidget)
{
    const QString name = ui->nameEdit->text().trimmed();
    if (name.isEmpty()) {
        *errorMessage = QStringLiteral("请输入患者姓名。");
        *focusWidget = ui->nameEdit;
        return false;
    }

    const QString idCard = ui->idCardEdit->text().trimmed().toUpper();
    static const QRegularExpression idCardPattern(QStringLiteral("^[0-9]{17}[0-9X]$"));
    if (!idCardPattern.match(idCard).hasMatch()) {
        *errorMessage = QStringLiteral("身份证号格式不正确，应为 18 位（末位可为 X）。");
        *focusWidget = ui->idCardEdit;
        return false;
    }

    QString checkError;
    if (m_model->idCardExists(idCard, m_patientId, &checkError)) {
        *errorMessage = QStringLiteral("身份证号 %1 已存在，请勿重复录入。").arg(idCard);
        *focusWidget = ui->idCardEdit;
        ui->idCardEdit->selectAll();
        return false;
    }
    if (!checkError.isEmpty()) {
        *errorMessage = checkError;
        *focusWidget = ui->idCardEdit;
        return false;
    }

    const QString mobile = ui->mobileEdit->text().trimmed();
    if (mobile.isEmpty()) {
        *errorMessage = QStringLiteral("请输入手机号。");
        *focusWidget = ui->mobileEdit;
        return false;
    }
    static const QRegularExpression mobilePattern(QStringLiteral("^1[3-9][0-9]{9}$"));
    if (!mobilePattern.match(mobile).hasMatch()) {
        *errorMessage = QStringLiteral("手机号格式不正确，应为 1 开头的 11 位数字。");
        *focusWidget = ui->mobileEdit;
        return false;
    }

    const QDate dob = ui->dobEdit->date();
    if (!dob.isValid() || dob > QDate::currentDate()) {
        *errorMessage = QStringLiteral("出生日期不能晚于今天。");
        *focusWidget = ui->dobEdit;
        return false;
    }

    if (ui->sexCombo->currentIndex() < 0) {
        *errorMessage = QStringLiteral("请选择性别。");
        *focusWidget = ui->sexCombo;
        return false;
    }

    return true;
}
