#ifndef PLANCARE_IRRIGATION_RECORD_H
#define PLANCARE_IRRIGATION_RECORD_H

#include <QDateTime>
#include <QMetaType>
#include <QString>

namespace PlantCare {

// Archived irrigation operation.
//
// v1 rows (SQLite schema v1 / early SQLite stage) only filled timestamp,
// triggerType, duration, result, source and remark; deviceId, commandId,
// mode, ackResult and failureReason default to empty/"manual" and remain
// valid so existing databases migrate in place without deleting data.
//
// Control-loop rows (schema v2) add:
//   deviceId      simulated device that executed the command
//   commandId     MQTT command_id correlated with the ACK (start or stop)
//   mode          "manual" or "automatic"
//   ackResult     "", "success", "failed", "rejected", "timeout",
//                 "publish_failed" or "cancelled"
//   failureReason failure / timeout / rejection detail (empty on success)
// record.result is the human-readable Chinese command result; for simulation
// records it always contains "模拟" and never claims a real pump action.
struct IrrigationRecord
{
    qint64 id = -1;
    QString timestamp;      // local execution time: yyyy-MM-dd HH:mm:ss
    QString triggerType;    // e.g. "手动灌溉（模拟设备）"
    bool hasDuration = false;
    int durationSeconds = 0;
    QString result;         // e.g. "执行成功（仅模拟，不代表真实硬件执行）"
    QString source;         // "simulation" (or legacy "hardware")
    QString remark;

    QString deviceId;       // empty for legacy v1 rows
    QString commandId;      // empty for legacy v1 rows
    QString mode = QStringLiteral("manual"); // manual / automatic
    QString ackResult;      // empty for legacy v1 rows
    QString failureReason;
};

// Returns an empty string when valid, otherwise a Chinese error message.
QString validateIrrigationRecord(const IrrigationRecord &record);

// Legacy local-only simulation record (kept for existing DB tests/migration
// compatibility). The MQTT control loop uses IrrigationControlService records.
IrrigationRecord makeSimulatedIrrigationRecord(const QDateTime &time);

} // namespace PlantCare

Q_DECLARE_METATYPE(PlantCare::IrrigationRecord)

#endif // PLANCARE_IRRIGATION_RECORD_H
