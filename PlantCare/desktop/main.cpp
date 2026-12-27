#include "ui/mainwindow.h"

#include <QApplication>
#include <QCommandLineOption>
#include <QCommandLineParser>
#include <QPixmap>
#include <QTimer>

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);
    QCoreApplication::setApplicationName(QStringLiteral("PlantCare"));
    QCoreApplication::setApplicationVersion(QStringLiteral("0.1.0-P1"));
    QCoreApplication::setOrganizationName(QStringLiteral("PlantCare"));

    QCommandLineParser parser;
    parser.setApplicationDescription(
        QStringLiteral("PlantCare P1 desktop shell: Qt MQTT connection, protocol parsing and basic device status."));
    parser.addHelpOption();
    parser.addVersionOption();
    parser.addOption(QCommandLineOption(
        QStringList() << QStringLiteral("host"),
        QStringLiteral("MQTT broker host (default 127.0.0.1)."),
        QStringLiteral("host"), QStringLiteral("127.0.0.1")));
    parser.addOption(QCommandLineOption(
        QStringList() << QStringLiteral("port"),
        QStringLiteral("MQTT broker port (default 1883)."),
        QStringLiteral("port"), QStringLiteral("1883")));
    parser.addOption(QCommandLineOption(
        QStringList() << QStringLiteral("client-id"),
        QStringLiteral("MQTT client ID (default plantcare-desktop-<pid>)."),
        QStringLiteral("clientId"),
        QStringLiteral("plantcare-desktop-%1").arg(QCoreApplication::applicationPid())));
    parser.addOption(QCommandLineOption(
        QStringList() << QStringLiteral("autoconnect"),
        QStringLiteral("Connect to the broker automatically after startup.")));
    parser.addOption(QCommandLineOption(
        QStringList() << QStringLiteral("heartbeat-timeout"),
        QStringLiteral("Device heartbeat timeout in seconds (default 30)."),
        QStringLiteral("seconds"), QStringLiteral("30")));
    parser.addOption(QCommandLineOption(
        QStringList() << QStringLiteral("log-file"),
        QStringLiteral("Write the UI log to this UTF-8 file (optional, truncates)."),
        QStringLiteral("path")));
    parser.addOption(QCommandLineOption(
        QStringList() << QStringLiteral("screenshot"),
        QStringLiteral("Save a screenshot of the window to this PNG path (optional, for tests)."),
        QStringLiteral("path")));
    parser.addOption(QCommandLineOption(
        QStringList() << QStringLiteral("screenshot-delay-ms"),
        QStringLiteral("Delay before taking --screenshot (default 6000 ms)."),
        QStringLiteral("ms"), QStringLiteral("6000")));
    parser.addOption(QCommandLineOption(
        QStringList() << QStringLiteral("quit-after-ms"),
        QStringLiteral("Quit automatically after this many milliseconds (0 = never)."),
        QStringLiteral("ms"), QStringLiteral("0")));
    parser.process(app);

    bool portOk = false;
    const uint portValue = parser.value(QStringLiteral("port")).toUInt(&portOk);
    if (!portOk || portValue == 0 || portValue > 65535) {
        qCritical("Invalid --port value: must be 1..65535");
        return 2;
    }
    bool timeoutOk = false;
    const int heartbeatTimeout = parser.value(QStringLiteral("heartbeat-timeout")).toInt(&timeoutOk);
    if (!timeoutOk || heartbeatTimeout <= 0) {
        qCritical("Invalid --heartbeat-timeout value: must be a positive integer");
        return 2;
    }

    PlantCare::MainWindow window;
    window.setBrokerDefaults(parser.value(QStringLiteral("host")),
                             static_cast<quint16>(portValue),
                             parser.value(QStringLiteral("client-id")));
    window.setHeartbeatTimeoutSec(heartbeatTimeout);
    if (parser.isSet(QStringLiteral("log-file"))) {
        window.setLogFilePath(parser.value(QStringLiteral("log-file")));
    }
    window.show();

    if (parser.isSet(QStringLiteral("screenshot"))) {
        const QString screenshotPath = parser.value(QStringLiteral("screenshot"));
        const int delayMs = qMax(0, parser.value(QStringLiteral("screenshot-delay-ms")).toInt());
        QTimer::singleShot(delayMs, &window, [&window, screenshotPath]() {
            const QPixmap pixmap = window.grab();
            if (pixmap.isNull() || !pixmap.save(screenshotPath)) {
                qWarning("Failed to save screenshot to %s", qPrintable(screenshotPath));
            }
        });
    }

    if (parser.isSet(QStringLiteral("autoconnect"))) {
        QTimer::singleShot(0, &window, [&window]() { window.autoConnect(); });
    }

    const int quitAfterMs = parser.value(QStringLiteral("quit-after-ms")).toInt();
    if (quitAfterMs > 0) {
        QTimer::singleShot(quitAfterMs, &app, &QCoreApplication::quit);
    }

    return app.exec();
}
