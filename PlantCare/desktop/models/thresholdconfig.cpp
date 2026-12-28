#include "thresholdconfig.h"

#include <cmath>

namespace PlantCare {

namespace {

QString validatePair(const QString &label, const QString &unit,
                     double minValue, double maxValue,
                     double allowedMin, double allowedMax)
{
    if (!std::isfinite(minValue) || !std::isfinite(maxValue)) {
        return QStringLiteral("%1必须为有效数值").arg(label);
    }
    if (minValue < allowedMin || minValue > allowedMax) {
        return QStringLiteral("%1下限超出允许范围（%2 ~ %3 %4）")
            .arg(label, QString::number(allowedMin, 'f', 0),
                 QString::number(allowedMax, 'f', 0), unit);
    }
    if (maxValue < allowedMin || maxValue > allowedMax) {
        return QStringLiteral("%1上限超出允许范围（%2 ~ %3 %4）")
            .arg(label, QString::number(allowedMin, 'f', 0),
                 QString::number(allowedMax, 'f', 0), unit);
    }
    if (minValue > maxValue) {
        return QStringLiteral("%1下限不能大于上限").arg(label);
    }
    return QString();
}

} // namespace

CareThresholds CareThresholds::defaults()
{
    return CareThresholds();
}

QString validateThresholds(const CareThresholds &thresholds)
{
    QString error = validatePair(QStringLiteral("温度"), QStringLiteral("℃"),
                                 thresholds.tempMin, thresholds.tempMax, -40.0, 125.0);
    if (!error.isEmpty()) {
        return error;
    }
    error = validatePair(QStringLiteral("空气湿度"), QStringLiteral("%RH"),
                         thresholds.airHumidityMin, thresholds.airHumidityMax, 0.0, 100.0);
    if (!error.isEmpty()) {
        return error;
    }
    error = validatePair(QStringLiteral("土壤湿度"), QStringLiteral("%"),
                         thresholds.soilMoistureMin, thresholds.soilMoistureMax, 0.0, 100.0);
    if (!error.isEmpty()) {
        return error;
    }
    error = validatePair(QStringLiteral("光照"), QStringLiteral("lx"),
                         thresholds.lightMin, thresholds.lightMax, 0.0, 65535.0);
    return error;
}

} // namespace PlantCare
