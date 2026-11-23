#include "patienteditpage.h"
#include "ui_patienteditpage.h"

#include <QDate>

PatientEditPage::PatientEditPage(QWidget *parent)
    : QWidget(parent)
    , ui(new Ui::PatientEditPage)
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

void PatientEditPage::beginEdit()
{
    m_patientId = 1;
    ui->idEdit->setPlaceholderText(QString());
    ui->idEdit->setText(QStringLiteral("1"));
    ui->nameEdit->setText(QStringLiteral("张伟"));
    ui->idCardEdit->setText(QStringLiteral("441900198503120011"));
    ui->sexCombo->setCurrentIndex(0);
    ui->dobEdit->setDate(QDate(1985, 3, 12));
    ui->heightSpin->setValue(175.0);
    ui->weightSpin->setValue(70.5);
    ui->mobileEdit->setText(QStringLiteral("13800138001"));
    ui->nameEdit->setFocus();
    ui->nameEdit->selectAll();
}

void PatientEditPage::save()
{
    emit saved(m_patientId);
}
