#include "protocol.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonParseError>

namespace Protocol {

QString typeToString(Type type)
{
    switch (type) {
    case Type::Login:         return QStringLiteral("login");
    case Type::Logout:        return QStringLiteral("logout");
    case Type::Message:       return QStringLiteral("message");
    case Type::Private:       return QStringLiteral("private");
    case Type::LoginOk:       return QStringLiteral("login_ok");
    case Type::LoginFailed:   return QStringLiteral("login_failed");
    case Type::NewUser:       return QStringLiteral("newuser");
    case Type::UserLeft:      return QStringLiteral("user_left");
    case Type::UserList:      return QStringLiteral("userlist");
    case Type::PrivateFailed: return QStringLiteral("private_failed");
    case Type::System:        return QStringLiteral("system");
    case Type::Unknown:       break;
    }
    return QStringLiteral("unknown");
}

Type typeFromString(const QString &name)
{
    if (name == QLatin1String("login"))          return Type::Login;
    if (name == QLatin1String("logout"))         return Type::Logout;
    if (name == QLatin1String("message"))        return Type::Message;
    if (name == QLatin1String("private"))        return Type::Private;
    if (name == QLatin1String("login_ok"))       return Type::LoginOk;
    if (name == QLatin1String("login_failed"))   return Type::LoginFailed;
    if (name == QLatin1String("newuser"))        return Type::NewUser;
    if (name == QLatin1String("user_left"))      return Type::UserLeft;
    if (name == QLatin1String("userlist"))       return Type::UserList;
    if (name == QLatin1String("private_failed")) return Type::PrivateFailed;
    if (name == QLatin1String("system"))         return Type::System;
    return Type::Unknown;
}

QByteArray encodeLine(const QJsonObject &object)
{
    QByteArray data = QJsonDocument(object).toJson(QJsonDocument::Compact);
    data.append('\n');
    return data;
}

bool decodeLine(const QByteArray &line, QJsonObject *object, QString *error)
{
    const QByteArray payload = line.trimmed();
    if (payload.isEmpty()) {
        if (error)
            *error = QStringLiteral("空数据行");
        return false;
    }

    QJsonParseError parseError{};
    const QJsonDocument doc = QJsonDocument::fromJson(payload, &parseError);
    if (parseError.error != QJsonParseError::NoError) {
        if (error)
            *error = QStringLiteral("JSON 语法错误：%1").arg(parseError.errorString());
        return false;
    }
    if (!doc.isObject()) {
        if (error)
            *error = QStringLiteral("JSON 顶层不是对象");
        return false;
    }

    if (object)
        *object = doc.object();
    return true;
}

QString toCompactString(const QJsonObject &object)
{
    return QString::fromUtf8(QJsonDocument(object).toJson(QJsonDocument::Compact));
}

// ---------------------------- 报文构造 ----------------------------

QJsonObject makeLogin(const QString &username)
{
    return QJsonObject{{QStringLiteral("type"), typeToString(Type::Login)},
                       {QStringLiteral("username"), username}};
}

QJsonObject makeLoginOk(const QString &username, const QStringList &userList)
{
    QJsonArray users;
    for (const QString &name : userList)
        users.append(name);
    return QJsonObject{{QStringLiteral("type"), typeToString(Type::LoginOk)},
                       {QStringLiteral("username"), username},
                       {QStringLiteral("userlist"), users}};
}

QJsonObject makeLoginFailed(const QString &reason)
{
    return QJsonObject{{QStringLiteral("type"), typeToString(Type::LoginFailed)},
                       {QStringLiteral("reason"), reason}};
}

QJsonObject makeMessage(const QString &sender, const QString &text)
{
    return QJsonObject{{QStringLiteral("type"), typeToString(Type::Message)},
                       {QStringLiteral("sender"), sender},
                       {QStringLiteral("text"), text}};
}

QJsonObject makePrivate(const QString &sender, const QString &target, const QString &text)
{
    return QJsonObject{{QStringLiteral("type"), typeToString(Type::Private)},
                       {QStringLiteral("sender"), sender},
                       {QStringLiteral("target"), target},
                       {QStringLiteral("text"), text}};
}

QJsonObject makePrivateFailed(const QString &target, const QString &reason)
{
    return QJsonObject{{QStringLiteral("type"), typeToString(Type::PrivateFailed)},
                       {QStringLiteral("target"), target},
                       {QStringLiteral("reason"), reason}};
}

QJsonObject makeNewUser(const QString &username)
{
    return QJsonObject{{QStringLiteral("type"), typeToString(Type::NewUser)},
                       {QStringLiteral("username"), username}};
}

QJsonObject makeUserLeft(const QString &username)
{
    return QJsonObject{{QStringLiteral("type"), typeToString(Type::UserLeft)},
                       {QStringLiteral("username"), username}};
}

QJsonObject makeUserList(const QStringList &userList)
{
    QJsonArray users;
    for (const QString &name : userList)
        users.append(name);
    return QJsonObject{{QStringLiteral("type"), typeToString(Type::UserList)},
                       {QStringLiteral("userlist"), users}};
}

QJsonObject makeSystem(const QString &text)
{
    return QJsonObject{{QStringLiteral("type"), typeToString(Type::System)},
                       {QStringLiteral("text"), text}};
}

QJsonObject makeLogout()
{
    return QJsonObject{{QStringLiteral("type"), typeToString(Type::Logout)}};
}

} // namespace Protocol
