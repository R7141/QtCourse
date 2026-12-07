#ifndef CHATCLIENT_H
#define CHATCLIENT_H

#include <QByteArray>
#include <QObject>
#include <QStringList>
#include <QTcpSocket>

class ChatClient : public QObject
{
    Q_OBJECT

public:
    explicit ChatClient(QObject *parent = nullptr);

    void connectToServer(const QString &host, quint16 port, const QString &nickname);
    void disconnectFromServer();
    bool isLoggedIn() const;

    void sendMessage(const QString &text);
    void sendPrivateMessage(const QString &target, const QString &text);

signals:
    void loginSucceeded(const QString &nickname);
    void loginFailed(const QString &reason);
    void messageReceived(const QString &sender, const QString &text);
    void privateReceived(const QString &sender, const QString &target, const QString &text);
    void systemMessage(const QString &text);
    void userListChanged(const QStringList &users);
    void disconnected(const QString &reason);
    void errorOccurred(const QString &message);

private slots:
    void onConnected();
    void onReadyRead();
    void onDisconnected();
    void onSocketError(QAbstractSocket::SocketError error);

private:
    void processLine(const QByteArray &line);
    void sendJson(const QJsonObject &object);

    QTcpSocket *m_socket = nullptr;
    QByteArray m_buffer;
    QString m_nickname;
    bool m_loggedIn = false;
    bool m_disconnectSignaled = false;
};

#endif // CHATCLIENT_H
