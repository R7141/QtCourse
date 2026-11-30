#include "welcomepage.h"
#include "ui_welcomepage.h"

#include "appinfo.h"

WelcomePage::WelcomePage(QWidget *parent)
    : QWidget(parent)
    , ui(new Ui::WelcomePage)
{
    ui->setupUi(this);
    setAttribute(Qt::WA_StyledBackground, true);

    ui->studentLabel->setText(AppInfo::StudentInfo);

    connect(ui->departmentButton, &QPushButton::clicked,
            this, &WelcomePage::departmentRequested);
    connect(ui->doctorButton, &QPushButton::clicked,
            this, &WelcomePage::doctorRequested);
    connect(ui->patientButton, &QPushButton::clicked, this, &WelcomePage::patientRequested);
}

WelcomePage::~WelcomePage()
{
    delete ui;
}
