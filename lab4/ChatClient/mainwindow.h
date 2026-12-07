#ifndef MAINWINDOW_H
#define MAINWINDOW_H

#include <QMainWindow>
#include <QStringList>

namespace Ui {
class MainWindow;
}

class ChatClient;
class QLabel;
class QLineEdit;
class QListWidget;
class QPushButton;
class QStackedWidget;
class QTextBrowser;
class QWidget;

class MainWindow : public QMainWindow
{
    Q_OBJECT

public:
    explicit MainWindow(QWidget *parent = nullptr);
    ~MainWindow() override;

private slots:
    void attemptLogin();
    void sendMessage();
    void leaveChat();
    void handleLoginSucceeded(const QString &nickname);
    void handleLoginFailed(const QString &reason);
    void handleMessage(const QString &sender, const QString &text);
    void handlePrivateMessage(const QString &sender, const QString &target, const QString &text);
    void handleSystemMessage(const QString &text);
    void handleUserList(const QStringList &users);
    void handleDisconnected(const QString &reason);
    void handleError(const QString &message);
    void handleUserDoubleClicked();

private:
    void buildUi();
    void appendMessage(const QString &html);
    void setPrivateTarget(const QString &target);
    void returnToLogin(const QString &status = QString());

    Ui::MainWindow *ui;
    ChatClient *m_client = nullptr;
    QStackedWidget *m_stack = nullptr;
    QWidget *m_loginPage = nullptr;
    QWidget *m_chatPage = nullptr;

    QLineEdit *m_ipEdit = nullptr;
    QLineEdit *m_nicknameEdit = nullptr;
    QPushButton *m_loginButton = nullptr;
    QLabel *m_loginStatus = nullptr;

    QTextBrowser *m_chatView = nullptr;
    QLineEdit *m_inputEdit = nullptr;
    QPushButton *m_sendButton = nullptr;
    QPushButton *m_exitButton = nullptr;
    QListWidget *m_userList = nullptr;
    QLabel *m_privateLabel = nullptr;
    QPushButton *m_cancelPrivateButton = nullptr;

    QString m_privateTarget;
    QString m_nickname;
};

#endif // MAINWINDOW_H
