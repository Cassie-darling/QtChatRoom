#ifndef PROTOCOL_H
#define PROTOCOL_H

#include <QByteArray>
#include <QJsonObject>
#include <QString>
#include <QStringList>

/**
 * 聊天室通信协议（common 模块，服务器与客户端共用）
 *
 * 传输方式：TCP 长连接，每个 JSON 对象序列化为单行文本，以 '\n' 结尾。
 * 之所以使用「一行一个 JSON」，是因为 QJsonDocument 会把消息体内的换行转义为 \n，
 * 因此按 '\n' 拆包不会破坏消息内容，服务器和客户端可以用同一套拆包逻辑。
 *
 * 客户端 -> 服务器：login / message / private / logout
 * 服务器 -> 客户端：login_ok / login_failed / newuser / user_left /
 *                   userlist / message / private / private_failed / system
 */
namespace Protocol {

constexpr quint16 DefaultPort = 8888;   // 默认监听/连接端口
constexpr int MaxLineBytes = 64 * 1024; // 单条消息上限，防止异常客户端撑爆内存

enum class Type {
    Unknown,
    // 客户端 -> 服务器
    Login,
    Logout,
    Message,
    Private,
    // 服务器 -> 客户端
    LoginOk,
    LoginFailed,
    NewUser,
    UserLeft,
    UserList,
    PrivateFailed,
    System
};

QString typeToString(Type type);
Type typeFromString(const QString &name);

/** 序列化为单行 JSON（以 '\n' 结尾） */
QByteArray encodeLine(const QJsonObject &object);

/** 从一行文本解析 JSON 对象，失败时通过 error 返回原因 */
bool decodeLine(const QByteArray &line, QJsonObject *object, QString *error = nullptr);

/** 便于日志输出的紧凑 JSON 文本 */
QString toCompactString(const QJsonObject &object);

// ---------------------------- 报文构造 ----------------------------
QJsonObject makeLogin(const QString &username);
QJsonObject makeLoginOk(const QString &username, const QStringList &userList);
QJsonObject makeLoginFailed(const QString &reason);

QJsonObject makeMessage(const QString &sender, const QString &text);
QJsonObject makePrivate(const QString &sender, const QString &target, const QString &text);
QJsonObject makePrivateFailed(const QString &target, const QString &reason);

QJsonObject makeNewUser(const QString &username);
QJsonObject makeUserLeft(const QString &username);
QJsonObject makeUserList(const QStringList &userList);
QJsonObject makeSystem(const QString &text);

QJsonObject makeLogout();

} // namespace Protocol

#endif // PROTOCOL_H
