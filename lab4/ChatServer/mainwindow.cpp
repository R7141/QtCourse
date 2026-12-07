#include "mainwindow.h"
#include "ui_mainwindow.h"

#include "chatserver.h"

#include <QCloseEvent>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QTextEdit>
#include <QTextCursor>
#include <QVBoxLayout>

MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent)
    , ui(new Ui::MainWindow)
{
    ui->setupUi(this);
    buildUi();

    m_server = new ChatServer(this);
    connect(m_server, &ChatServer::logMessage, this, &MainWindow::appendLog);
    connect(m_server, &ChatServer::serverStateChanged,
            this, &MainWindow::updateServerState);
    connect(m_server, &ChatServer::clientCountChanged,
            this, &MainWindow::updateClientCount);

    QString error;
    if (!m_server->startServer(12345, &error)) {
        appendLog(error);
        updateServerState(false);
    }
}

MainWindow::~MainWindow()
{
    delete ui;
}

void MainWindow::buildUi()
{
    m_logEdit = ui->logEdit;
    m_toggleButton = ui->toggleButton;
    m_statusLabel = ui->statusLabel;
    m_countLabel = ui->countLabel;

    ui->headerLabel->setContentsMargins(18, 0, 18, 0);
    ui->headerLabel->setAlignment(Qt::AlignLeft | Qt::AlignVCenter);
    ui->toggleButton->setObjectName(QStringLiteral("primary"));
    ui->centralwidget->setStyleSheet(QStringLiteral(
        "QWidget { background: #f4f6f8; }"
        "QLabel#headerLabel { background: #00a884; color: white; "
        "font-size: 22px; font-weight: bold; }"
        "QTextEdit#logEdit { background: #ffffff; border: 1px solid #c9d6d0; "
        "margin: 12px; padding: 8px; font-family: Consolas, 'Microsoft YaHei'; "
        "font-size: 12px; }"
        "QPushButton#primary { background: #00a884; border: none; border-radius: 4px; "
        "color: white; font-size: 14px; }"
        "QPushButton#primary:hover { background: #008f70; }"
        "QPushButton#primary:disabled { background: #9bbdb2; }"));

    connect(m_toggleButton, &QPushButton::clicked, this, &MainWindow::toggleServer);
    updateServerState(false);
    updateClientCount(0);
}

void MainWindow::toggleServer()
{
    if (m_server->isListening()) {
        m_server->stopServer();
    } else {
        QString error;
        if (!m_server->startServer(12345, &error)) {
            appendLog(error);
            updateServerState(false);
        }
    }
}

void MainWindow::appendLog(const QString &message)
{
    m_logEdit->append(message);
    m_logEdit->moveCursor(QTextCursor::End);
}

void MainWindow::updateServerState(bool running)
{
    m_toggleButton->setText(running ? QStringLiteral("停止服务器")
                                    : QStringLiteral("启动服务器"));
    m_statusLabel->setText(running ? QStringLiteral("状态：运行中（端口 12345）")
                                   : QStringLiteral("状态：已停止"));
    m_statusLabel->setStyleSheet(running
                                     ? QStringLiteral("color: #12805c; font-size: 13px;")
                                     : QStringLiteral("color: #b04444; font-size: 13px;"));
}

void MainWindow::updateClientCount(int count)
{
    m_countLabel->setText(QStringLiteral("在线人数：%1").arg(count));
}

void MainWindow::closeEvent(QCloseEvent *event)
{
    if (m_server) {
        m_server->stopServer();
    }
    QMainWindow::closeEvent(event);
}
