#include "chatserver.h"

#include "chatprotocol.h"
#include "clienttask.h"
#include "clientworker.h"

#include <QDateTime>
#include <QJsonArray>
#include <QMetaObject>
#include <QStringList>

ChatServer::ChatServer(QObject *parent)
    : QTcpServer(parent)
{
    qRegisterMetaType<QJsonObject>("QJsonObject");
    m_pool.setMaxThreadCount(32);
}

ChatServer::~ChatServer()
{
    if (isListening()) {
        stopServer();
    }
}

bool ChatServer::startServer(quint16 port, QString *errorMessage)
{
    if (isListening()) {
        return true;
    }

    if (!listen(QHostAddress::Any, port)) {
        const QString error = QStringLiteral("服务器启动失败：%1").arg(errorString());
        log(error);
        if (errorMessage) {
            *errorMessage = error;
        }
        return false;
    }

    m_stopping = false;
    log(QStringLiteral("服务器已启动，监听端口 %1").arg(port));
    emit serverStateChanged(true);
    emit clientCountChanged(m_users.size());
    return true;
}

void ChatServer::stopServer()
{
    if (!isListening()) {
        return;
    }

    m_stopping = true;
    close();
    log(QStringLiteral("正在停止服务器..."));

    const auto workers = m_workers;
    for (const QPointer<ClientWorker> &worker : workers) {
        if (!worker.isNull()) {
            QMetaObject::invokeMethod(worker.data(), "closeClient", Qt::QueuedConnection);
        }
    }

    m_pool.waitForDone(3000);
    m_workers.clear();
    m_users.clear();
    m_workerNames.clear();
    m_stopping = false;

    log(QStringLiteral("服务器已停止"));
    emit clientCountChanged(0);
    emit serverStateChanged(false);
}

void ChatServer::incomingConnection(qintptr socketDescriptor)
{
    if (m_stopping) {
        return;
    }
    log(QStringLiteral("收到新的 TCP 连接"));
    m_pool.start(new ClientTask(socketDescriptor, this));
}

void ChatServer::registerWorker(ClientWorker *worker)
{
    if (!worker) {
        return;
    }

    connect(worker, &ClientWorker::loginRequested,
            this, &ChatServer::onLoginRequested, Qt::QueuedConnection);
    connect(worker, &ClientWorker::messageReceived,
            this, &ChatServer::onMessage, Qt::QueuedConnection);
    connect(worker, &ClientWorker::privateReceived,
            this, &ChatServer::onPrivateMessage, Qt::QueuedConnection);
    connect(worker, &ClientWorker::disconnected,
            this, &ChatServer::onWorkerDisconnected, Qt::QueuedConnection);
    connect(worker, &ClientWorker::protocolError,
            this, &ChatServer::onProtocolError, Qt::QueuedConnection);

    m_workers.append(QPointer<ClientWorker>(worker));
    log(QStringLiteral("客户端线程已就绪"));

    QMetaObject::invokeMethod(worker, "start", Qt::QueuedConnection);
}

void ChatServer::unregisterWorker(ClientWorker *worker)
{
    for (int i = m_workers.size() - 1; i >= 0; --i) {
        if (m_workers.at(i).isNull() || m_workers.at(i).data() == worker) {
            m_workers.removeAt(i);
        }
    }
    handleDisconnect(worker);
}

void ChatServer::onLoginRequested(ClientWorker *worker, const QString &username)
{
    if (m_stopping || !worker) {
        return;
    }

    QString name = username.trimmed();
    if (name.isEmpty() || name.size() > 20 || name.contains(QLatin1Char(' '))) {
        sendTo(worker, QJsonObject{{QStringLiteral("type"), ChatProtocol::Type::LoginFail},
                                   {QStringLiteral("reason"), QStringLiteral("昵称不合法")}});
        QMetaObject::invokeMethod(worker, "closeClient", Qt::QueuedConnection);
        return;
    }

    if (!m_workerNames.value(worker).isEmpty()) {
        sendTo(worker, QJsonObject{{QStringLiteral("type"), ChatProtocol::Type::LoginFail},
                                   {QStringLiteral("reason"), QStringLiteral("该连接已经登录")}});
        return;
    }

    if (m_users.contains(name) && !m_users.value(name).isNull()) {
        sendTo(worker, QJsonObject{{QStringLiteral("type"), ChatProtocol::Type::LoginFail},
                                   {QStringLiteral("reason"), QStringLiteral("昵称已存在")}});
        QMetaObject::invokeMethod(worker, "closeClient", Qt::QueuedConnection);
        log(QStringLiteral("拒绝重复昵称：%1").arg(name));
        return;
    }

    m_users.insert(name, QPointer<ClientWorker>(worker));
    m_workerNames.insert(worker, name);
    sendTo(worker, QJsonObject{{QStringLiteral("type"), ChatProtocol::Type::LoginOk},
                               {QStringLiteral("username"), name}});
    log(QStringLiteral("用户登录：%1").arg(name));

    broadcast(QJsonObject{{QStringLiteral("type"), ChatProtocol::Type::System},
                          {QStringLiteral("text"), QStringLiteral("%1 加入聊天室").arg(name)}});
    broadcastUserList();
    emit clientCountChanged(m_users.size());
}

void ChatServer::onMessage(ClientWorker *worker, const QString &text)
{
    if (m_stopping) {
        return;
    }
    const QString sender = usernameOf(worker);
    if (sender.isEmpty()) {
        sendTo(worker, QJsonObject{{QStringLiteral("type"), ChatProtocol::Type::Error},
                                   {QStringLiteral("message"), QStringLiteral("请先登录")}});
        return;
    }
    if (text.size() > 5000) {
        sendTo(worker, QJsonObject{{QStringLiteral("type"), ChatProtocol::Type::Error},
                                   {QStringLiteral("message"), QStringLiteral("消息过长")}});
        return;
    }

    const QJsonObject message{{QStringLiteral("type"), ChatProtocol::Type::Message},
                              {QStringLiteral("sender"), sender},
                              {QStringLiteral("text"), text}};
    log(QStringLiteral("广播 %1：%2").arg(sender, text));
    broadcast(message);
}

void ChatServer::onPrivateMessage(ClientWorker *worker, const QString &target, const QString &text)
{
    if (m_stopping) {
        return;
    }
    const QString sender = usernameOf(worker);
    if (sender.isEmpty()) {
        return;
    }

    const QPointer<ClientWorker> receiver = m_users.value(target);
    if (receiver.isNull()) {
        sendTo(worker, QJsonObject{{QStringLiteral("type"), ChatProtocol::Type::Error},
                                   {QStringLiteral("message"), QStringLiteral("用户 %1 不在线").arg(target)}});
        log(QStringLiteral("私聊失败：%1 -> %2（离线）").arg(sender, target));
        return;
    }

    const QJsonObject message{{QStringLiteral("type"), ChatProtocol::Type::Private},
                              {QStringLiteral("sender"), sender},
                              {QStringLiteral("target"), target},
                              {QStringLiteral("text"), text}};
    sendTo(worker, message);
    if (receiver.data() != worker) {
        sendTo(receiver.data(), message);
    }
    log(QStringLiteral("私聊 %1 -> %2：%3").arg(sender, target, text));
}

void ChatServer::onWorkerDisconnected(ClientWorker *worker)
{
    handleDisconnect(worker);
}

void ChatServer::onProtocolError(ClientWorker *worker, const QString &message)
{
    log(QStringLiteral("协议错误：%1").arg(message));
    sendTo(worker, QJsonObject{{QStringLiteral("type"), ChatProtocol::Type::Error},
                               {QStringLiteral("message"), message}});
}

void ChatServer::sendTo(ClientWorker *worker, const QJsonObject &object)
{
    if (!worker) {
        return;
    }
    QMetaObject::invokeMethod(worker, "sendJson", Qt::QueuedConnection, Q_ARG(QJsonObject, object));
}

void ChatServer::broadcast(const QJsonObject &object, ClientWorker *exclude)
{
    for (const QPointer<ClientWorker> &worker : m_users) {
        if (worker.isNull() || worker.data() == exclude) {
            continue;
        }
        sendTo(worker.data(), object);
    }
}

void ChatServer::broadcastUserList()
{
    QStringList names;
    for (auto it = m_users.constBegin(); it != m_users.constEnd(); ++it) {
        if (!it.value().isNull()) {
            names.append(it.key());
        }
    }
    names.sort(Qt::CaseInsensitive);

    QJsonArray users;
    for (const QString &name : names) {
        users.append(name);
    }
    broadcast(QJsonObject{{QStringLiteral("type"), ChatProtocol::Type::UserList},
                          {QStringLiteral("users"), users}});
}

void ChatServer::handleDisconnect(ClientWorker *worker)
{
    const QString name = m_workerNames.take(worker);
    if (!name.isEmpty()) {
        m_users.remove(name);
        log(QStringLiteral("用户退出：%1").arg(name));
        if (!m_stopping) {
            broadcast(QJsonObject{{QStringLiteral("type"), ChatProtocol::Type::System},
                                  {QStringLiteral("text"), QStringLiteral("%1 离开聊天室").arg(name)}});
            broadcastUserList();
        }
        emit clientCountChanged(m_users.size());
    }
}

QString ChatServer::usernameOf(ClientWorker *worker) const
{
    return m_workerNames.value(worker);
}

void ChatServer::log(const QString &message)
{
    const QString line = QStringLiteral("[%1] %2")
                             .arg(QDateTime::currentDateTime().toString(QStringLiteral("HH:mm:ss")),
                                  message);
    emit logMessage(line);
}
