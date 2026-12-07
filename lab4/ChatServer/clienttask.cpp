#include "clienttask.h"

#include "chatserver.h"
#include "clientworker.h"

#include <QEventLoop>
#include <QMetaObject>

ClientTask::ClientTask(qintptr socketDescriptor, ChatServer *server)
    : m_socketDescriptor(socketDescriptor)
    , m_server(server)
{
}

void ClientTask::run()
{
    auto *worker = new ClientWorker(m_socketDescriptor);
    if (!worker->isValid()) {
        delete worker;
        return;
    }

    QMetaObject::invokeMethod(m_server, [server = m_server, worker]() {
        server->registerWorker(worker);
    }, Qt::QueuedConnection);

    QEventLoop loop;
    QObject::connect(worker, &ClientWorker::finished, &loop, &QEventLoop::quit);
    loop.exec();

    QMetaObject::invokeMethod(m_server, [server = m_server, worker]() {
        server->unregisterWorker(worker);
    }, Qt::QueuedConnection);

    delete worker;
}
