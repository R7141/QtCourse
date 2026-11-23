#include "registerdialog.h"
#include "ui_registerdialog.h"

#include "db/databasemanager.h"

#include <QLineEdit>
#include <QMessageBox>
#include <QRegularExpression>
#include <QSqlError>
#include <QSqlQuery>
#include <QVariant>

RegisterDialog::RegisterDialog(QWidget *parent)
    : QDialog(parent)
    , ui(new Ui::RegisterDialog)
{
    ui->setupUi(this);
    setAttribute(Qt::WA_StyledBackground, true);

    connect(ui->cancelButton, &QPushButton::clicked, this, &QDialog::reject);
    connect(ui->registerSubmitButton, &QPushButton::clicked,
            this, &RegisterDialog::tryRegister);

    ui->nameEdit->setFocus();
}

RegisterDialog::~RegisterDialog()
{
    delete ui;
}

QString RegisterDialog::username() const
{
    return ui->usernameEdit->text().trimmed();
}

void RegisterDialog::tryRegister()
{
    const QString fullName = ui->nameEdit->text().trimmed();
    const QString username = ui->usernameEdit->text().trimmed();
    const QString password = ui->passwordEdit->text();
    const QString confirm = ui->confirmEdit->text();

    if (fullName.isEmpty()) {
        showError(QStringLiteral("请输入姓名"));
        ui->nameEdit->setFocus();
        return;
    }

    static const QRegularExpression usernamePattern(QStringLiteral("^[A-Za-z0-9_]{3,20}$"));
    if (!usernamePattern.match(username).hasMatch()) {
        showError(QStringLiteral("用户名需为 3-20 位字母、数字或下划线"));
        ui->usernameEdit->setFocus();
        return;
    }

    if (password.size() < 6) {
        showError(QStringLiteral("密码长度不能少于 6 位"));
        ui->passwordEdit->setFocus();
        return;
    }

    if (password != confirm) {
        showError(QStringLiteral("两次输入的密码不一致"));
        ui->confirmEdit->clear();
        ui->confirmEdit->setFocus();
        return;
    }

    QSqlQuery check(DatabaseManager::instance().database());
    check.prepare(QStringLiteral("SELECT COUNT(*) FROM User WHERE USERNAME = ?"));
    check.addBindValue(username);
    if (!check.exec() || !check.next()) {
        showError(QStringLiteral("查询用户名失败：%1").arg(check.lastError().text()));
        return;
    }
    if (check.value(0).toInt() > 0) {
        showError(QStringLiteral("用户名已存在，请更换一个"));
        ui->usernameEdit->setFocus();
        ui->usernameEdit->selectAll();
        return;
    }

    QSqlQuery insert(DatabaseManager::instance().database());
    insert.prepare(QStringLiteral(
        "INSERT INTO User (FULLNAME, USERNAME, PASSWORD) VALUES (?, ?, ?)"));
    insert.addBindValue(fullName);
    insert.addBindValue(username);
    insert.addBindValue(DatabaseManager::sha256(password));
    if (!insert.exec()) {
        showError(QStringLiteral("注册失败：%1").arg(insert.lastError().text()));
        return;
    }

    QMessageBox::information(
        this, QStringLiteral("注册成功"),
        QStringLiteral("账号“%1”注册成功，请使用新账号登录。").arg(username));
    accept();
}

void RegisterDialog::showError(const QString &message)
{
    ui->errorLabel->setText(message);
}
