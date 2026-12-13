#ifndef CLIENTSESSION_H
#define CLIENTSESSION_H

#include <QByteArray>
#include <QObject>
#include <QString>

class QTcpSocket;

/**
 * 一个客户端连接的封装。
 *
 * 线程归属：ClientSession 与它持有的 QTcpSocket 都生存在服务器主线程（GUI 线程）。
 * Qt 的 QTcpSocket 是非阻塞的，读写不会阻塞事件循环，因此把 socket 留在主线程
 * 可以避免“跨线程操作 socket”这一常见错误；真正耗时的 JSON 解析任务才交给线程池。
 */
class ClientSession : public QObject
{
    Q_OBJECT
public:
    explicit ClientSession(QTcpSocket *socket, QObject *parent = nullptr);

    QTcpSocket *socket() const { return m_socket; }
    QString userName() const { return m_userName; }
    void setUserName(const QString &name) { m_userName = name; }
    bool isLoggedIn() const { return !m_userName.isEmpty(); }

    /** 对端地址（ip:port），仅用于日志展示 */
    QString peerAddress() const;

    /** 直接写出数据；必须在主线程调用（socket 归属线程） */
    void sendLine(const QByteArray &line);

    /** 主动关闭连接（服务器停止时使用） */
    void closeSession();

signals:
    /** 收到完整的一行 JSON（已按 '\n' 拆包） */
    void lineReceived(ClientSession *session, const QByteArray &line);
    /** 连接断开（正常退出或异常断开都会触发，且只触发一次） */
    void disconnected(ClientSession *session);

private slots:
    void onReadyRead();
    void onSocketDisconnected();
    void onSocketError();

private:
    QTcpSocket *m_socket = nullptr;
    QByteArray m_buffer;
    QString m_userName;
    bool m_disconnectNotified = false;
};

#endif // CLIENTSESSION_H
