#include "messagetask.h"

#include "chatserver.h"
#include "clientsession.h"
#include "protocol.h"

#include <QJsonObject>
#include <QMetaObject>

ParseTask::ParseTask(ChatServer *server, ClientSession *session, QByteArray line)
    : m_server(server)
    , m_session(session)
    , m_line(std::move(line))
{
    // 任务由线程池负责回收，不需要手动 delete
    setAutoDelete(true);
}

void ParseTask::run()
{
    QJsonObject object;
    QString error;
    // 纯计算工作放在工作线程，避免在 GUI 线程里解析可能很大的 JSON
    const bool parseOk = Protocol::decodeLine(m_line, &object, &error);

    ChatServer *server = m_server.data();
    if (!server)
        return; // 服务器已析构，任务直接丢弃

    const QPointer<ChatServer> serverGuard = m_server;
    const QPointer<ClientSession> sessionGuard = m_session;

    // 回到服务器所在线程（主线程）处理业务逻辑
    QMetaObject::invokeMethod(
        server,
        [serverGuard, sessionGuard, object, error, parseOk]() {
            if (ChatServer *srv = serverGuard.data())
                srv->handleParsedResult(sessionGuard.data(), object, error, parseOk);
        },
        Qt::QueuedConnection);
}
