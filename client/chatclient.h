#ifndef CHATCLIENT_H
#define CHATCLIENT_H

#include <QByteArray>
#include <QJsonObject>
#include <QObject>
#include <QStringList>
#include <QTimer>

class QTcpSocket;

/**
 * 客户端网络对象（工作对象方式：QObject + moveToThread）。
 *
 * 该对象由 ClientWindow 创建后 moveToThread 到一个独立的 QThread，
 * 因此 m_socket 的创建、读写、错误处理全部发生在工作线程内，
 * 界面线程只通过信号（自动排队连接）接收结果，网络异常不会卡住界面。
 */
class ChatClient : public QObject
{
    Q_OBJECT
public:
    explicit ChatClient(QObject *parent = nullptr);
    ~ChatClient() override;

    bool isLoggedIn() const { return m_loggedIn; }

public slots:
    /** 连接服务器并发送登录报文；必须在工作线程执行 */
    void connectToServer(const QString &host, quint16 port, const QString &nickName);
    void sendChatMessage(const QString &text);
    void sendPrivateMessage(const QString &target, const QString &text);
    void disconnectFromServer();

signals:
    void loginSucceeded(const QStringList &users);
    void loginRejected(const QString &reason);
    void connectionFailed(const QString &reason);
    void chatClosed(const QString &reason);
    void messageReceived(const QJsonObject &object);

private slots:
    void onSocketConnected();
    void onReadyRead();
    void onSocketError();
    void onSocketDisconnected();
    void onConnectTimeout();

private:
    void sendObject(const QJsonObject &object);
    void handleLine(const QByteArray &line);
    void cleanupSocket(bool notify);

    QTcpSocket *m_socket = nullptr;
    QByteArray m_buffer;
    QTimer m_connectTimer;
    QString m_nickName;
    bool m_loggedIn = false;
    bool m_intentionalClose = false;
};

#endif // CHATCLIENT_H
