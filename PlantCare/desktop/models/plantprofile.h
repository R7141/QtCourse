#ifndef PLANCARE_PLANT_PROFILE_H
#define PLANCARE_PLANT_PROFILE_H

#include <QString>
#include <QStringList>

namespace PlantCare {

// Basic plant archive. Ranges are stored as raw numeric values and shown in
// the table/dialog with units. id == -1 means the profile has not been written
// to SQLite yet; repositories fill id/createdAt/updatedAt.
struct PlantProfile
{
    qint64 id = -1;
    QString name;
    QString type;
    double tempMin = 18.0;
    double tempMax = 28.0;
    double airHumidityMin = 40.0;
    double airHumidityMax = 70.0;
    double soilMoistureMin = 30.0;
    double soilMoistureMax = 60.0;
    QString lightRequirement = QStringLiteral("明亮散射光");
    QString notes;
    QString createdAt;
    QString updatedAt;
};

// Returns an empty string when the profile is valid, otherwise a user-facing
// Simplified Chinese validation error.
QString validatePlantProfile(const PlantProfile &profile);

// Suggested values for the editable type/light combo boxes.
QStringList plantTypeSuggestions();
QStringList lightRequirementSuggestions();

} // namespace PlantCare

#endif // PLANCARE_PLANT_PROFILE_H
