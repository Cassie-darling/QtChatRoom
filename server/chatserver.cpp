#include "chatserver.h"

#include "clientsession.h"
#include "messagetask.h"
#include "protocol.h"

#include <QJsonArray>
#include <QThread>
#include <QThreadPool>
#include <QTcpSocket>

ChatServer::ChatServer(QObject *parent)
    : QTcpServer(parent)
{
    m_pool = new QThreadPool(this);
    // 线程池大小：取 CPU 核心数，至少 4 个，保证多客户端并发解析能力
    m_pool->setMaxThreadCount(qMax(4, QThread::idealThreadCount()));
    m_pool->setExpiryTimeout(30000);

    connect(this, &QTcpServer::newConnection, this, &ChatServer::onNewConnection);
}

ChatServer::~ChatServer()
{
    stopServer();
    m_pool->waitForDone(3000);
}

bool ChatServer::startServer(quint16 port)
{
    if (isListening())
        return true;

    if (!listen(QHostAddress::Any, port)) {
        emit logMessage(QStringLiteral("[错误] 服务器启动失败：%1").arg(errorString()));
        return false;
    }

    emit logMessage(QStringLiteral("[服务器] 开始监听 0.0.0.0:%1（线程池工作线程数 %2）")
                        .arg(serverPort())
                        .arg(m_pool->maxThreadCount()));
    emit onlineChanged(0, QStringList());
    return true;
}

void ChatServer::stopServer()
{
    if (!isListening() && m_users.isEmpty())
        return;

    close(); // 停止监听，不再接受新连接
    emit logMessage(QStringLiteral("[服务器] 正在停止，断开全部在线用户"));

    const QList<ClientSession *> sessions = m_users.keys();
    for (ClientSession *session : sessions) {
        session->sendLine(
            Protocol::encodeLine(Protocol::makeSystem(QStringLiteral("服务器已关闭，连接即将断开"))));
        session->closeSession();
    }

    // 断开后不再广播用户列表，直接清理注册表，避免停服过程中还向已关闭的 socket 写数据
    m_users.clear();
    m_pending.clear();
    m_busy.clear();

    // 等待线程池中仍在运行的解析任务结束，防止它们回调到正在销毁的对象
    m_pool->waitForDone(3000);

    // 各会话在 disconnected 信号中由 onSessionDisconnected 统一 deleteLater，
    // 这里不再重复删除，避免同一个对象被删除两次。
    emit onlineChanged(0, QStringList());
    emit logMessage(QStringLiteral("[服务器] 已停止监听"));
}

QStringList ChatServer::onlineUsers() const
{
    QStringList users = m_users.values();
    users.sort();
    return users;
}

void ChatServer::onNewConnection()
{
    while (QTcpSocket *socket = nextPendingConnection()) {
        auto *session = new ClientSession(socket, this);
        connect(session, &ClientSession::lineReceived, this, &ChatServer::onSessionLine);
        connect(session, &ClientSession::disconnected, this, &ChatServer::onSessionDisconnected);
        emit logMessage(QStringLiteral("[连接] 新的用户连接上：%1").arg(session->peerAddress()));
    }
}

void ChatServer::onSessionLine(ClientSession *session, const QByteArray &line)
{
    emit logMessage(QStringLiteral("[接收] JSON received %1").arg(QString::fromUtf8(line)));

    // 同一会话保持串行：上一条还在线程池里解析时，先缓存，避免消息乱序或重复广播
    if (m_busy.contains(session)) {
        QQueue<QByteArray> &queue = m_pending[session];
        if (queue.size() > 200) { // 防御：异常客户端疯狂刷屏时丢弃最旧的数据
            queue.dequeue();
        }
        queue.enqueue(line);
        return;
    }
    dispatchTask(session, line);
}

void ChatServer::dispatchTask(ClientSession *session, const QByteArray &line)
{
    m_busy.insert(session);
    m_pool->start(new ParseTask(this, session, line));
}

void ChatServer::handleParsedResult(ClientSession *session, const QJsonObject &object,
                                    const QString &error, bool parseOk)
{
    if (!session)
        return; // 会话已断开，结果丢弃

    m_busy.remove(session);

    if (parseOk) {
        handleMessage(session, object);
    } else {
        emit logMessage(QStringLiteral("[错误] 报文解析失败：%1").arg(error));
        session->sendLine(
            Protocol::encodeLine(Protocol::makeSystem(QStringLiteral("服务器无法解析该消息，已忽略"))));
    }

    // 派发该会话缓存的下一条报文
    auto it = m_pending.find(session);
    if (it != m_pending.end() && !it->isEmpty()) {
        const QByteArray next = it->dequeue();
        if (it->isEmpty())
            m_pending.erase(it);
        dispatchTask(session, next);
    }
}

void ChatServer::handleMessage(ClientSession *session, const QJsonObject &object)
{
    const Protocol::Type type =
        Protocol::typeFromString(object.value(QStringLiteral("type")).toString());

    switch (type) {
    case Protocol::Type::Login:
        handleLogin(session, object);
        break;
    case Protocol::Type::Message:
        handleBroadcast(session, object);
        break;
    case Protocol::Type::Private:
        handlePrivate(session, object);
        break;
    case Protocol::Type::Logout:
        emit logMessage(QStringLiteral("[退出] 用户 %1 请求退出").arg(session->userName()));
        session->closeSession();
        break;
    default:
        emit logMessage(QStringLiteral("[警告] 未知报文类型：%1")
                            .arg(object.value(QStringLiteral("type")).toString()));
        session->sendLine(
            Protocol::encodeLine(Protocol::makeSystem(QStringLiteral("未知的消息类型"))));
        break;
    }
}

void ChatServer::handleLogin(ClientSession *session, const QJsonObject &object)
{
    if (session->isLoggedIn()) {
        session->sendLine(
            Protocol::encodeLine(Protocol::makeSystem(QStringLiteral("你已经登录，无需重复登录"))));
        return;
    }

    const QString nickName = object.value(QStringLiteral("username")).toString().trimmed();
    if (nickName.isEmpty()) {
        session->sendLine(Protocol::encodeLine(Protocol::makeLoginFailed(
            QStringLiteral("昵称不能为空"))));
        emit logMessage(QStringLiteral("[登录] 拒绝登录：昵称为空"));
        return;
    }
    if (nickName.size() > 16) {
        session->sendLine(Protocol::encodeLine(Protocol::makeLoginFailed(
            QStringLiteral("昵称长度不能超过 16 个字符"))));
        emit logMessage(QStringLiteral("[登录] 拒绝登录：昵称过长"));
        return;
    }
    if (sessionByName(nickName)) {
        session->sendLine(Protocol::encodeLine(
            Protocol::makeLoginFailed(QStringLiteral("昵称 %1 已被占用").arg(nickName))));
        emit logMessage(QStringLiteral("[登录] 拒绝登录：昵称 %1 已被占用").arg(nickName));
        return;
    }

    session->setUserName(nickName);
    m_users.insert(session, nickName);

    emit logMessage(QStringLiteral("[登录] 用户 %1 登录成功（当前在线 %2 人）")
                        .arg(nickName)
                        .arg(m_users.size()));

    // 1. 给新用户回执（包含完整用户列表）
    session->sendLine(Protocol::encodeLine(Protocol::makeLoginOk(nickName, onlineUsers())));

    // 2. 通知其他用户有新成员加入
    broadcastObject(Protocol::makeNewUser(nickName), session);
    // 3. 系统提示：加入聊天室
    broadcastObject(Protocol::makeSystem(QStringLiteral("%1 加入了聊天室").arg(nickName)));
    // 4. 所有人都刷新用户列表，保证多客户端用户列表一致
    sendUserListToAll();

    emit onlineChanged(m_users.size(), onlineUsers());
}

void ChatServer::handleBroadcast(ClientSession *session, const QJsonObject &object)
{
    if (!session->isLoggedIn()) {
        session->sendLine(
            Protocol::encodeLine(Protocol::makeSystem(QStringLiteral("请先登录再发送消息"))));
        return;
    }

    QString text = object.value(QStringLiteral("text")).toString();
    text = text.trimmed();
    if (text.isEmpty())
        return;
    if (text.size() > 2000)
        text = text.left(2000);

    emit logMessage(QStringLiteral("[广播] broadcast received from %1").arg(session->userName()));

    // 广播给所有人（包括发送者自己），客户端不做本地回显，避免消息重复显示
    broadcastObject(Protocol::makeMessage(session->userName(), text));
}

void ChatServer::handlePrivate(ClientSession *session, const QJsonObject &object)
{
    if (!session->isLoggedIn()) {
        session->sendLine(
            Protocol::encodeLine(Protocol::makeSystem(QStringLiteral("请先登录再发送消息"))));
        return;
    }

    const QString target = object.value(QStringLiteral("target")).toString().trimmed();
    QString text = object.value(QStringLiteral("text")).toString().trimmed();
    if (text.size() > 2000)
        text = text.left(2000);

    if (target.isEmpty() || text.isEmpty()) {
        session->sendLine(Protocol::encodeLine(Protocol::makePrivateFailed(
            target, QStringLiteral("私聊目标或内容为空"))));
        return;
    }

    ClientSession *targetSession = sessionByName(target);
    if (!targetSession) {
        session->sendLine(Protocol::encodeLine(Protocol::makePrivateFailed(
            target, QStringLiteral("用户 %1 不在线").arg(target))));
        emit logMessage(QStringLiteral("[私聊] %1 -> %2 失败：对方不在线")
                            .arg(session->userName(), target));
        return;
    }

    const QJsonObject packet = Protocol::makePrivate(session->userName(), target, text);
    const QByteArray line = Protocol::encodeLine(packet);
    // 服务器中转：分别投递给接收方与发送方（发送方用于显示自己发出的私聊）
    targetSession->sendLine(line);
    session->sendLine(line);

    emit logMessage(QStringLiteral("[私聊] %1 -> %2 : %3")
                        .arg(session->userName(), target, Protocol::toCompactString(packet)));
}

void ChatServer::broadcastObject(const QJsonObject &object, ClientSession *except)
{
    const QByteArray line = Protocol::encodeLine(object);
    const QString compact = Protocol::toCompactString(object);
    const QList<ClientSession *> receivers = m_users.keys();

    for (ClientSession *session : receivers) {
        if (session == except)
            continue;
        session->sendLine(line);
        emit logMessage(QStringLiteral("[发送] Sending to %1 - %2")
                            .arg(session->userName(), compact));
    }
}

void ChatServer::sendUserListToAll()
{
    broadcastObject(Protocol::makeUserList(onlineUsers()));
}

ClientSession *ChatServer::sessionByName(const QString &name) const
{
    for (auto it = m_users.constBegin(); it != m_users.constEnd(); ++it) {
        if (it.value() == name)
            return it.key();
    }
    return nullptr;
}

void ChatServer::onSessionDisconnected(ClientSession *session)
{
    const QString nickName = m_users.value(session);

    m_busy.remove(session);
    m_pending.remove(session);

    if (!nickName.isEmpty()) {
        m_users.remove(session);
        emit logMessage(QStringLiteral("[断开] 用户 %1 断开连接（当前在线 %2 人）")
                            .arg(nickName)
                            .arg(m_users.size()));

        // 广播退出事件 + 最新用户列表，保证其他客户端界面上的列表保持一致
        broadcastObject(Protocol::makeUserLeft(nickName));
        broadcastObject(Protocol::makeSystem(QStringLiteral("%1 离开了聊天室").arg(nickName)));
        sendUserListToAll();
        emit onlineChanged(m_users.size(), onlineUsers());
    } else {
        emit logMessage(QStringLiteral("[断开] 未登录的连接已断开：%1").arg(session->peerAddress()));
    }

    session->deleteLater();
}
