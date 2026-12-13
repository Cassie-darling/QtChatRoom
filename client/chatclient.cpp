#include "chatclient.h"

#include "protocol.h"

#include <QAbstractSocket>
#include <QJsonArray>
#include <QTcpSocket>

namespace {

/** 把 Qt 的英文错误信息转换成更容易理解的中文提示 */
QString friendlySocketError(QAbstractSocket::SocketError error, const QString &fallback)
{
    switch (error) {
    case QAbstractSocket::ConnectionRefusedError:
        return QStringLiteral("目标主机拒绝连接（服务器未启动或端口不正确）");
    case QAbstractSocket::RemoteHostClosedError:
        return QStringLiteral("服务器已关闭连接");
    case QAbstractSocket::HostNotFoundError:
        return QStringLiteral("找不到服务器地址，请检查 IP 是否正确");
    case QAbstractSocket::SocketTimeoutError:
        return QStringLiteral("连接超时");
    case QAbstractSocket::NetworkError:
        return QStringLiteral("网络不可用，请检查网络连接");
    default:
        return fallback;
    }
}

} // namespace

ChatClient::ChatClient(QObject *parent)
    : QObject(parent)
{
    m_connectTimer.setSingleShot(true);
    m_connectTimer.setInterval(6000);
    connect(&m_connectTimer, &QTimer::timeout, this, &ChatClient::onConnectTimeout);
}

ChatClient::~ChatClient()
{
    cleanupSocket(false);
}

void ChatClient::connectToServer(const QString &host, quint16 port, const QString &nickName)
{
    cleanupSocket(false);

    m_nickName = nickName;
    m_loggedIn = false;
    m_intentionalClose = false;
    m_buffer.clear();

    m_socket = new QTcpSocket(this);
    connect(m_socket, &QTcpSocket::connected, this, &ChatClient::onSocketConnected);
    connect(m_socket, &QTcpSocket::readyRead, this, &ChatClient::onReadyRead);
    connect(m_socket, &QTcpSocket::disconnected, this, &ChatClient::onSocketDisconnected);
    connect(m_socket, &QAbstractSocket::errorOccurred, this, &ChatClient::onSocketError);

    m_connectTimer.start();
    m_socket->connectToHost(host, port);
}

void ChatClient::sendChatMessage(const QString &text)
{
    if (!m_loggedIn || text.trimmed().isEmpty())
        return;
    sendObject(Protocol::makeMessage(m_nickName, text.trimmed()));
}

void ChatClient::sendPrivateMessage(const QString &target, const QString &text)
{
    if (!m_loggedIn || target.isEmpty() || text.trimmed().isEmpty())
        return;
    sendObject(Protocol::makePrivate(m_nickName, target, text.trimmed()));
}

void ChatClient::disconnectFromServer()
{
    m_intentionalClose = true;
    if (m_socket) {
        if (m_socket->state() == QAbstractSocket::ConnectedState) {
            sendObject(Protocol::makeLogout());
            m_socket->disconnectFromHost();
        } else {
            m_socket->abort();
        }
    }
}

void ChatClient::sendObject(const QJsonObject &object)
{
    if (!m_socket || m_socket->state() != QAbstractSocket::ConnectedState)
        return;
    m_socket->write(Protocol::encodeLine(object));
    m_socket->flush();
}

void ChatClient::onSocketConnected()
{
    m_connectTimer.stop();
    // 连接成功后立即发送登录报文（服务工作线程内完成）
    sendObject(Protocol::makeLogin(m_nickName));
}

void ChatClient::onReadyRead()
{
    if (!m_socket)
        return;

    m_buffer.append(m_socket->readAll());
    if (m_buffer.size() > Protocol::MaxLineBytes * 8) {
        m_buffer.clear();
        m_socket->abort();
        return;
    }

    int index = -1;
    while ((index = m_buffer.indexOf('\n')) >= 0) {
        const QByteArray line = m_buffer.left(index);
        m_buffer.remove(0, index + 1);
        if (!line.trimmed().isEmpty())
            handleLine(line);
    }
}

void ChatClient::handleLine(const QByteArray &line)
{
    QJsonObject object;
    if (!Protocol::decodeLine(line, &object))
        return;

    const Protocol::Type type =
        Protocol::typeFromString(object.value(QStringLiteral("type")).toString());

    switch (type) {
    case Protocol::Type::LoginOk: {
        m_loggedIn = true;
        QStringList users;
        const QJsonArray array = object.value(QStringLiteral("userlist")).toArray();
        for (const QJsonValue &value : array)
            users << value.toString();
        emit loginSucceeded(users);
        break;
    }
    case Protocol::Type::LoginFailed: {
        const QString reason = object.value(QStringLiteral("reason")).toString();
        m_intentionalClose = true;
        if (m_socket)
            m_socket->disconnectFromHost();
        emit loginRejected(reason.isEmpty() ? QStringLiteral("登录被服务器拒绝") : reason);
        break;
    }
    default:
        emit messageReceived(object);
        break;
    }
}

void ChatClient::onSocketError()
{
    if (!m_socket)
        return;

    const QString reason = friendlySocketError(m_socket->error(), m_socket->errorString());
    m_connectTimer.stop();

    if (!m_loggedIn) {
        cleanupSocket(false);   // 先断开信号再 abort，避免重复通知
        emit connectionFailed(reason);
    } else {
        cleanupSocket(false);
        emit chatClosed(reason);
    }
}

void ChatClient::onSocketDisconnected()
{
    if (m_intentionalClose) {
        cleanupSocket(false);
        return;
    }
    if (m_loggedIn) {
        m_loggedIn = false;
        emit chatClosed(QStringLiteral("与服务器的连接已断开"));
    } else {
        emit connectionFailed(QStringLiteral("无法连接到服务器"));
    }
    cleanupSocket(false);
}

void ChatClient::onConnectTimeout()
{
    if (m_loggedIn || !m_socket)
        return;
    if (m_socket->state() == QAbstractSocket::ConnectedState)
        return;

    cleanupSocket(false);
    emit connectionFailed(QStringLiteral("连接服务器超时（6 秒）"));
}

void ChatClient::cleanupSocket(bool notify)
{
    m_connectTimer.stop();
    if (!m_socket)
        return;

    // 先解除信号连接，abort() 就不会再触发 onSocketError/onSocketDisconnected
    m_socket->disconnect(this);
    m_socket->abort();
    m_socket->deleteLater();
    m_socket = nullptr;
    m_loggedIn = false;

    if (notify)
        emit chatClosed(QStringLiteral("连接已关闭"));
}
