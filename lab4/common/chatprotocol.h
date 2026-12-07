#ifndef CHATPROTOCOL_H
#define CHATPROTOCOL_H

#include <QByteArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QString>

namespace ChatProtocol {

inline constexpr quint16 ServerPort = 12345;

namespace Type {
inline const QString Login = QStringLiteral("login");
inline const QString LoginOk = QStringLiteral("login_ok");
inline const QString LoginFail = QStringLiteral("login_fail");
inline const QString Message = QStringLiteral("message");
inline const QString Private = QStringLiteral("private");
inline const QString UserList = QStringLiteral("userlist");
inline const QString System = QStringLiteral("system");
inline const QString Error = QStringLiteral("error");
}

inline QByteArray encode(const QJsonObject &object)
{
    return QJsonDocument(object).toJson(QJsonDocument::Compact) + '\n';
}

} // namespace ChatProtocol

#endif // CHATPROTOCOL_H
