#ifndef APPINFO_H
#define APPINFO_H

#include <QString>

// 报告要求：界面中需要显示开发者学号与姓名。
// 请把下面两行替换成你自己的真实信息。
namespace AppInfo {
inline const QString ApplicationName = QStringLiteral("医院诊疗系统");
inline const QString ApplicationTitle = QStringLiteral("医院诊疗系统 - 患者信息管理");
inline const QString Version = QStringLiteral("1.0");
inline const QString StudentId = QStringLiteral("2023000000");
inline const QString StudentName = QStringLiteral("张三");
inline const QString StudentInfo = QStringLiteral("学号：%1    姓名：%2").arg(StudentId, StudentName);
}

#endif // APPINFO_H
