#ifndef CLIENTWORKER_H
#define CLIENTWORKER_H

#include <QByteArray>
#include <QJsonObject>
#include <QObject>

class QTcpSocket;

class ClientWorker : public QObject
{
    Q_OBJECT

public:
    explicit ClientWorker(qintptr socketDescriptor, QObject *parent = nullptr);
    ~ClientWorker() override;

    bool isValid() const;

public slots:
    void sendJson(const QJsonObject &object);
    void closeClient();
    void start();

signals:
    void loginRequested(ClientWorker *worker, const QString &username);
    void messageReceived(ClientWorker *worker, const QString &text);
    void privateReceived(ClientWorker *worker, const QString &target, const QString &text);
    void disconnected(ClientWorker *worker);
    void protocolError(ClientWorker *worker, const QString &message);
    void finished();

private slots:
    void onReadyRead();
    void onDisconnected();

private:
    void processLine(const QByteArray &line);

    QTcpSocket *m_socket = nullptr;
    QByteArray m_buffer;
    bool m_valid = false;
    bool m_disconnected = false;
};

#endif // CLIENTWORKER_H
