#ifndef APPINFO_H
#define APPINFO_H

#include <QString>


namespace AppInfo {
inline const QString ApplicationName = QStringLiteral("医院诊疗系统");
inline const QString ApplicationTitle = QStringLiteral("医院诊疗系统 - 患者信息管理");
inline const QString Version = QStringLiteral("1.0");
inline const QString StudentId = QStringLiteral("2024414300104");
inline const QString StudentName = QStringLiteral("郭碧洳");
inline const QString StudentInfo = QStringLiteral("学号：%1    姓名：%2").arg(StudentId, StudentName);
}

#endif // APPINFO_H
