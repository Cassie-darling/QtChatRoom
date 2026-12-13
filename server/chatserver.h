#ifndef CHATSERVER_H
#define CHATSERVER_H

#include <QByteArray>
#include <QHash>
#include <QJsonObject>
#include <QQueue>
#include <QSet>
#include <QStringList>
#include <QTcpServer>

class ClientSession;
class QThreadPool;

/**
 * 聊天室服务器核心。
 *
 * 线程模型：
 *   - 主线程：ServerWindow（界面）+ ChatServer（监听、用户注册表、socket 读写）
 *   - 线程池（QThreadPool）：ParseTask 负责 JSON 解析等相对耗时的纯计算工作
 *   - 日志线程：ServerLogWriter（QThread 子类，生产者/消费者信号量同步）
 *
 * 用户注册表 m_users 只允许主线程访问（线程所有权），因此不需要加锁；
 * 线程池任务解析完成后通过 QMetaObject::invokeMethod(..., Qt::QueuedConnection)
 * 回到主线程，再统一修改注册表并向各 socket 写数据。
 *
 * 为保证同一个客户端的消息严格有序，每个会话同一时刻只允许一个解析任务在跑，
 * 后续报文先进入 m_pending 队列，任务完成回到主线程后再派发下一条。
 */
class ChatServer : public QTcpServer
{
    Q_OBJECT
public:
    explicit ChatServer(QObject *parent = nullptr);
    ~ChatServer() override;

    bool startServer(quint16 port);
    void stopServer();

    int onlineCount() const { return m_users.size(); }
    QStringList onlineUsers() const;
    bool isRunning() const { return isListening(); }

    /** 线程池任务完成后回到主线程的处理入口（由 ParseTask 投递） */
    void handleParsedResult(ClientSession *session, const QJsonObject &object,
                            const QString &error, bool parseOk);

signals:
    void logMessage(const QString &line);
    void onlineChanged(int count, const QStringList &users);

private slots:
    void onNewConnection();
    void onSessionLine(ClientSession *session, const QByteArray &line);
    void onSessionDisconnected(ClientSession *session);

private:
    void dispatchTask(ClientSession *session, const QByteArray &line);
    void handleMessage(ClientSession *session, const QJsonObject &object);
    void handleLogin(ClientSession *session, const QJsonObject &object);
    void handleBroadcast(ClientSession *session, const QJsonObject &object);
    void handlePrivate(ClientSession *session, const QJsonObject &object);

    void broadcastObject(const QJsonObject &object, ClientSession *except = nullptr);
    void sendUserListToAll();
    ClientSession *sessionByName(const QString &name) const;

    QHash<ClientSession *, QString> m_users;              // session -> 昵称（主线程专有）
    QHash<ClientSession *, QQueue<QByteArray>> m_pending; // 每个会话待解析的报文
    QSet<ClientSession *> m_busy;                         // 正在线程池中解析的会话
    QThreadPool *m_pool = nullptr;
};

#endif // CHATSERVER_H
