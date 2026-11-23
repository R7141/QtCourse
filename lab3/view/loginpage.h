#ifndef LOGINPAGE_H
#define LOGINPAGE_H

#include <QWidget>

namespace Ui {
class LoginPage;
}

class LoginPage : public QWidget
{
    Q_OBJECT

public:
    explicit LoginPage(QWidget *parent = nullptr);
    ~LoginPage() override;

    void reset();

signals:
    void loginSucceeded(const QString &fullName);

private slots:
    void attemptLogin();

private:
    void showError(const QString &message);
    void clearError();

    Ui::LoginPage *ui;
};

#endif // LOGINPAGE_H
