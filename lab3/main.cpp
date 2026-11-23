#include "appinfo.h"
#include "masterview.h"

#include <QApplication>
#include <QFile>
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

    MasterView w;
    w.show();
    return QApplication::exec();
}
