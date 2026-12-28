#ifndef PLANCARE_TELEMETRY_REPOSITORY_H
#define PLANCARE_TELEMETRY_REPOSITORY_H

#include "../models/telemetryrecord.h"

#include <QObject>
#include <QStringList>
#include <QVector>

class QSqlQuery;

namespace PlantCare {

class DatabaseManager;

enum class TelemetrySourceFilter {
    All = 0,
    Hardware,
    Simulation
};

struct TelemetryQuery
{
    QString deviceId; // empty means all devices
    TelemetrySourceFilter sourceFilter = TelemetrySourceFilter::All;
    bool hasStartTimestamp = false;
    qint64 startTimestamp = 0; // inclusive, Unix seconds
    bool hasEndTimestamp = false;
    qint64 endTimestamp = 0;   // inclusive, Unix seconds
    bool ascending = false;    // false: newest first
    int limit = 200;           // bounded page size, 1..1000
    int offset = 0;
};

struct TelemetryQueryResult
{
    bool ok = false;
    QVector<TelemetryRecord> records;
    int totalCount = 0;
    QString error;
};

// Persistence and bounded history queries for valid telemetry messages.
class TelemetryRepository : public QObject
{
    Q_OBJECT
public:
    explicit TelemetryRepository(DatabaseManager *database, QObject *parent = nullptr);

    bool insert(const TelemetryRecord &record, qint64 *insertedId = nullptr,
                QString *error = nullptr);
    // Validates every record first, then writes the whole batch in one
    // transaction so a failure never leaves a partially written batch.
    bool insertBatch(const QVector<TelemetryRecord> &records, QString *error = nullptr);

    TelemetryQueryResult query(const TelemetryQuery &request) const;
    // Distinct device IDs present in archived telemetry, sorted ascending.
    bool distinctDeviceIds(QStringList *deviceIds, QString *error = nullptr) const;

private:
    void bindRecord(QSqlQuery &query, const TelemetryRecord &record,
                    const QString &receivedAt) const;
    TelemetryRecord readRecord(const QSqlQuery &query) const;

    DatabaseManager *m_database = nullptr;
};

} // namespace PlantCare

#endif // PLANCARE_TELEMETRY_REPOSITORY_H
