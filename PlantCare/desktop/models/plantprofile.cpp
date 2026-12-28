#include "plantprofile.h"

#include <cmath>

namespace PlantCare {

namespace {

QString validateRange(const QString &label, double minValue, double maxValue,
                      double allowedMin, double allowedMax, const QString &unit)
{
    if (!std::isfinite(minValue) || !std::isfinite(maxValue)) {
        return QStringLiteral("%1必须为有效数值").arg(label);
    }
    if (minValue < allowedMin || minValue > allowedMax
        || maxValue < allowedMin || maxValue > allowedMax) {
        return QStringLiteral("%1超出允许范围（%2 ~ %3 %4）")
            .arg(label)
            .arg(QString::number(allowedMin, 'f', 0),
                 QString::number(allowedMax, 'f', 0),
                 unit);
    }
    if (minValue > maxValue) {
        return QStringLiteral("%1下限不能大于上限").arg(label);
    }
    return QString();
}

} // namespace

QStringList plantTypeSuggestions()
{
    return QStringList()
        << QStringLiteral("观叶植物")
        << QStringLiteral("多肉植物")
        << QStringLiteral("开花植物")
        << QStringLiteral("香草植物")
        << QStringLiteral("水培植物")
        << QStringLiteral("其他");
}

QStringList lightRequirementSuggestions()
{
    return QStringList()
        << QStringLiteral("喜光")
        << QStringLiteral("明亮散射光")
        << QStringLiteral("半阴")
        << QStringLiteral("耐阴");
}

QString validatePlantProfile(const PlantProfile &profile)
{
    if (profile.name.trimmed().isEmpty()) {
        return QStringLiteral("植物名称不能为空");
    }
    if (profile.name.trimmed().size() > 40) {
        return QStringLiteral("植物名称不能超过 40 个字符");
    }
    if (profile.type.trimmed().isEmpty()) {
        return QStringLiteral("植物类型不能为空");
    }
    if (profile.lightRequirement.trimmed().isEmpty()) {
        return QStringLiteral("光照需求不能为空");
    }
    if (profile.notes.size() > 500) {
        return QStringLiteral("备注不能超过 500 个字符");
    }

    QString error = validateRange(QStringLiteral("适宜温度范围"), profile.tempMin, profile.tempMax,
                                  -40.0, 125.0, QStringLiteral("℃"));
    if (!error.isEmpty()) {
        return error;
    }
    error = validateRange(QStringLiteral("适宜空气湿度范围"), profile.airHumidityMin,
                          profile.airHumidityMax, 0.0, 100.0, QStringLiteral("%RH"));
    if (!error.isEmpty()) {
        return error;
    }
    error = validateRange(QStringLiteral("土壤湿度目标范围"), profile.soilMoistureMin,
                          profile.soilMoistureMax, 0.0, 100.0, QStringLiteral("%"));
    if (!error.isEmpty()) {
        return error;
    }
    return QString();
}

} // namespace PlantCare
