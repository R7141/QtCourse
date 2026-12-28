#ifndef PLANCARE_IRRIGATION_REPOSITORY_H
#define PLANCARE_IRRIGATION_REPOSITORY_H

#include "../models/irrigationrecord.h"

#include <QObject>
#include <QVector>

namespace PlantCare {

class DatabaseManager;

// Persistence for irrigation records. Only simulated local records are
// exposed by this stage; no method publishes MQTT commands.
class IrrigationRepository : public QObject
{
    Q_OBJECT
public:
    explicit IrrigationRepository(DatabaseManager *database, QObject *parent = nullptr);

    bool insert(IrrigationRecord *record, QString *error = nullptr);
    bool loadRecent(int limit, QVector<IrrigationRecord> *records, QString *error = nullptr);

private:
    DatabaseManager *m_database = nullptr;
};

} // namespace PlantCare

#endif // PLANCARE_IRRIGATION_REPOSITORY_H
