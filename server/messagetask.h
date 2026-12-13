#ifndef MESSAGETASK_H
#define MESSAGETASK_H

#include <QByteArray>
#include <QPointer>
#include <QRunnable>

class ChatServer;
class ClientSession;

/**
 * 线程池任务：在 QThreadPool 的工作线程中完成一条报文的 JSON 解析与基本校验。
 *
 * 注意：任务内不直接访问 ChatServer 的用户表（那是主线程的数据），
 * 也不直接写 socket（socket 属于主线程）。解析结果通过队列连接投递回主线程，
 * 这是 Qt 中跨线程通信的标准做法（事件队列 + 隐式数据拷贝）。
 */
class ParseTask : public QRunnable
{
public:
    ParseTask(ChatServer *server, ClientSession *session, QByteArray line);
    void run() override;

private:
    QPointer<ChatServer> m_server;
    QPointer<ClientSession> m_session;
    QByteArray m_line;
};

#endif // MESSAGETASK_H
