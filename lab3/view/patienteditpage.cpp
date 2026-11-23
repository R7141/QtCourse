#include "patienteditpage.h"
#include "ui_patienteditpage.h"

#include <QDate>
#include <QMessageBox>

PatientEditPage::PatientEditPage(PatientModel *model, QWidget *parent)
    : QWidget(parent)
    , ui(new Ui::PatientEditPage)
{
    Q_UNUSED(model)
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

void PatientEditPage::save()
{
    QMessageBox::information(this, QStringLiteral("提示"),
                             QStringLiteral("保存功能将在下一阶段实现。"));
}
