#include "clientworker.h"

#include "chatprotocol.h"

#include <QJsonDocument>
#include <QJsonObject>
#include <QTcpSocket>

ClientWorker::ClientWorker(qintptr socketDescriptor, QObject *parent)
    : QObject(parent)
{
    qRegisterMetaType<QJsonObject>("QJsonObject");

    m_socket = new QTcpSocket(this);
    m_valid = m_socket->setSocketDescriptor(socketDescriptor);
    if (!m_valid) {
        return;
    }

}

ClientWorker::~ClientWorker() = default;

bool ClientWorker::isValid() const
{
    return m_valid;
}

void ClientWorker::start()
{
    if (!m_socket) {
        return;
    }

    // 先建立信号连接再读取，避免首包在注册完成前被读取后丢失。
    connect(m_socket, &QTcpSocket::readyRead, this, &ClientWorker::onReadyRead);
    connect(m_socket, &QTcpSocket::disconnected, this, &ClientWorker::onDisconnected);

    if (m_socket->state() == QAbstractSocket::UnconnectedState) {
        onDisconnected();
        return;
    }

    onReadyRead();
}

void ClientWorker::sendJson(const QJsonObject &object)
{
    if (!m_socket || m_socket->state() != QAbstractSocket::ConnectedState) {
        return;
    }
    m_socket->write(ChatProtocol::encode(object));
    m_socket->flush();
}

void ClientWorker::closeClient()
{
    if (!m_socket) {
        return;
    }
    if (m_socket->state() == QAbstractSocket::UnconnectedState) {
        onDisconnected();
    } else {
        m_socket->disconnectFromHost();
    }
}

void ClientWorker::onReadyRead()
{
    if (!m_socket) {
        return;
    }

    m_buffer += m_socket->readAll();
    if (m_buffer.size() > 1024 * 1024) {
        emit protocolError(this, QStringLiteral("消息缓冲区超过 1MB，连接关闭"));
        closeClient();
        return;
    }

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

void ClientWorker::processLine(const QByteArray &line)
{
    QJsonParseError parseError;
    const QJsonDocument document = QJsonDocument::fromJson(line, &parseError);
    if (parseError.error != QJsonParseError::NoError || !document.isObject()) {
        emit protocolError(this, QStringLiteral("非法 JSON：%1").arg(parseError.errorString()));
        return;
    }

    const QJsonObject object = document.object();
    const QString type = object.value(QStringLiteral("type")).toString();

    if (type == ChatProtocol::Type::Login) {
        const QString username = object.value(QStringLiteral("username")).toString().trimmed();
        if (username.isEmpty()) {
            emit protocolError(this, QStringLiteral("登录昵称为空"));
            return;
        }
        emit loginRequested(this, username);
    } else if (type == ChatProtocol::Type::Message) {
        const QString text = object.value(QStringLiteral("text")).toString();
        if (!text.isEmpty()) {
            emit messageReceived(this, text);
        }
    } else if (type == ChatProtocol::Type::Private) {
        const QString target = object.value(QStringLiteral("target")).toString();
        const QString text = object.value(QStringLiteral("text")).toString();
        if (!target.isEmpty() && !text.isEmpty()) {
            emit privateReceived(this, target, text);
        }
    } else {
        emit protocolError(this, QStringLiteral("未知消息类型：%1").arg(type));
    }
}

void ClientWorker::onDisconnected()
{
    if (m_disconnected) {
        return;
    }
    m_disconnected = true;
    emit disconnected(this);
    emit finished();
}
