#ifndef PLANCARE_ALARM_REPOSITORY_H
#define PLANCARE_ALARM_REPOSITORY_H

#include "../models/alarmrecord.h"

#include <QObject>
#include <QVector>

namespace PlantCare {

class DatabaseManager;

// Persistence for alarm_records (schema v3): water shortage trigger/recovery
// records and external MQTT alarm messages. Alarm history is never deleted
// automatically by this repository.
class AlarmRepository : public QObject
{
    Q_OBJECT
public:
    explicit AlarmRepository(DatabaseManager *database, QObject *parent = nullptr);

    bool insert(AlarmRecord *record, QString *error = nullptr);
    // Newest first (timestamp DESC, id DESC), bounded 1..1000.
    bool loadRecent(int limit, QVector<AlarmRecord> *records, QString *error = nullptr);

private:
    DatabaseManager *m_database = nullptr;
};

} // namespace PlantCare

#endif // PLANCARE_ALARM_REPOSITORY_H
