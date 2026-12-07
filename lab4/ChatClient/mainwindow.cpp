#include "mainwindow.h"
#include "ui_mainwindow.h"

#include "chatclient.h"
#include "chatprotocol.h"
#include "studentinfo.h"

#include <QFormLayout>
#include <QHBoxLayout>
#include <QHostAddress>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPushButton>
#include <QStackedWidget>
#include <QTextBrowser>
#include <QTextCursor>
#include <QVBoxLayout>

MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent)
    , ui(new Ui::MainWindow)
{
    ui->setupUi(this);
    buildUi();

    m_client = new ChatClient(this);
    connect(m_client, &ChatClient::loginSucceeded, this, &MainWindow::handleLoginSucceeded);
    connect(m_client, &ChatClient::loginFailed, this, &MainWindow::handleLoginFailed);
    connect(m_client, &ChatClient::messageReceived, this, &MainWindow::handleMessage);
    connect(m_client, &ChatClient::privateReceived, this, &MainWindow::handlePrivateMessage);
    connect(m_client, &ChatClient::systemMessage, this, &MainWindow::handleSystemMessage);
    connect(m_client, &ChatClient::userListChanged, this, &MainWindow::handleUserList);
    connect(m_client, &ChatClient::disconnected, this, &MainWindow::handleDisconnected);
    connect(m_client, &ChatClient::errorOccurred, this, &MainWindow::handleError);
}

MainWindow::~MainWindow()
{
    delete ui;
}

void MainWindow::buildUi()
{
    m_stack = ui->stackedWidget;
    m_loginPage = ui->loginPage;
    m_chatPage = ui->chatPage;
    m_ipEdit = ui->ipEdit;
    m_nicknameEdit = ui->nicknameEdit;
    m_loginButton = ui->loginButton;
    m_loginStatus = ui->loginStatus;
    m_chatView = ui->chatView;
    m_inputEdit = ui->inputEdit;
    m_sendButton = ui->sendButton;
    m_exitButton = ui->exitButton;
    m_userList = ui->userList;
    m_privateLabel = ui->privateLabel;
    m_cancelPrivateButton = ui->cancelPrivateButton;

    ui->headerLabel->setText(StudentInfo::chatTitle());
    ui->headerLabel->setContentsMargins(18, 0, 18, 0);
    ui->loginCard->setAttribute(Qt::WA_StyledBackground, true);
    ui->loginButton->setObjectName(QStringLiteral("primary"));
    ui->sendButton->setObjectName(QStringLiteral("primary"));
    ui->exitButton->setObjectName(QStringLiteral("danger"));
    ui->centralwidget->setStyleSheet(QStringLiteral(
        "QWidget { background: #f4f6f8; color: #253b35; }"
        "QWidget#loginCard { background: white; border: 1px solid #cfe0da; border-radius: 12px; }"
        "QLabel#headerLabel { background: #00a884; color: white; font-size: 22px; font-weight: bold; }"
        "QLabel#loginTitle { background: transparent; border: none; font-size: 20px; "
        "font-weight: bold; color: #1f4d40; }"
        "QLabel#loginStatus { background: transparent; border: none; color: #b04444; font-size: 12px; }"
        "QLabel#portHint { background: transparent; border: none; color: #7f948c; font-size: 11px; }"
        "QLabel#usersTitle { background: transparent; border: none; font-weight: bold; color: #1f4d40; }"
        "QLabel#privateLabel { background: transparent; border: none; color: #607d73; font-size: 12px; }"
        "QLineEdit { background: white; border: 1px solid #b8ccc4; border-radius: 4px; "
        "padding: 6px 8px; min-height: 20px; }"
        "QLineEdit:focus { border: 2px solid #00a884; }"
        "QPushButton { background: white; border: 1px solid #b8ccc4; border-radius: 4px; "
        "padding: 6px 14px; min-height: 20px; }"
        "QPushButton:hover { border-color: #00a884; color: #007f64; }"
        "QPushButton#primary { background: #00a884; color: white; border: none; }"
        "QPushButton#primary:hover { background: #008f70; }"
        "QPushButton#danger { color: #c0392b; border-color: #e2b7b1; }"
        "QListWidget, QTextBrowser { background: white; border: 1px solid #b8ccc4; }"
        "QTextBrowser { padding: 6px; }"));

    connect(m_loginButton, &QPushButton::clicked, this, &MainWindow::attemptLogin);
    connect(m_nicknameEdit, &QLineEdit::returnPressed, this, &MainWindow::attemptLogin);
    connect(m_ipEdit, &QLineEdit::returnPressed, this, &MainWindow::attemptLogin);
    connect(m_sendButton, &QPushButton::clicked, this, &MainWindow::sendMessage);
    connect(m_inputEdit, &QLineEdit::returnPressed, this, &MainWindow::sendMessage);
    connect(m_exitButton, &QPushButton::clicked, this, &MainWindow::leaveChat);
    connect(m_userList, &QListWidget::itemDoubleClicked,
            this, &MainWindow::handleUserDoubleClicked);
    connect(m_cancelPrivateButton, &QPushButton::clicked, this, [this]() {
        setPrivateTarget(QString());
    });

    m_stack->setCurrentWidget(m_loginPage);
    m_nicknameEdit->setFocus();
}

void MainWindow::attemptLogin()
{
    const QString host = m_ipEdit->text().trimmed();
    const QString nickname = m_nicknameEdit->text().trimmed();

    if (host.isEmpty() || QHostAddress(host).isNull()) {
        m_loginStatus->setText(QStringLiteral("服务器 IP 地址不合法"));
        return;
    }
    if (nickname.isEmpty() || nickname.size() > 20 || nickname.contains(QLatin1Char(' '))) {
        m_loginStatus->setText(QStringLiteral("昵称需为 1-20 个字符且不能包含空格"));
        return;
    }

    m_nickname = nickname;
    m_loginButton->setEnabled(false);
    m_loginStatus->setStyleSheet(QStringLiteral("color: #607d73; font-size: 12px;"));
    m_loginStatus->setText(QStringLiteral("正在连接服务器..."));
    m_client->connectToServer(host, ChatProtocol::ServerPort, nickname);
}

void MainWindow::handleLoginSucceeded(const QString &nickname)
{
    m_nickname = nickname;
    m_loginButton->setEnabled(true);
    m_loginStatus->clear();
    m_chatView->clear();
    m_userList->clear();
    setPrivateTarget(QString());
    appendMessage(QStringLiteral("<span style='color:#607d73'>已登录聊天室，昵称为 %1</span>")
                      .arg(nickname.toHtmlEscaped()));
    m_stack->setCurrentWidget(m_chatPage);
    m_inputEdit->setFocus();
}

void MainWindow::handleLoginFailed(const QString &reason)
{
    m_loginButton->setEnabled(true);
    m_loginStatus->setStyleSheet(QStringLiteral("color: #b04444; font-size: 12px;"));
    m_loginStatus->setText(reason.isEmpty() ? QStringLiteral("登录失败") : reason);
    m_stack->setCurrentWidget(m_loginPage);
}

void MainWindow::handleMessage(const QString &sender, const QString &text)
{
    appendMessage(QStringLiteral("<b>%1</b>：%2")
                      .arg(sender.toHtmlEscaped(), text.toHtmlEscaped()));
}

void MainWindow::handlePrivateMessage(const QString &sender, const QString &target,
                                      const QString &text)
{
    const QString display = sender == m_nickname
                                ? QStringLiteral("[私聊] 我 → %1：%2").arg(target, text)
                                : QStringLiteral("[私聊] %1 → 我：%2").arg(sender, text);
    appendMessage(QStringLiteral("<span style='color:#b06a00'>%1</span>")
                      .arg(display.toHtmlEscaped()));
}

void MainWindow::handleSystemMessage(const QString &text)
{
    appendMessage(QStringLiteral("<span style='color:#607d73'>* %1</span>")
                      .arg(text.toHtmlEscaped()));
}

void MainWindow::handleUserList(const QStringList &users)
{
    m_userList->clear();
    m_userList->addItems(users);
    if (!m_privateTarget.isEmpty() && !users.contains(m_privateTarget)) {
        setPrivateTarget(QString());
    }
}

void MainWindow::handleDisconnected(const QString &reason)
{
    const bool wasChatting = m_stack->currentWidget() == m_chatPage;
    if (wasChatting) {
        returnToLogin(reason);
    } else {
        m_loginButton->setEnabled(true);
        m_stack->setCurrentWidget(m_loginPage);
    }
}

void MainWindow::handleError(const QString &message)
{
    if (m_stack->currentWidget() == m_chatPage) {
        appendMessage(QStringLiteral("<span style='color:#b04444'>错误：%1</span>")
                          .arg(message.toHtmlEscaped()));
    } else {
        m_loginStatus->setStyleSheet(QStringLiteral("color: #b04444; font-size: 12px;"));
        m_loginStatus->setText(message);
    }
}

void MainWindow::handleUserDoubleClicked()
{
    const auto *item = m_userList->currentItem();
    if (item) {
        setPrivateTarget(item->text());
    }
}

void MainWindow::sendMessage()
{
    const QString text = m_inputEdit->text().trimmed();
    if (text.isEmpty()) {
        return;
    }

    if (m_privateTarget.isEmpty()) {
        m_client->sendMessage(text);
    } else {
        m_client->sendPrivateMessage(m_privateTarget, text);
    }
    m_inputEdit->clear();
    m_inputEdit->setFocus();
}

void MainWindow::leaveChat()
{
    m_client->disconnectFromServer();
    returnToLogin(QStringLiteral("已退出聊天室"));
}

void MainWindow::setPrivateTarget(const QString &target)
{
    m_privateTarget = target;
    if (target.isEmpty()) {
        m_privateLabel->setText(QStringLiteral("私聊：无"));
        m_cancelPrivateButton->setEnabled(false);
        m_inputEdit->setPlaceholderText(QStringLiteral("输入消息，回车发送"));
    } else {
        m_privateLabel->setText(QStringLiteral("私聊：%1").arg(target));
        m_cancelPrivateButton->setEnabled(true);
        m_inputEdit->setPlaceholderText(QStringLiteral("私聊 %1，回车发送").arg(target));
    }
    m_inputEdit->setFocus();
}

void MainWindow::returnToLogin(const QString &status)
{
    m_stack->setCurrentWidget(m_loginPage);
    m_loginButton->setEnabled(true);
    m_userList->clear();
    setPrivateTarget(QString());
    if (!status.isEmpty()) {
        m_loginStatus->setStyleSheet(QStringLiteral("color: #b04444; font-size: 12px;"));
        m_loginStatus->setText(status);
    } else {
        m_loginStatus->clear();
    }
}

void MainWindow::appendMessage(const QString &html)
{
    m_chatView->append(html);
    m_chatView->moveCursor(QTextCursor::End);
}
