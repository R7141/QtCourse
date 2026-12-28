#include "plantprofilemodel.h"

#include "../database/plantrepository.h"

namespace PlantCare {

namespace {

QString formatRange(double minValue, double maxValue, const QString &unit)
{
    return QStringLiteral("%1 ~ %2 %3")
        .arg(QString::number(minValue, 'f', 1),
             QString::number(maxValue, 'f', 1),
             unit);
}

} // namespace

PlantProfileModel::PlantProfileModel(QObject *parent)
    : QAbstractTableModel(parent)
{
}

PlantProfileModel::PlantProfileModel(PlantRepository *repository, QObject *parent)
    : QAbstractTableModel(parent)
    , m_repository(repository)
{
}

bool PlantProfileModel::load(QString *error)
{
    if (m_repository == nullptr) {
        if (error != nullptr) {
            error->clear();
        }
        return true;
    }
    QVector<PlantProfile> loaded;
    if (!m_repository->loadAll(&loaded, error)) {
        return false;
    }
    beginResetModel();
    m_plants = loaded;
    endResetModel();
    if (error != nullptr) {
        error->clear();
    }
    return true;
}

int PlantProfileModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : m_plants.size();
}

int PlantProfileModel::columnCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : ColumnCount;
}

QVariant PlantProfileModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() < 0 || index.row() >= m_plants.size()
        || index.column() < 0 || index.column() >= ColumnCount) {
        return QVariant();
    }
    const PlantProfile &plant = m_plants.at(index.row());
    if (role == Qt::DisplayRole) {
        switch (index.column()) {
        case NameColumn: return plant.name;
        case TypeColumn: return plant.type;
        case TempRangeColumn: return formatRange(plant.tempMin, plant.tempMax, QStringLiteral("℃"));
        case AirHumidityRangeColumn:
            return formatRange(plant.airHumidityMin, plant.airHumidityMax, QStringLiteral("%RH"));
        case SoilMoistureRangeColumn:
            return formatRange(plant.soilMoistureMin, plant.soilMoistureMax, QStringLiteral("%"));
        case LightColumn: return plant.lightRequirement;
        case NotesColumn: return plant.notes;
        default: return QVariant();
        }
    }
    if (role == Qt::ToolTipRole) {
        switch (index.column()) {
        case TempRangeColumn:
            return QStringLiteral("适宜环境温度范围：%1 ~ %2 ℃")
                .arg(QString::number(plant.tempMin, 'f', 1),
                     QString::number(plant.tempMax, 'f', 1));
        case AirHumidityRangeColumn:
            return QStringLiteral("适宜空气相对湿度范围（air_humidity）：%1 ~ %2 %RH")
                .arg(QString::number(plant.airHumidityMin, 'f', 1),
                     QString::number(plant.airHumidityMax, 'f', 1));
        case SoilMoistureRangeColumn:
            return QStringLiteral("土壤湿度目标范围（soil_moisture）：%1 ~ %2 %；当前土壤湿度仅来自模拟数据")
                .arg(QString::number(plant.soilMoistureMin, 'f', 1),
                     QString::number(plant.soilMoistureMax, 'f', 1));
        case NotesColumn: return plant.notes;
        default: return QVariant();
        }
    }
    if (role == Qt::TextAlignmentRole) {
        if (index.column() == NameColumn || index.column() == NotesColumn) {
            return static_cast<int>(Qt::AlignLeft | Qt::AlignVCenter);
        }
        return static_cast<int>(Qt::AlignCenter);
    }
    return QVariant();
}

QVariant PlantProfileModel::headerData(int section, Qt::Orientation orientation, int role) const
{
    if (orientation != Qt::Horizontal || role != Qt::DisplayRole) {
        return QAbstractTableModel::headerData(section, orientation, role);
    }
    switch (section) {
    case NameColumn: return QStringLiteral("植物名称");
    case TypeColumn: return QStringLiteral("植物类型");
    case TempRangeColumn: return QStringLiteral("适宜温度范围");
    case AirHumidityRangeColumn: return QStringLiteral("适宜空气湿度范围");
    case SoilMoistureRangeColumn: return QStringLiteral("土壤湿度目标范围");
    case LightColumn: return QStringLiteral("光照需求");
    case NotesColumn: return QStringLiteral("备注");
    default: return QVariant();
    }
}

Qt::ItemFlags PlantProfileModel::flags(const QModelIndex &index) const
{
    if (!index.isValid()) {
        return Qt::NoItemFlags;
    }
    return Qt::ItemIsEnabled | Qt::ItemIsSelectable;
}

bool PlantProfileModel::addPlant(const PlantProfile &profile, QString *error)
{
    const QString message = validatePlantProfile(profile);
    if (!message.isEmpty()) {
        if (error != nullptr) {
            *error = message;
        }
        return false;
    }
    PlantProfile stored = profile;
    if (m_repository != nullptr && !m_repository->insert(&stored, error)) {
        return false;
    }
    const int row = m_plants.size();
    beginInsertRows(QModelIndex(), row, row);
    m_plants.append(stored);
    endInsertRows();
    if (error != nullptr) {
        error->clear();
    }
    return true;
}

bool PlantProfileModel::updatePlant(int row, const PlantProfile &profile, QString *error)
{
    if (row < 0 || row >= m_plants.size()) {
        if (error != nullptr) {
            *error = QStringLiteral("未选择有效的植物档案");
        }
        return false;
    }
    const QString message = validatePlantProfile(profile);
    if (!message.isEmpty()) {
        if (error != nullptr) {
            *error = message;
        }
        return false;
    }
    PlantProfile stored = profile;
    if (m_repository != nullptr) {
        stored.id = m_plants.at(row).id;
        stored.createdAt = m_plants.at(row).createdAt;
        if (stored.id <= 0) {
            if (error != nullptr) {
                *error = QStringLiteral("更新植物档案失败：该记录尚未保存到数据库");
            }
            return false;
        }
        if (!m_repository->update(&stored, error)) {
            return false;
        }
    }
    m_plants[row] = stored;
    emit dataChanged(index(row, 0), index(row, ColumnCount - 1));
    if (error != nullptr) {
        error->clear();
    }
    return true;
}

bool PlantProfileModel::removePlant(int row, QString *error)
{
    if (row < 0 || row >= m_plants.size()) {
        if (error != nullptr) {
            *error = QStringLiteral("未选择有效的植物档案");
        }
        return false;
    }
    if (m_repository != nullptr) {
        const qint64 id = m_plants.at(row).id;
        if (id <= 0) {
            if (error != nullptr) {
                *error = QStringLiteral("删除植物档案失败：该记录尚未保存到数据库");
            }
            return false;
        }
        if (!m_repository->remove(id, error)) {
            return false;
        }
    }
    beginRemoveRows(QModelIndex(), row, row);
    m_plants.removeAt(row);
    endRemoveRows();
    if (error != nullptr) {
        error->clear();
    }
    return true;
}

void PlantProfileModel::clear()
{
    if (m_plants.isEmpty()) {
        return;
    }
    beginResetModel();
    m_plants.clear();
    endResetModel();
}

PlantProfile PlantProfileModel::plantAt(int row) const
{
    if (row < 0 || row >= m_plants.size()) {
        return PlantProfile();
    }
    return m_plants.at(row);
}

} // namespace PlantCare
