#include "loginpage.h"
#include "ui_loginpage.h"

#include "appinfo.h"

#include <QMessageBox>

LoginPage::LoginPage(QWidget *parent)
    : QWidget(parent)
    , ui(new Ui::LoginPage)
{
    ui->setupUi(this);
    setAttribute(Qt::WA_StyledBackground, true);

    ui->studentLabel->setText(AppInfo::StudentInfo);
    ui->loginButton->setDefault(true);

    connect(ui->loginButton, &QPushButton::clicked, this, &LoginPage::attemptLogin);
    connect(ui->usernameEdit, &QLineEdit::returnPressed, this, &LoginPage::attemptLogin);
    connect(ui->passwordEdit, &QLineEdit::returnPressed, this, &LoginPage::attemptLogin);
    connect(ui->usernameEdit, &QLineEdit::textChanged, this, &LoginPage::clearError);
    connect(ui->passwordEdit, &QLineEdit::textChanged, this, &LoginPage::clearError);
    connect(ui->registerButton, &QPushButton::clicked, this, [this]() {
        QMessageBox::information(this, QStringLiteral("提示"),
                                 QStringLiteral("注册功能将在后续实现。"));
    });

    ui->usernameEdit->setFocus();
}

LoginPage::~LoginPage()
{
    delete ui;
}

void LoginPage::attemptLogin()
{
    const QString username = ui->usernameEdit->text().trimmed();
    const QString password = ui->passwordEdit->text();

    if (username.isEmpty() || password.isEmpty()) {
        showError(QStringLiteral("请输入用户名和密码"));
        (username.isEmpty() ? ui->usernameEdit : ui->passwordEdit)->setFocus();
        return;
    }

    clearError();
    emit loginSucceeded(username);
}

void LoginPage::reset()
{
    ui->passwordEdit->clear();
    ui->errorLabel->clear();
    ui->usernameEdit->setFocus();
}

void LoginPage::showError(const QString &message)
{
    ui->errorLabel->setText(message);
}

void LoginPage::clearError()
{
    if (!ui->errorLabel->text().isEmpty()) {
        ui->errorLabel->clear();
    }
}
