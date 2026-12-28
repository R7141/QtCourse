#ifndef PLANCARE_THRESHOLD_REPOSITORY_H
#define PLANCARE_THRESHOLD_REPOSITORY_H

#include "../models/thresholdconfig.h"

#include <QObject>

namespace PlantCare {

class DatabaseManager;

// Persistence for the single care-threshold configuration row (id = 1).
class ThresholdRepository : public QObject
{
    Q_OBJECT
public:
    explicit ThresholdRepository(DatabaseManager *database, QObject *parent = nullptr);

    bool load(CareThresholds *thresholds, bool *found = nullptr, QString *error = nullptr);
    bool loadOrInitializeDefaults(const CareThresholds &defaults, CareThresholds *thresholds,
                                  bool *initializedDefaults = nullptr, QString *error = nullptr);
    bool save(const CareThresholds &thresholds, QString *error = nullptr);

private:
    DatabaseManager *m_database = nullptr;
};

} // namespace PlantCare

#endif // PLANCARE_THRESHOLD_REPOSITORY_H
