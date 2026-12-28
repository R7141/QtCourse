#ifndef PLANCARE_PLANT_REPOSITORY_H
#define PLANCARE_PLANT_REPOSITORY_H

#include "../models/plantprofile.h"

#include <QObject>
#include <QVector>

namespace PlantCare {

class DatabaseManager;

// Persistence for plant profiles. All SQL is parameterized and validated
// through validatePlantProfile before any write.
class PlantRepository : public QObject
{
    Q_OBJECT
public:
    explicit PlantRepository(DatabaseManager *database, QObject *parent = nullptr);

    bool loadAll(QVector<PlantProfile> *plants, QString *error = nullptr);
    bool insert(PlantProfile *profile, QString *error = nullptr);
    bool update(PlantProfile *profile, QString *error = nullptr);
    bool remove(qint64 id, QString *error = nullptr);

private:
    DatabaseManager *m_database = nullptr;
};

} // namespace PlantCare

#endif // PLANCARE_PLANT_REPOSITORY_H
