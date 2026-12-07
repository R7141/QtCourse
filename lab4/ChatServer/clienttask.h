#ifndef CLIENTTASK_H
#define CLIENTTASK_H

#include <QRunnable>

class ChatServer;

class ClientTask : public QRunnable
{
public:
    ClientTask(qintptr socketDescriptor, ChatServer *server);
    void run() override;

private:
    qintptr m_socketDescriptor;
    ChatServer *m_server;
};

#endif // CLIENTTASK_H
