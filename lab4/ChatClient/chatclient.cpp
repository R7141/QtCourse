#include "chatclient.h"

#include "chatprotocol.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QStringList>

ChatClient::ChatClient(QObject *parent)
    : QObject(parent)
    , m_socket(new QTcpSocket(this))
{
    connect(m_socket, &QTcpSocket::connected, this, &ChatClient::onConnected);
    connect(m_socket, &QTcpSocket::readyRead, this, &ChatClient::onReadyRead);
    connect(m_socket, &QTcpSocket::disconnected, this, &ChatClient::onDisconnected);
#if QT_VERSION >= QT_VERSION_CHECK(5, 15, 0)
    connect(m_socket, &QTcpSocket::errorOccurred, this, &ChatClient::onSocketError);
#else
    connect(m_socket, QOverload<QAbstractSocket::SocketError>::of(&QAbstractSocket::error),
            this, &ChatClient::onSocketError);
#endif
}

void ChatClient::connectToServer(const QString &host, quint16 port, const QString &nickname)
{
    m_nickname = nickname.trimmed();
    m_buffer.clear();
    m_loggedIn = false;
    m_disconnectSignaled = false;

    if (m_socket->state() != QAbstractSocket::UnconnectedState) {
        m_socket->abort();
    }
    m_socket->connectToHost(host, port);
}

void ChatClient::disconnectFromServer()
{
    if (m_socket->state() == QAbstractSocket::UnconnectedState) {
        return;
    }
    m_socket->disconnectFromHost();
}

bool ChatClient::isLoggedIn() const
{
    return m_loggedIn;
}

void ChatClient::sendMessage(const QString &text)
{
    if (!m_loggedIn || text.trimmed().isEmpty()) {
        return;
    }
    sendJson(QJsonObject{{QStringLiteral("type"), ChatProtocol::Type::Message},
                         {QStringLiteral("text"), text}});
}

void ChatClient::sendPrivateMessage(const QString &target, const QString &text)
{
    if (!m_loggedIn || target.isEmpty() || text.trimmed().isEmpty()) {
        return;
    }
    sendJson(QJsonObject{{QStringLiteral("type"), ChatProtocol::Type::Private},
                         {QStringLiteral("target"), target},
                         {QStringLiteral("text"), text}});
}

void ChatClient::onConnected()
{
    m_disconnectSignaled = false;
    sendJson(QJsonObject{{QStringLiteral("type"), ChatProtocol::Type::Login},
                         {QStringLiteral("username"), m_nickname}});
}

void ChatClient::onReadyRead()
{
    m_buffer += m_socket->readAll();
    int newlineIndex = m_buffer.indexOf('\n');
    while (newlineIndex >= 0) {
        const QByteArray line = m_buffer.left(newlineIndex).trimmed();
        m_buffer.remove(0, newlineIndex + 1);
        if (!line.isEmpty()) {
            processLine(line);
        }
        newlineIndex = m_buffer.indexOf('\n');
    }
}

void ChatClient::processLine(const QByteArray &line)
{
    QJsonParseError parseError;
    const QJsonDocument document = QJsonDocument::fromJson(line, &parseError);
    if (parseError.error != QJsonParseError::NoError || !document.isObject()) {
        emit errorOccurred(QStringLiteral("收到非法 JSON：%1").arg(parseError.errorString()));
        return;
    }

    const QJsonObject object = document.object();
    const QString type = object.value(QStringLiteral("type")).toString();

    if (type == ChatProtocol::Type::LoginOk) {
        m_loggedIn = true;
        m_nickname = object.value(QStringLiteral("username")).toString(m_nickname);
        emit loginSucceeded(m_nickname);
    } else if (type == ChatProtocol::Type::LoginFail) {
        emit loginFailed(object.value(QStringLiteral("reason")).toString());
        m_socket->disconnectFromHost();
    } else if (type == ChatProtocol::Type::Message) {
        emit messageReceived(object.value(QStringLiteral("sender")).toString(),
                             object.value(QStringLiteral("text")).toString());
    } else if (type == ChatProtocol::Type::Private) {
        emit privateReceived(object.value(QStringLiteral("sender")).toString(),
                             object.value(QStringLiteral("target")).toString(),
                             object.value(QStringLiteral("text")).toString());
    } else if (type == ChatProtocol::Type::System) {
        emit systemMessage(object.value(QStringLiteral("text")).toString());
    } else if (type == ChatProtocol::Type::UserList) {
        QStringList users;
        const QJsonArray array = object.value(QStringLiteral("users")).toArray();
        for (const QJsonValue &value : array) {
            users.append(value.toString());
        }
        emit userListChanged(users);
    } else if (type == ChatProtocol::Type::Error) {
        emit errorOccurred(object.value(QStringLiteral("message")).toString());
    }
}

void ChatClient::onDisconnected()
{
    const bool wasLoggedIn = m_loggedIn;
    m_loggedIn = false;
    m_buffer.clear();
    if (!m_disconnectSignaled) {
        m_disconnectSignaled = true;
        emit disconnected(wasLoggedIn ? QStringLiteral("与服务器断开连接")
                                      : QStringLiteral("连接已关闭"));
    }
}

void ChatClient::onSocketError(QAbstractSocket::SocketError)
{
    const QString message = m_socket->errorString();
    emit errorOccurred(message);

    if (m_socket->state() == QAbstractSocket::UnconnectedState) {
        m_loggedIn = false;
        m_buffer.clear();
        if (!m_disconnectSignaled) {
            m_disconnectSignaled = true;
            emit disconnected(message);
        }
    }
}

void ChatClient::sendJson(const QJsonObject &object)
{
    if (m_socket->state() != QAbstractSocket::ConnectedState) {
        return;
    }
    m_socket->write(ChatProtocol::encode(object));
    m_socket->flush();
}
