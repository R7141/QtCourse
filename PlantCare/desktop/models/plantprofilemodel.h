#ifndef PLANCARE_PLANT_PROFILE_MODEL_H
#define PLANCARE_PLANT_PROFILE_MODEL_H

#include "plantprofile.h"

#include <QAbstractTableModel>
#include <QVector>

namespace PlantCare {

class PlantRepository;

// Table model for plant archives. Add/update/remove enforce validation here
// so dialogs and pages do not duplicate business rules. When a PlantRepository
// is attached, every mutation is persisted first and only then applied to the
// model, so a database failure leaves both UI and database unchanged.
class PlantProfileModel : public QAbstractTableModel
{
    Q_OBJECT
public:
    enum Column {
        NameColumn = 0,
        TypeColumn,
        TempRangeColumn,
        AirHumidityRangeColumn,
        SoilMoistureRangeColumn,
        LightColumn,
        NotesColumn,
        ColumnCount
    };

    explicit PlantProfileModel(QObject *parent = nullptr);
    explicit PlantProfileModel(PlantRepository *repository, QObject *parent = nullptr);

    PlantRepository *repository() const { return m_repository; }
    bool load(QString *error = nullptr);

    int rowCount(const QModelIndex &parent = QModelIndex()) const override;
    int columnCount(const QModelIndex &parent = QModelIndex()) const override;
    QVariant data(const QModelIndex &index, int role = Qt::DisplayRole) const override;
    QVariant headerData(int section, Qt::Orientation orientation,
                        int role = Qt::DisplayRole) const override;
    Qt::ItemFlags flags(const QModelIndex &index) const override;

    bool addPlant(const PlantProfile &profile, QString *error = nullptr);
    bool updatePlant(int row, const PlantProfile &profile, QString *error = nullptr);
    bool removePlant(int row, QString *error = nullptr);
    // Local-only reset used by unit tests; with a repository attached use
    // load() to reload persisted rows instead of clearing the view.
    void clear();

    PlantProfile plantAt(int row) const;
    QVector<PlantProfile> plants() const { return m_plants; }
    int plantCount() const { return m_plants.size(); }

private:
    PlantRepository *m_repository = nullptr;
    QVector<PlantProfile> m_plants;
};

} // namespace PlantCare

#endif // PLANCARE_PLANT_PROFILE_MODEL_H
