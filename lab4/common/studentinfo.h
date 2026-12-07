#ifndef STUDENTINFO_H
#define STUDENTINFO_H

#include <QString>

namespace StudentInfo {
inline const QString Name = QStringLiteral("郭碧洳");
inline const QString Id = QStringLiteral("2024414300104");
inline QString chatTitle()
{
    return QStringLiteral("%1的聊天室（%2）").arg(Name, Id);
}
}

#endif // STUDENTINFO_H
