#include "ui/mainwindow.h"
#include "ui/uiscale.h"
#include "mqtt/mqttmessage.h"
#include "services/autoirrigationpolicy.h"

#include <QApplication>
#include <QCommandLineOption>
#include <QGuiApplication>
#include <QCommandLineParser>
#include <QPixmap>
#include <QRegularExpression>
#include <QTimer>

int main(int argc, char *argv[])
{
    // Qt 5.15 high-DPI support must be configured before QApplication exists.
    QCoreApplication::setAttribute(Qt::AA_EnableHighDpiScaling);
    QCoreApplication::setAttribute(Qt::AA_UseHighDpiPixmaps);
    QGuiApplication::setHighDpiScaleFactorRoundingPolicy(
        Qt::HighDpiScaleFactorRoundingPolicy::PassThrough);

    QApplication app(argc, argv);
    QCoreApplication::setApplicationName(QStringLiteral("PlantCare"));
    QCoreApplication::setApplicationVersion(QStringLiteral("0.5.0"));
    QCoreApplication::setOrganizationName(QStringLiteral("PlantCare"));

    QCommandLineParser parser;
    parser.setApplicationDescription(
        QStringLiteral("PlantCare desktop application: monitoring, plant profiles, care thresholds, SQLite persistence and simulated MQTT irrigation control."));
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
    parser.addOption(QCommandLineOption(
        QStringList() << QStringLiteral("page"),
        QStringLiteral("Initial page: home, environment, irrigation, devices, plants or settings (default home)."),
        QStringLiteral("name"), QStringLiteral("home")));
    parser.addOption(QCommandLineOption(
        QStringList() << QStringLiteral("window-size"),
        QStringLiteral("Initial window size as WIDTHxHEIGHT (optional, for layout checks)."),
        QStringLiteral("size")));
    parser.addOption(QCommandLineOption(
        QStringList() << QStringLiteral("ui-scale"),
        QStringLiteral("UI density factor for fonts/spacing/controls, 0.75..2.5 (default 1.25)."),
        QStringLiteral("factor"), QStringLiteral("1.25")));
    parser.addOption(QCommandLineOption(
        QStringList() << QStringLiteral("database"),
        QStringLiteral("SQLite database file path (optional; defaults to the per-user AppDataLocation/plantcare.db)."),
        QStringLiteral("path")));
    parser.addOption(QCommandLineOption(
        QStringList() << QStringLiteral("auto-irrigation"),
        QStringLiteral("Enable automatic (soil-moisture) irrigation at startup: on or off (default off)."),
        QStringLiteral("state"), QStringLiteral("off")));
    parser.addOption(QCommandLineOption(
        QStringList() << QStringLiteral("auto-duration"),
        QStringLiteral("Automatic irrigation duration in seconds (default 5, clamped to auto-max-duration)."),
        QStringLiteral("seconds"), QStringLiteral("5")));
    parser.addOption(QCommandLineOption(
        QStringList() << QStringLiteral("auto-max-duration"),
        QStringLiteral("Maximum single automatic irrigation duration in seconds (default 30)."),
        QStringLiteral("seconds"), QStringLiteral("30")));
    parser.addOption(QCommandLineOption(
        QStringList() << QStringLiteral("auto-cooldown"),
        QStringLiteral("Automatic irrigation cooldown in seconds (default 10)."),
        QStringLiteral("seconds"), QStringLiteral("10")));
    parser.addOption(QCommandLineOption(
        QStringList() << QStringLiteral("auto-soil-max-age"),
        QStringLiteral("Maximum accepted soil_moisture age in seconds for automatic irrigation (default 15)."),
        QStringLiteral("seconds"), QStringLiteral("15")));
    parser.addOption(QCommandLineOption(
        QStringList() << QStringLiteral("irrigation-device"),
        QStringLiteral("Simulated device ID to select on the irrigation page (optional)."),
        QStringLiteral("deviceId")));
    parser.addOption(QCommandLineOption(
        QStringList() << QStringLiteral("irrigation-duration"),
        QStringLiteral("Manual irrigation duration in seconds for the irrigation page (1..3600)."),
        QStringLiteral("seconds")));
    parser.addOption(QCommandLineOption(
        QStringList() << QStringLiteral("irrigation-start-after-ms"),
        QStringLiteral("After N ms, request manual irrigation start via the normal page/control path (0 = off; for tests)."),
        QStringLiteral("ms"), QStringLiteral("0")));
    parser.addOption(QCommandLineOption(
        QStringList() << QStringLiteral("irrigation-stop-after-ms"),
        QStringLiteral("After N ms, request manual irrigation stop via the normal page/control path (0 = off; for tests)."),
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

    PlantCare::MainWindow::Page initialPage = PlantCare::MainWindow::Page::Home;
    const QString pageName = parser.value(QStringLiteral("page")).trimmed().toLower();
    if (pageName == QLatin1String("home")) {
        initialPage = PlantCare::MainWindow::Page::Home;
    } else if (pageName == QLatin1String("environment")) {
        initialPage = PlantCare::MainWindow::Page::Environment;
    } else if (pageName == QLatin1String("irrigation")) {
        initialPage = PlantCare::MainWindow::Page::Irrigation;
    } else if (pageName == QLatin1String("devices")) {
        initialPage = PlantCare::MainWindow::Page::Devices;
    } else if (pageName == QLatin1String("plants")) {
        initialPage = PlantCare::MainWindow::Page::Plants;
    } else if (pageName == QLatin1String("settings")) {
        initialPage = PlantCare::MainWindow::Page::Settings;
    } else {
        qCritical("Invalid --page value: expected home, environment, irrigation, devices, plants or settings");
        return 2;
    }

    QSize requestedSize;
    if (parser.isSet(QStringLiteral("window-size"))) {
        const QRegularExpression sizePattern(QStringLiteral("^(\\d+)x(\\d+)$"));
        const QRegularExpressionMatch match =
            sizePattern.match(parser.value(QStringLiteral("window-size")).trimmed());
        if (!match.hasMatch()) {
            qCritical("Invalid --window-size value: expected WIDTHxHEIGHT");
            return 2;
        }
        requestedSize = QSize(match.captured(1).toInt(), match.captured(2).toInt());
        if (requestedSize.width() <= 0 || requestedSize.height() <= 0) {
            qCritical("Invalid --window-size value: width and height must be positive");
            return 2;
        }
    }

    bool uiScaleOk = false;
    const double uiScale = parser.value(QStringLiteral("ui-scale")).toDouble(&uiScaleOk);
    if (!uiScaleOk || uiScale < PlantCare::UiScale::kMinFactor
        || uiScale > PlantCare::UiScale::kMaxFactor) {
        qCritical("Invalid --ui-scale value: must be between 0.75 and 2.5");
        return 2;
    }

    const QString autoState = parser.value(QStringLiteral("auto-irrigation")).trimmed().toLower();
    if (autoState != QLatin1String("on") && autoState != QLatin1String("off")) {
        qCritical("Invalid --auto-irrigation value: expected on or off");
        return 2;
    }
    bool autoDurationOk = false;
    const int autoDuration = parser.value(QStringLiteral("auto-duration")).toInt(&autoDurationOk);
    bool autoMaxOk = false;
    const int autoMaxDuration = parser.value(QStringLiteral("auto-max-duration")).toInt(&autoMaxOk);
    bool autoCooldownOk = false;
    const int autoCooldown = parser.value(QStringLiteral("auto-cooldown")).toInt(&autoCooldownOk);
    bool autoSoilAgeOk = false;
    const int autoSoilMaxAge = parser.value(QStringLiteral("auto-soil-max-age")).toInt(&autoSoilAgeOk);
    if (!autoDurationOk || autoDuration < 1 || autoDuration > 3600
        || !autoMaxOk || autoMaxDuration < 1 || autoMaxDuration > 3600
        || !autoCooldownOk || autoCooldown < 0 || autoCooldown > 86400
        || !autoSoilAgeOk || autoSoilMaxAge < 1 || autoSoilMaxAge > 86400) {
        qCritical("Invalid automatic irrigation option value (auto-duration/auto-max-duration 1..3600, auto-cooldown 0..86400, auto-soil-max-age 1..86400)");
        return 2;
    }
    const QString irrigationDevice = parser.value(QStringLiteral("irrigation-device")).trimmed();
    if (parser.isSet(QStringLiteral("irrigation-device"))
        && (irrigationDevice.isEmpty()
            || !PlantCare::isValidDeviceId(irrigationDevice))) {
        qCritical("Invalid --irrigation-device value: must be a valid device ID");
        return 2;
    }
    int irrigationDuration = 0;
    if (parser.isSet(QStringLiteral("irrigation-duration"))) {
        bool durationOk = false;
        irrigationDuration = parser.value(QStringLiteral("irrigation-duration")).toInt(&durationOk);
        if (!durationOk || irrigationDuration < 1 || irrigationDuration > 3600) {
            qCritical("Invalid --irrigation-duration value: must be 1..3600");
            return 2;
        }
    }
    bool startAfterOk = false;
    const int startAfterMs = parser.value(QStringLiteral("irrigation-start-after-ms")).toInt(&startAfterOk);
    bool stopAfterOk = false;
    const int stopAfterMs = parser.value(QStringLiteral("irrigation-stop-after-ms")).toInt(&stopAfterOk);
    if (!startAfterOk || startAfterMs < 0 || !stopAfterOk || stopAfterMs < 0) {
        qCritical("Invalid --irrigation-start-after-ms / --irrigation-stop-after-ms value: must be >= 0");
        return 2;
    }

    // --database is intended for tests/integration and explicit isolated runs;
    // without it the application uses QStandardPaths::AppDataLocation/plantcare.db.
    const QString databasePath = parser.isSet(QStringLiteral("database"))
        ? parser.value(QStringLiteral("database")).trimmed() : QString();
    if (parser.isSet(QStringLiteral("database")) && databasePath.isEmpty()) {
        qCritical("Invalid --database value: path must not be empty");
        return 2;
    }
    PlantCare::UiScale::setFactor(uiScale);
    PlantCare::MainWindow window(databasePath);
    window.setBrokerDefaults(parser.value(QStringLiteral("host")),
                             static_cast<quint16>(portValue),
                             parser.value(QStringLiteral("client-id")));
    window.setHeartbeatTimeoutSec(heartbeatTimeout);
    window.autoIrrigationPolicy()->setMaxDurationSec(autoMaxDuration);
    window.autoIrrigationPolicy()->setAutoDurationSec(autoDuration);
    window.autoIrrigationPolicy()->setCooldownSec(autoCooldown);
    window.autoIrrigationPolicy()->setSoilMaxAgeSec(autoSoilMaxAge);
    if (!irrigationDevice.isEmpty()) {
        window.setIrrigationDevice(irrigationDevice);
    }
    if (irrigationDuration > 0) {
        window.setIrrigationDurationSec(irrigationDuration);
    }
    if (autoState == QLatin1String("on")) {
        window.setAutoIrrigationEnabled(true);
    }
    window.showPage(initialPage);
    if (requestedSize.isValid()) {
        window.resize(requestedSize);
    }
    if (parser.isSet(QStringLiteral("log-file"))) {
        window.setLogFilePath(parser.value(QStringLiteral("log-file")));
    }
    if (requestedSize.isValid()) {
        window.show();
    } else {
        window.showMaximized();
    }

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
    if (startAfterMs > 0) {
        QTimer::singleShot(startAfterMs, &window, [&window]() {
            QString error;
            if (!window.startManualIrrigation(&error)) {
                qWarning("Scheduled manual irrigation start rejected: %s", qPrintable(error));
            }
        });
    }
    if (stopAfterMs > 0) {
        QTimer::singleShot(stopAfterMs, &window, [&window]() {
            QString error;
            if (!window.stopManualIrrigation(&error)) {
                qWarning("Scheduled manual irrigation stop rejected: %s", qPrintable(error));
            }
        });
    }

    const int quitAfterMs = parser.value(QStringLiteral("quit-after-ms")).toInt();
    if (quitAfterMs > 0) {
        QTimer::singleShot(quitAfterMs, &app, &QCoreApplication::quit);
    }

    return app.exec();
}
