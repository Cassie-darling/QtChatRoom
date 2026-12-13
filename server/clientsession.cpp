#include "clientsession.h"

#include "protocol.h"

#include <QAbstractSocket>
#include <QTcpSocket>

ClientSession::ClientSession(QTcpSocket *socket, QObject *parent)
    : QObject(parent)
    , m_socket(socket)
{
    m_socket->setParent(this);
    connect(m_socket, &QTcpSocket::readyRead, this, &ClientSession::onReadyRead);
    connect(m_socket, &QTcpSocket::disconnected, this, &ClientSession::onSocketDisconnected);
    // Qt 5.15+ / Qt 6 的写法（旧版为 error(QAbstractSocket::SocketError)）
    connect(m_socket, &QAbstractSocket::errorOccurred, this, &ClientSession::onSocketError);
}

QString ClientSession::peerAddress() const
{
    if (!m_socket)
        return QStringLiteral("unknown");
    return QStringLiteral("%1:%2")
        .arg(m_socket->peerAddress().toString())
        .arg(m_socket->peerPort());
}

void ClientSession::sendLine(const QByteArray &line)
{
    if (!m_socket || m_socket->state() != QAbstractSocket::ConnectedState)
        return;
    m_socket->write(line);
    m_socket->flush();
}

void ClientSession::closeSession()
{
    if (!m_socket)
        return;
    // disconnectFromHost 会先把写缓冲中的数据发送完再关闭（优雅关闭）
    m_socket->disconnectFromHost();
}

void ClientSession::onReadyRead()
{
    if (!m_socket)
        return;

    m_buffer.append(m_socket->readAll());

    // 防御：单个连接缓冲超过上限说明对端在发送垃圾数据，直接断开，避免服务器内存被撑爆
    if (m_buffer.size() > Protocol::MaxLineBytes * 8) {
        m_buffer.clear();
        m_socket->abort();
        return;
    }

    int index = -1;
    while ((index = m_buffer.indexOf('\n')) >= 0) {
        const QByteArray line = m_buffer.left(index);
        m_buffer.remove(0, index + 1);
        if (line.trimmed().isEmpty())
            continue;
        if (line.size() > Protocol::MaxLineBytes) {
            m_socket->abort();
            return;
        }
        emit lineReceived(this, line);
    }
}

void ClientSession::onSocketDisconnected()
{
    if (m_disconnectNotified)
        return;
    m_disconnectNotified = true;
    emit disconnected(this);
}

void ClientSession::onSocketError()
{
    // 异常断开（对端进程被杀、网线拔出等）同样走 disconnected 流程。
    // 这里只做通知，不直接 delete：删除动作统一在 ChatServer 中通过 deleteLater 完成，
    // 保证不会在 socket 自己的信号栈里析构自己。
    if (m_socket && m_socket->state() == QAbstractSocket::UnconnectedState) {
        if (m_disconnectNotified)
            return;
        m_disconnectNotified = true;
        emit disconnected(this);
    }
}
