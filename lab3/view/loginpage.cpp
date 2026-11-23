#include "loginpage.h"
#include "ui_loginpage.h"

#include "appinfo.h"
#include "db/databasemanager.h"
#include "view/registerdialog.h"

#include <QSqlError>
#include <QSqlQuery>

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
        RegisterDialog dialog(this);
        if (dialog.exec() == QDialog::Accepted) {
            ui->usernameEdit->setText(dialog.username());
            ui->passwordEdit->clear();
            ui->passwordEdit->setFocus();
        }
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

    QSqlQuery query(DatabaseManager::instance().database());
    query.prepare(QStringLiteral(
        "SELECT ID, FULLNAME, PASSWORD FROM User WHERE USERNAME = ?"));
    query.addBindValue(username);

    if (!query.exec()) {
        showError(QStringLiteral("数据库查询失败：%1").arg(query.lastError().text()));
        return;
    }

    if (!query.next()) {
        showError(QStringLiteral("用户名不存在，请检查后重试"));
        ui->usernameEdit->setFocus();
        ui->usernameEdit->selectAll();
        return;
    }

    const QString storedPassword = query.value(2).toString();
    if (storedPassword != DatabaseManager::sha256(password)) {
        showError(QStringLiteral("密码错误，请重新输入"));
        ui->passwordEdit->clear();
        ui->passwordEdit->setFocus();
        return;
    }

    clearError();
    const QString fullName = query.value(1).toString();
    emit loginSucceeded(fullName);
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
