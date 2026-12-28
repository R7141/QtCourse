#include "alarmrecord.h"

#include "../mqtt/mqttmessage.h"

#include <QDateTime>
#include <QStringList>

#include <cmath>

namespace PlantCare {

QString validateAlarmRecord(const AlarmRecord &record)
{
    if (!QDateTime::fromString(record.timestamp, QStringLiteral("yyyy-MM-dd HH:mm:ss")).isValid()) {
        return QStringLiteral("告警记录的时间格式无效");
    }
    if (!isValidDeviceId(record.deviceId)) {
        return QStringLiteral("告警记录的设备 ID 无效");
    }
    static const QStringList alarmTypes = QStringList()
        << QStringLiteral("water_shortage") << QStringLiteral("mqtt_alarm");
    if (!alarmTypes.contains(record.alarmType)) {
        return QStringLiteral("告警记录的类型必须为 water_shortage 或 mqtt_alarm");
    }
    static const QStringList events = QStringList()
        << QStringLiteral("triggered") << QStringLiteral("recovered");
    if (!events.contains(record.event)) {
        return QStringLiteral("告警记录的事件必须为 triggered 或 recovered");
    }
    static const QStringList levels = QStringList()
        << QStringLiteral("info") << QStringLiteral("warning") << QStringLiteral("critical");
    if (!levels.contains(record.level)) {
        return QStringLiteral("告警记录的级别必须为 info、warning 或 critical");
    }
    if (record.source != QStringLiteral("simulation")
        && record.source != QStringLiteral("hardware")) {
        return QStringLiteral("告警记录的数据来源必须为 simulation 或 hardware");
    }
    if (!record.hasSoilMoisture) {
        if (record.soilMoisture != 0.0) {
            return QStringLiteral("告警记录缺少土壤湿度存在标志");
        }
    } else if (!std::isfinite(record.soilMoisture) || record.soilMoisture < 0.0
               || record.soilMoisture > 100.0) {
        return QStringLiteral("告警记录的土壤湿度必须为 0~100 的有限数值");
    }
    if (!record.hasThreshold) {
        if (record.threshold != 0.0) {
            return QStringLiteral("告警记录缺少阈值存在标志");
        }
    } else if (!std::isfinite(record.threshold) || record.threshold < 0.0
               || record.threshold > 100.0) {
        return QStringLiteral("告警记录的阈值必须为 0~100 的有限数值");
    }
    if (record.message.trimmed().isEmpty()) {
        return QStringLiteral("告警内容不能为空");
    }
    if (record.message.size() > 500) {
        return QStringLiteral("告警内容不能超过 500 个字符");
    }
    if (record.createdAt.trimmed().isEmpty()) {
        return QStringLiteral("告警记录的创建时间不能为空");
    }
    if (record.alarmType == QLatin1String("mqtt_alarm")) {
        if (record.event != QLatin1String("triggered")) {
            return QStringLiteral("外部 MQTT 告警的事件只能为 triggered");
        }
    } else {
        if (!record.hasSoilMoisture || !record.hasThreshold) {
            return QStringLiteral("缺水告警记录必须包含土壤湿度与阈值");
        }
        if (record.source != QStringLiteral("simulation")) {
            return QStringLiteral("缺水告警仅允许来自 simulation 土壤湿度");
        }
        if (!record.message.contains(QStringLiteral("模拟"))) {
            return QStringLiteral("缺水告警记录必须明确标注“模拟”");
        }
    }
    return QString();
}

} // namespace PlantCare
