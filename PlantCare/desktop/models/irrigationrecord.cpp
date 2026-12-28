#include "irrigationrecord.h"

#include "../mqtt/mqttmessage.h"

#include <QRegularExpression>
#include <QStringList>

namespace PlantCare {

QString validateIrrigationRecord(const IrrigationRecord &record)
{
    if (QDateTime::fromString(record.timestamp, QStringLiteral("yyyy-MM-dd HH:mm:ss"))
            .isValid() == false) {
        return QStringLiteral("灌溉记录的执行时间格式无效");
    }
    if (record.triggerType.trimmed().isEmpty()) {
        return QStringLiteral("灌溉记录的触发方式不能为空");
    }
    if (record.result.trimmed().isEmpty()) {
        return QStringLiteral("灌溉记录的执行结果不能为空");
    }
    if (record.source != QStringLiteral("simulation")
        && record.source != QStringLiteral("hardware")) {
        return QStringLiteral("灌溉记录的执行来源必须为 simulation 或 hardware");
    }
    if (record.hasDuration && record.durationSeconds <= 0) {
        return QStringLiteral("灌溉时长必须为正整数秒");
    }
    if (!record.deviceId.isEmpty() && !isValidDeviceId(record.deviceId)) {
        return QStringLiteral("灌溉记录的设备 ID 无效");
    }
    if (!record.commandId.isEmpty()) {
        static const QRegularExpression commandPattern(
            QStringLiteral("^[A-Za-z0-9][A-Za-z0-9_.:-]{0,63}$"));
        if (!commandPattern.match(record.commandId).hasMatch()) {
            return QStringLiteral("灌溉记录的命令 ID 格式无效");
        }
    }
    if (record.mode != QStringLiteral("manual")
        && record.mode != QStringLiteral("automatic")) {
        return QStringLiteral("灌溉记录的触发方式标识必须为 manual 或 automatic");
    }
    if (!record.ackResult.isEmpty()) {
        static const QStringList ackResults = QStringList()
            << QStringLiteral("success") << QStringLiteral("failed")
            << QStringLiteral("rejected") << QStringLiteral("timeout")
            << QStringLiteral("publish_failed") << QStringLiteral("cancelled");
        if (!ackResults.contains(record.ackResult)) {
            return QStringLiteral("灌溉记录的 ACK 结果标识无效");
        }
    }
    if (record.failureReason.size() > 300) {
        return QStringLiteral("灌溉记录的失败原因不能超过 300 个字符");
    }
    if (record.source == QStringLiteral("simulation")) {
        if (!record.triggerType.contains(QStringLiteral("模拟"))
            || !record.result.contains(QStringLiteral("模拟"))) {
            return QStringLiteral("模拟灌溉记录必须在触发方式和结果中明确标注“模拟”");
        }
    }
    return QString();
}

IrrigationRecord makeSimulatedIrrigationRecord(const QDateTime &time)
{
    IrrigationRecord record;
    record.timestamp = time.toString(QStringLiteral("yyyy-MM-dd HH:mm:ss"));
    record.triggerType = QStringLiteral("模拟执行（未下发命令）");
    record.hasDuration = false;
    record.result = QStringLiteral("已记录（仅模拟，不代表真实硬件执行）");
    record.source = QStringLiteral("simulation");
    record.mode = QStringLiteral("manual");
    record.remark = QStringLiteral("手动模拟记录；仅写入本地 SQLite，未向 MQTT 发布命令，未控制真实水泵");
    return record;
}

} // namespace PlantCare
