#include "appinfo.h"
#include "db/databasemanager.h"
#include "masterview.h"

#include <QApplication>
#include <QFile>
#include <QMessageBox>
#include <QTextStream>

int main(int argc, char *argv[])
{
#if QT_VERSION < QT_VERSION_CHECK(6, 0, 0)
    QApplication::setAttribute(Qt::AA_EnableHighDpiScaling);
    QApplication::setAttribute(Qt::AA_UseHighDpiPixmaps);
#endif

    QApplication a(argc, argv);
    QApplication::setOrganizationName(QStringLiteral("DGUT"));
    QApplication::setApplicationName(AppInfo::ApplicationName);
    QApplication::setApplicationVersion(AppInfo::Version);

    QFile styleFile(QStringLiteral(":/resources/app.qss"));
    if (styleFile.open(QIODevice::ReadOnly | QIODevice::Text)) {
        QTextStream stream(&styleFile);
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
        stream.setEncoding(QStringConverter::Utf8);
#else
        stream.setCodec("UTF-8");
#endif
        a.setStyleSheet(stream.readAll());
    }

    QString error;
    if (!DatabaseManager::instance().open(&error)) {
        QMessageBox::critical(nullptr,
                              QStringLiteral("数据库连接失败"),
                              error + QStringLiteral("\n\n数据库路径：\n%1")
                                          .arg(DatabaseManager::instance().databasePath()));
        return 1;
    }

    MasterView w;
    w.show();
    return QApplication::exec();
}
