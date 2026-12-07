#ifndef CHATSERVER_H
#define CHATSERVER_H

#include <QHash>
#include <QJsonObject>
#include <QList>
#include <QPointer>
#include <QThreadPool>
#include <QTcpServer>

class ClientWorker;

class ChatServer : public QTcpServer
{
    Q_OBJECT

public:
    explicit ChatServer(QObject *parent = nullptr);
    ~ChatServer() override;

    bool startServer(quint16 port = 12345, QString *errorMessage = nullptr);
    void stopServer();

    void registerWorker(ClientWorker *worker);
    void unregisterWorker(ClientWorker *worker);

signals:
    void logMessage(const QString &message);
    void serverStateChanged(bool running);
    void clientCountChanged(int count);

protected:
    void incomingConnection(qintptr socketDescriptor) override;

private slots:
    void onLoginRequested(ClientWorker *worker, const QString &username);
    void onMessage(ClientWorker *worker, const QString &text);
    void onPrivateMessage(ClientWorker *worker, const QString &target, const QString &text);
    void onWorkerDisconnected(ClientWorker *worker);
    void onProtocolError(ClientWorker *worker, const QString &message);

private:
    void sendTo(ClientWorker *worker, const QJsonObject &object);
    void broadcast(const QJsonObject &object, ClientWorker *exclude = nullptr);
    void broadcastUserList();
    void handleDisconnect(ClientWorker *worker);
    QString usernameOf(ClientWorker *worker) const;
    void log(const QString &message);

    QThreadPool m_pool;
    QHash<QString, QPointer<ClientWorker>> m_users;
    QHash<ClientWorker *, QString> m_workerNames;
    QList<QPointer<ClientWorker>> m_workers;
    bool m_stopping = false;
};

#endif // CHATSERVER_H
