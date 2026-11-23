#include "welcomepage.h"
#include "ui_welcomepage.h"

#include "appinfo.h"

#include <QMessageBox>

WelcomePage::WelcomePage(QWidget *parent)
    : QWidget(parent)
    , ui(new Ui::WelcomePage)
{
    ui->setupUi(this);
    setAttribute(Qt::WA_StyledBackground, true);

    ui->studentLabel->setText(AppInfo::StudentInfo);

    connect(ui->patientButton, &QPushButton::clicked, this, &WelcomePage::patientRequested);
    connect(ui->departmentButton, &QPushButton::clicked, this, [this]() {
        QMessageBox::information(this, QStringLiteral("提示"),
                                 QStringLiteral("该模块为选做内容，暂未实现。"));
    });
    connect(ui->doctorButton, &QPushButton::clicked, this, [this]() {
        QMessageBox::information(this, QStringLiteral("提示"),
                                 QStringLiteral("该模块为选做内容，暂未实现。"));
    });
}

WelcomePage::~WelcomePage()
{
    delete ui;
}
