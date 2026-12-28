#ifndef PLANCARE_THRESHOLD_CONFIG_H
#define PLANCARE_THRESHOLD_CONFIG_H

#include <QString>

namespace PlantCare {

// Basic care threshold configuration persisted in SQLite threshold_config.
// Automatic irrigation only uses soilMoistureMin/Max (hysteresis: trigger
// below min, re-arm at/above max); airHumidityMin/Max describes air relative
// humidity and must never be used as soil moisture. Temperature and light
// thresholds are never used as auto-irrigation triggers.
struct CareThresholds
{
    double tempMin = 15.0;
    double tempMax = 30.0;
    double airHumidityMin = 40.0;
    double airHumidityMax = 80.0;
    double soilMoistureMin = 25.0;
    double soilMoistureMax = 70.0;
    double lightMin = 1000.0;
    double lightMax = 20000.0;

    static CareThresholds defaults();
};

// Returns an empty string when valid. Rejects non-finite values, physically
// invalid ranges and inverted lower/upper limits.
QString validateThresholds(const CareThresholds &thresholds);

} // namespace PlantCare

#endif // PLANCARE_THRESHOLD_CONFIG_H
