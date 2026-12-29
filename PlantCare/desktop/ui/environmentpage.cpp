#include "uiscale.h"
#include "environmentpage.h"

#include "displayutils.h"
#include "../database/telemetryrepository.h"

#include <QCheckBox>
#include <QColor>
#include <QComboBox>
#include <QDateTimeEdit>
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QPainter>
#include <QPainterPath>
#include <QPen>
#include <QPolygonF>
#include <QPushButton>
#include <QSignalBlocker>
#include <QTableWidget>
#include <QTableWidgetItem>
#include <QVBoxLayout>

namespace PlantCare {

using namespace DisplayUtils;

namespace {

const char *const kStatusNormal = "color:#1f7a3f;";
const char *const kStatusError = "color:#b91c1c;";

QString sourceTag(MqttSource source)
{
    return source == MqttSource::Hardware
        ? QStringLiteral("hardware（实测）")
        : QStringLiteral("simulation（模拟）");
}

QString recordTimeText(qint64 timestampSec)
{
    return QDateTime::fromSecsSinceEpoch(timestampSec, Qt::UTC)
        .toString(QStringLiteral("yyyy-MM-dd HH:mm:ss"));
}

QTableWidgetItem *makeItem(const QString &text,
                           Qt::Alignment alignment = Qt::AlignCenter)
{
    QTableWidgetItem *item = new QTableWidgetItem(text);
    item->setTextAlignment(static_cast<int>(alignment));
    return item;
}

bool recordHasMetric(const TelemetryRecord &record, int metricIndex)
{
    switch (metricIndex) {
    case 0: return record.hasTemperature;
    case 1: return record.hasAirHumidity;
    case 2: return record.hasLight;
    default: return record.hasSoilMoisture;
    }
}

double recordMetricValue(const TelemetryRecord &record, int metricIndex)
{
    switch (metricIndex) {
    case 0: return record.temperature;
    case 1: return record.airHumidity;
    case 2: return record.light;
    default: return record.soilMoisture;
    }
}

} // namespace

TrendChartWidget::TrendChartWidget(QWidget *parent)
    : QWidget(parent)
{
    setMinimumHeight(UiScale::px(180));
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
}

void TrendChartWidget::setSeries(const QVector<double> &values, const QString &title,
                                 const QString &unit)
{
    m_values = values;
    m_title = title;
    m_unit = unit;
    update();
}

QSize TrendChartWidget::sizeHint() const
{
    return QSize(UiScale::px(640), UiScale::px(200));
}

void TrendChartWidget::paintEvent(QPaintEvent *event)
{
    Q_UNUSED(event)
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing, true);

    const QRectF area = rect().adjusted(1, 1, -1, -1);
    painter.setPen(QPen(QColor(QStringLiteral("#dfeee3")), 1));
    painter.setBrush(QColor(QStringLiteral("#fbfefc")));
    painter.drawRoundedRect(area, 10, 10);

    const int left = UiScale::px(52);
    const int right = UiScale::px(18);
    const int top = UiScale::px(30);
    const int bottom = UiScale::px(28);
    const QRectF plot(left, top, qMax(10, width() - left - right),
                      qMax(10, height() - top - bottom));

    QFont titleFont = painter.font();
    titleFont.setBold(true);
    painter.setFont(titleFont);
    painter.setPen(QColor(QStringLiteral("#1f2937")));
    const QString heading = m_title.isEmpty() ? QStringLiteral("历史趋势")
                                               : QStringLiteral("%1趋势（%2）").arg(m_title, m_unit);
    painter.drawText(QRectF(UiScale::px(14), UiScale::px(6),
                            width() - UiScale::px(28), UiScale::px(18)),
                     Qt::AlignLeft | Qt::AlignVCenter, heading);

    if (m_values.isEmpty()) {
        painter.setFont(font());
        painter.setPen(QColor(QStringLiteral("#6b7280")));
        painter.drawText(plot, Qt::AlignCenter,
                         QStringLiteral("暂无历史数据"));
        return;
    }

    double minValue = m_values.first();
    double maxValue = m_values.first();
    for (double value : m_values) {
        minValue = qMin(minValue, value);
        maxValue = qMax(maxValue, value);
    }
    if (qFuzzyCompare(minValue + 1.0, maxValue + 1.0)) {
        const double delta = qMax(1.0, qAbs(minValue) * 0.05);
        minValue -= delta;
        maxValue += delta;
    } else {
        const double pad = (maxValue - minValue) * 0.08;
        minValue -= pad;
        maxValue += pad;
    }

    // Grid and Y-axis labels.
    painter.setFont(font());
    const QColor gridColor(QStringLiteral("#e6f1ea"));
    const QColor mutedColor(QStringLiteral("#6b7280"));
    for (int i = 0; i <= 3; ++i) {
        const double ratio = static_cast<double>(i) / 3.0;
        const qreal y = plot.bottom() - ratio * plot.height();
        painter.setPen(QPen(gridColor, 1, Qt::DashLine));
        painter.drawLine(QPointF(plot.left(), y), QPointF(plot.right(), y));
        const double value = minValue + ratio * (maxValue - minValue);
        painter.setPen(mutedColor);
        const int decimals = qAbs(maxValue - minValue) >= 20.0 ? 0 : 1;
        painter.drawText(QRectF(4, y - 8, left - 8, 16),
                         Qt::AlignRight | Qt::AlignVCenter,
                         QString::number(value, 'f', decimals));
    }

    // Data points.
    QVector<QPointF> points;
    points.reserve(m_values.size());
    const int count = m_values.size();
    for (int i = 0; i < count; ++i) {
        const qreal x = count == 1
            ? plot.center().x()
            : plot.left() + plot.width() * static_cast<qreal>(i) / static_cast<qreal>(count - 1);
        const qreal ratio = (m_values.at(i) - minValue) / (maxValue - minValue);
        const qreal y = plot.bottom() - ratio * plot.height();
        points.append(QPointF(x, y));
    }

    if (points.size() >= 2) {
        QPainterPath fillPath;
        fillPath.moveTo(points.first().x(), plot.bottom());
        for (const QPointF &point : points) {
            fillPath.lineTo(point);
        }
        fillPath.lineTo(points.last().x(), plot.bottom());
        fillPath.closeSubpath();
        painter.setPen(Qt::NoPen);
        painter.setBrush(QColor(47, 143, 78, 26));
        painter.drawPath(fillPath);

        painter.setPen(QPen(QColor(QStringLiteral("#2f8f4e")), 2));
        painter.setBrush(Qt::NoBrush);
        QPainterPath linePath;
        linePath.moveTo(points.first());
        for (int i = 1; i < points.size(); ++i) {
            linePath.lineTo(points.at(i));
        }
        painter.drawPath(linePath);
    }

    painter.setPen(QPen(QColor(QStringLiteral("#2f8f4e")), 2));
    painter.setBrush(QColor(QStringLiteral("#ffffff")));
    for (const QPointF &point : points) {
        painter.drawEllipse(point, 3.5, 3.5);
    }

    // X-axis labels: oldest -> newest.
    painter.setPen(mutedColor);
    painter.drawText(QRectF(plot.left(), plot.bottom() + 5, 80, 16),
                     Qt::AlignLeft | Qt::AlignVCenter, QStringLiteral("较早"));
    if (count > 1) {
        painter.drawText(QRectF(plot.right() - 80, plot.bottom() + 5, 80, 16),
                         Qt::AlignRight | Qt::AlignVCenter, QStringLiteral("最新"));
    }
    painter.drawText(QRectF(plot.center().x() - 60, plot.bottom() + 5, 120, 16),
                     Qt::AlignCenter, QStringLiteral("%1 个有效数据点").arg(count));
}

EnvironmentPage::EnvironmentPage(TelemetryRepository *repository, QWidget *parent)
    : QWidget(parent)
    , m_repository(repository)
{
    setObjectName(QStringLiteral("environmentPage"));
    QVBoxLayout *root = new QVBoxLayout(this);
    root->setContentsMargins(UiScale::px(24), UiScale::px(20), UiScale::px(24), UiScale::px(20));
    root->setSpacing(UiScale::px(12));

    QLabel *title = new QLabel(QStringLiteral("环境监测"), this);
    title->setObjectName(QStringLiteral("pageTitle"));
    QLabel *subtitle = new QLabel(
        QStringLiteral("环境温度与空气湿度来自 SHT30，光照来自 BH1750；当前无真实土壤湿度传感器，"
                       "土壤湿度仅来自独立模拟数据（source=simulation）。实时指标卡保持最新状态，"
                       "历史表格与趋势图读取本地 SQLite 中通过校验的遥测记录。"), this);
    subtitle->setObjectName(QStringLiteral("pageSubtitle"));
    subtitle->setWordWrap(true);
    root->addWidget(title);
    root->addWidget(subtitle);

    QGridLayout *cardsGrid = new QGridLayout();
    cardsGrid->setHorizontalSpacing(12);
    cardsGrid->addWidget(createMetricCard(QStringLiteral("温度"), QStringLiteral("temperature"),
                                          &m_tempValue, &m_tempSource), 0, 0);
    cardsGrid->addWidget(createMetricCard(QStringLiteral("空气湿度"), QStringLiteral("air_humidity"),
                                          &m_airValue, &m_airSource), 0, 1);
    cardsGrid->addWidget(createMetricCard(QStringLiteral("光照"), QStringLiteral("light"),
                                          &m_lightValue, &m_lightSource), 0, 2);
    cardsGrid->addWidget(createMetricCard(QStringLiteral("土壤湿度"), QStringLiteral("soil_moisture"),
                                          &m_soilValue, &m_soilSource), 0, 3);
    for (int col = 0; col < 4; ++col) {
        cardsGrid->setColumnStretch(col, 1);
    }
    m_tempValue->setObjectName(QStringLiteral("envTempValue"));
    m_tempSource->setObjectName(QStringLiteral("envTempSource"));
    m_airValue->setObjectName(QStringLiteral("envAirValue"));
    m_airSource->setObjectName(QStringLiteral("envAirSource"));
    m_lightValue->setObjectName(QStringLiteral("envLightValue"));
    m_lightSource->setObjectName(QStringLiteral("envLightSource"));
    m_soilValue->setObjectName(QStringLiteral("envSoilValue"));
    m_soilSource->setObjectName(QStringLiteral("envSoilSource"));
    for (QLabel *label : {m_tempValue, m_airValue, m_lightValue, m_soilValue}) {
        label->setProperty("role", QStringLiteral("cardValue"));
    }
    for (QLabel *label : {m_tempSource, m_airSource, m_lightSource, m_soilSource}) {
        label->setProperty("role", QStringLiteral("cardSource"));
    }
    root->addLayout(cardsGrid);

    // Trend card.
    QFrame *trendCard = new QFrame(this);
    trendCard->setObjectName(QStringLiteral("card"));
    QVBoxLayout *trendLayout = new QVBoxLayout(trendCard);
    trendLayout->setContentsMargins(UiScale::px(16), UiScale::px(12), UiScale::px(16), UiScale::px(12));
    trendLayout->setSpacing(UiScale::px(8));
    QHBoxLayout *trendHeader = new QHBoxLayout();
    QLabel *trendTitle = new QLabel(QStringLiteral("历史趋势"), trendCard);
    trendTitle->setObjectName(QStringLiteral("sectionTitle"));
    m_metricCombo = new QComboBox(trendCard);
    m_metricCombo->setObjectName(QStringLiteral("envMetricCombo"));
    m_metricCombo->addItem(QStringLiteral("温度（℃）"));
    m_metricCombo->addItem(QStringLiteral("空气湿度（%RH）"));
    m_metricCombo->addItem(QStringLiteral("光照（lx）"));
    m_metricCombo->addItem(QStringLiteral("土壤湿度（%）"));
    trendHeader->addWidget(trendTitle);
    trendHeader->addStretch();
    trendHeader->addWidget(new QLabel(QStringLiteral("指标"), trendCard));
    trendHeader->addWidget(m_metricCombo);
    trendLayout->addLayout(trendHeader);
    m_chart = new TrendChartWidget(trendCard);
    m_chart->setObjectName(QStringLiteral("environmentTrendChart"));
    trendLayout->addWidget(m_chart, 1);
    root->addWidget(trendCard, 1);

    // Historical records card (SQLite-backed, filtered and paginated).
    QFrame *recordsCard = new QFrame(this);
    recordsCard->setObjectName(QStringLiteral("card"));
    QVBoxLayout *recordsLayout = new QVBoxLayout(recordsCard);
    recordsLayout->setContentsMargins(UiScale::px(16), UiScale::px(12), UiScale::px(16), UiScale::px(12));
    recordsLayout->setSpacing(UiScale::px(8));
    QHBoxLayout *recordsHeader = new QHBoxLayout();
    QLabel *recordsTitle = new QLabel(QStringLiteral("数据记录"), recordsCard);
    recordsTitle->setObjectName(QStringLiteral("sectionTitle"));
    m_recordCountLabel = new QLabel(QStringLiteral("共 0 条"), recordsCard);
    m_recordCountLabel->setObjectName(QStringLiteral("environmentRecordCount"));
    m_recordCountLabel->setProperty("role", QStringLiteral("mutedLabel"));
    recordsHeader->addWidget(recordsTitle);
    recordsHeader->addStretch();
    recordsHeader->addWidget(m_recordCountLabel);
    recordsLayout->addLayout(recordsHeader);

    // Filter row 1: device, source, sort order.
    QHBoxLayout *filterRow1 = new QHBoxLayout();
    filterRow1->setSpacing(UiScale::px(8));
    filterRow1->addWidget(new QLabel(QStringLiteral("设备"), recordsCard));
    m_deviceCombo = new QComboBox(recordsCard);
    m_deviceCombo->setObjectName(QStringLiteral("envDeviceFilterCombo"));
    m_deviceCombo->setMinimumWidth(UiScale::px(170));
    m_deviceCombo->addItem(QStringLiteral("全部设备"), QString());
    filterRow1->addWidget(m_deviceCombo);
    filterRow1->addSpacing(UiScale::px(8));
    filterRow1->addWidget(new QLabel(QStringLiteral("来源"), recordsCard));
    m_sourceCombo = new QComboBox(recordsCard);
    m_sourceCombo->setObjectName(QStringLiteral("envSourceFilterCombo"));
    m_sourceCombo->addItem(QStringLiteral("全部来源"),
                           static_cast<int>(TelemetrySourceFilter::All));
    m_sourceCombo->addItem(QStringLiteral("hardware（实测）"),
                           static_cast<int>(TelemetrySourceFilter::Hardware));
    m_sourceCombo->addItem(QStringLiteral("simulation（模拟）"),
                           static_cast<int>(TelemetrySourceFilter::Simulation));
    filterRow1->addWidget(m_sourceCombo);
    filterRow1->addSpacing(UiScale::px(8));
    filterRow1->addWidget(new QLabel(QStringLiteral("排序"), recordsCard));
    m_sortCombo = new QComboBox(recordsCard);
    m_sortCombo->setObjectName(QStringLiteral("envSortCombo"));
    m_sortCombo->addItem(QStringLiteral("时间倒序（最新在前）"), false);
    m_sortCombo->addItem(QStringLiteral("时间正序（最早在前）"), true);
    filterRow1->addWidget(m_sortCombo);
    filterRow1->addStretch();
    recordsLayout->addLayout(filterRow1);

    // Filter row 2: time range, query, pagination.
    QHBoxLayout *filterRow2 = new QHBoxLayout();
    filterRow2->setSpacing(UiScale::px(8));
    m_startCheck = new QCheckBox(QStringLiteral("开始时间"), recordsCard);
    m_startCheck->setObjectName(QStringLiteral("envStartCheck"));
    m_startEdit = new QDateTimeEdit(recordsCard);
    m_startEdit->setObjectName(QStringLiteral("envStartEdit"));
    m_startEdit->setDisplayFormat(QStringLiteral("yyyy-MM-dd HH:mm:ss"));
    m_startEdit->setCalendarPopup(true);
    m_startEdit->setDateTime(QDateTime::currentDateTime().addSecs(-3600));
    m_startEdit->setEnabled(false);
    filterRow2->addWidget(m_startCheck);
    filterRow2->addWidget(m_startEdit);

    m_endCheck = new QCheckBox(QStringLiteral("结束时间"), recordsCard);
    m_endCheck->setObjectName(QStringLiteral("envEndCheck"));
    m_endEdit = new QDateTimeEdit(recordsCard);
    m_endEdit->setObjectName(QStringLiteral("envEndEdit"));
    m_endEdit->setDisplayFormat(QStringLiteral("yyyy-MM-dd HH:mm:ss"));
    m_endEdit->setCalendarPopup(true);
    m_endEdit->setDateTime(QDateTime::currentDateTime().addSecs(60));
    m_endEdit->setEnabled(false);
    filterRow2->addWidget(m_endCheck);
    filterRow2->addWidget(m_endEdit);

    m_queryButton = new QPushButton(QStringLiteral("查询历史"), recordsCard);
    m_queryButton->setObjectName(QStringLiteral("envQueryButton"));
    m_queryButton->setProperty("primary", true);
    filterRow2->addWidget(m_queryButton);
    filterRow2->addStretch();

    m_prevButton = new QPushButton(QStringLiteral("上一页"), recordsCard);
    m_prevButton->setObjectName(QStringLiteral("envPrevPageButton"));
    m_prevButton->setEnabled(false);
    m_pageLabel = new QLabel(QStringLiteral("第 1/1 页"), recordsCard);
    m_pageLabel->setObjectName(QStringLiteral("envPageLabel"));
    m_nextButton = new QPushButton(QStringLiteral("下一页"), recordsCard);
    m_nextButton->setObjectName(QStringLiteral("envNextPageButton"));
    m_nextButton->setEnabled(false);
    filterRow2->addWidget(m_prevButton);
    filterRow2->addWidget(m_pageLabel);
    filterRow2->addWidget(m_nextButton);
    recordsLayout->addLayout(filterRow2);

    m_historyStatusLabel = new QLabel(QStringLiteral("尚未查询遥测历史"), recordsCard);
    m_historyStatusLabel->setObjectName(QStringLiteral("envHistoryStatusLabel"));
    m_historyStatusLabel->setProperty("role", QStringLiteral("mutedLabel"));
    m_historyStatusLabel->setWordWrap(true);
    recordsLayout->addWidget(m_historyStatusLabel);

    m_emptyLabel = new QLabel(QStringLiteral("暂无遥测历史记录"), recordsCard);
    m_emptyLabel->setObjectName(QStringLiteral("envHistoryEmptyLabel"));
    m_emptyLabel->setProperty("role", QStringLiteral("emptyHint"));
    m_emptyLabel->setWordWrap(true);
    recordsLayout->addWidget(m_emptyLabel);

    m_recordTable = new QTableWidget(0, 7, recordsCard);
    m_recordTable->setObjectName(QStringLiteral("environmentRecordTable"));
    m_recordTable->setHorizontalHeaderLabels(QStringList()
        << QStringLiteral("时间（UTC）") << QStringLiteral("设备 ID") << QStringLiteral("来源")
        << QStringLiteral("温度（℃）") << QStringLiteral("空气湿度（%RH）")
        << QStringLiteral("光照（lx）") << QStringLiteral("土壤湿度（%）"));
    m_recordTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_recordTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_recordTable->setAlternatingRowColors(true);
    m_recordTable->verticalHeader()->setVisible(false);
    m_recordTable->verticalHeader()->setDefaultSectionSize(UiScale::px(28));
    m_recordTable->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    m_recordTable->horizontalHeader()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    m_recordTable->horizontalHeader()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    m_recordTable->setShowGrid(false);
    m_recordTable->setMinimumHeight(UiScale::px(140));
    recordsLayout->addWidget(m_recordTable, 1);
    root->addWidget(recordsCard, 1);

    connect(m_metricCombo, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, [this](int) { updateTrendFromDatabase(); });
    connect(m_startCheck, &QCheckBox::toggled, m_startEdit, &QWidget::setEnabled);
    connect(m_endCheck, &QCheckBox::toggled, m_endEdit, &QWidget::setEnabled);
    connect(m_queryButton, &QPushButton::clicked,
            this, &EnvironmentPage::applyFiltersAndReload);
    connect(m_prevButton, &QPushButton::clicked, this, [this]() {
        if (m_page > 0) {
            --m_page;
            reloadHistory();
        }
    });
    connect(m_nextButton, &QPushButton::clicked, this, [this]() {
        const int pageCount = m_totalCount == 0
            ? 1 : (m_totalCount + kPageSize - 1) / kPageSize;
        if (m_page + 1 < pageCount) {
            ++m_page;
            reloadHistory();
        }
    });

    // Render the initial (empty/filters) chart state. Page tables are filled by
    // reloadHistory() once the main window has opened the database.
    updateTrendFromDatabase();
}

QFrame *EnvironmentPage::createMetricCard(const QString &title, const QString &fieldName,
                                          QLabel **valueLabel, QLabel **sourceLabel)
{
    QFrame *card = new QFrame(this);
    card->setObjectName(QStringLiteral("card"));
    card->setProperty("metricField", fieldName);
    QVBoxLayout *layout = new QVBoxLayout(card);
    layout->setContentsMargins(UiScale::px(14), UiScale::px(12), UiScale::px(14), UiScale::px(12));
    layout->setSpacing(UiScale::px(4));

    QLabel *titleLabel = new QLabel(title, card);
    titleLabel->setObjectName(QStringLiteral("cardTitle"));
    QLabel *value = new QLabel(QStringLiteral("暂无数据"), card);
    value->setObjectName(QStringLiteral("cardValue"));
    value->setMinimumHeight(UiScale::px(32));
    QLabel *source = new QLabel(QStringLiteral("等待遥测数据"), card);
    source->setObjectName(QStringLiteral("cardSource"));
    source->setWordWrap(true);
    layout->addWidget(titleLabel);
    layout->addWidget(value);
    layout->addWidget(source);
    *valueLabel = value;
    *sourceLabel = source;
    return card;
}

void EnvironmentPage::updateLatestDevices(const QList<DeviceState> &devices)
{
    MetricSnapshot temp = latestMetric(devices, SensorField::Temperature);
    m_tempValue->setText(formatTemperature(temp.available, temp.value));
    m_tempSource->setText(temp.available
        ? QStringLiteral("%1 · %2").arg(sourceShortLabel(temp.source), temp.deviceId)
        : QStringLiteral("等待遥测数据"));

    MetricSnapshot air = latestMetric(devices, SensorField::AirHumidity);
    m_airValue->setText(formatAirHumidity(air.available, air.value));
    m_airSource->setText(air.available
        ? QStringLiteral("%1 · %2").arg(sourceShortLabel(air.source), air.deviceId)
        : QStringLiteral("等待遥测数据"));

    MetricSnapshot light = latestMetric(devices, SensorField::Light);
    m_lightValue->setText(formatLight(light.available, light.value));
    m_lightSource->setText(light.available
        ? QStringLiteral("%1 · %2").arg(sourceShortLabel(light.source), light.deviceId)
        : QStringLiteral("等待遥测数据"));

    MetricSnapshot soil = latestMetric(devices, SensorField::SoilMoisture);
    m_soilValue->setText(formatSoilMoisture(soil.available, soil.value));
    m_soilSource->setText(soil.available
        ? QStringLiteral("%1 · %2").arg(sourceShortLabel(soil.source), soil.deviceId)
        : QStringLiteral("等待遥测数据"));
}

TelemetryQuery EnvironmentPage::currentQuery(int limit, bool ascending, int offset) const
{
    TelemetryQuery query;
    query.deviceId = m_deviceCombo != nullptr
        ? m_deviceCombo->currentData().toString() : QString();
    const int sourceValue = m_sourceCombo != nullptr
        ? m_sourceCombo->currentData().toInt()
        : static_cast<int>(TelemetrySourceFilter::All);
    query.sourceFilter = static_cast<TelemetrySourceFilter>(sourceValue);
    query.hasStartTimestamp = m_startCheck != nullptr && m_startCheck->isChecked();
    if (query.hasStartTimestamp) {
        query.startTimestamp = m_startEdit->dateTime().toSecsSinceEpoch();
    }
    query.hasEndTimestamp = m_endCheck != nullptr && m_endCheck->isChecked();
    if (query.hasEndTimestamp) {
        query.endTimestamp = m_endEdit->dateTime().toSecsSinceEpoch();
    }
    query.ascending = ascending;
    query.limit = limit;
    query.offset = offset;
    return query;
}

void EnvironmentPage::refreshDeviceFilterOptions()
{
    if (m_repository == nullptr || m_deviceCombo == nullptr) {
        return;
    }
    QStringList ids;
    if (!m_repository->distinctDeviceIds(&ids)) {
        return;
    }
    const QString selected = m_deviceCombo->currentData().toString();
    const QSignalBlocker blocker(m_deviceCombo);
    m_deviceCombo->clear();
    m_deviceCombo->addItem(QStringLiteral("全部设备"), QString());
    for (const QString &id : ids) {
        m_deviceCombo->addItem(id, id);
    }
    const int index = m_deviceCombo->findData(selected);
    m_deviceCombo->setCurrentIndex(index >= 0 ? index : 0);
}

bool EnvironmentPage::applyFiltersAndReload()
{
    m_page = 0;
    return reloadHistory();
}

bool EnvironmentPage::reloadHistory()
{
    if (m_repository == nullptr) {
        showQueryError(QStringLiteral("查询遥测记录失败：数据库尚未打开"));
        return false;
    }
    refreshDeviceFilterOptions();
    const TelemetryQuery request = currentQuery(kPageSize, m_sortCombo->currentData().toBool(),
                                                m_page * kPageSize);
    const TelemetryQueryResult result = m_repository->query(request);
    if (!result.ok) {
        showQueryError(result.error);
        return false;
    }

    const int pageCount = result.totalCount == 0
        ? 1 : (result.totalCount + kPageSize - 1) / kPageSize;
    if (m_page >= pageCount) {
        // Keep the page index valid if the data set shrank (for example after
        // a manual external edit); re-run once for the clamped page.
        m_page = pageCount - 1;
        const TelemetryQuery clamped = currentQuery(kPageSize,
                                                    m_sortCombo->currentData().toBool(),
                                                    m_page * kPageSize);
        const TelemetryQueryResult retry = m_repository->query(clamped);
        if (!retry.ok) {
            showQueryError(retry.error);
            return false;
        }
        return populateFromResult(retry);
    }
    return populateFromResult(result);
}

bool EnvironmentPage::populateFromResult(const TelemetryQueryResult &result)
{
    m_totalCount = result.totalCount;
    m_recordTable->setRowCount(0);
    m_recordTable->setRowCount(result.records.size());
    for (int row = 0; row < result.records.size(); ++row) {
        const TelemetryRecord &record = result.records.at(row);
        const QStringList cells = {
            recordTimeText(record.timestamp),
            record.deviceId,
            sourceTag(record.source),
            record.hasTemperature ? formatTemperature(true, record.temperature) : QStringLiteral("—"),
            record.hasAirHumidity ? formatAirHumidity(true, record.airHumidity) : QStringLiteral("—"),
            record.hasLight ? formatLight(true, record.light) : QStringLiteral("—"),
            record.hasSoilMoisture ? formatSoilMoisture(true, record.soilMoisture) : QStringLiteral("—")
        };
        for (int col = 0; col < cells.size(); ++col) {
            QTableWidgetItem *item = makeItem(
                cells.at(col), col == 1 ? (Qt::AlignLeft | Qt::AlignVCenter) : Qt::AlignCenter);
            if (col == 2) {
                item->setForeground(QColor(record.source == MqttSource::Hardware
                                               ? QStringLiteral("#1d4ed8")
                                               : QStringLiteral("#7c3aed")));
            } else if (col == 6 && !record.hasSoilMoisture) {
                item->setForeground(QColor(QStringLiteral("#6b7280")));
            }
            m_recordTable->setItem(row, col, item);
        }
    }

    const int pageCount = m_totalCount == 0
        ? 1 : (m_totalCount + kPageSize - 1) / kPageSize;
    m_pageLabel->setText(QStringLiteral("第 %1/%2 页").arg(m_page + 1).arg(pageCount));
    m_prevButton->setEnabled(m_page > 0);
    m_nextButton->setEnabled(m_page + 1 < pageCount);
    m_recordCountLabel->setText(
        QStringLiteral("共 %1 条").arg(m_totalCount));

    const bool empty = result.records.isEmpty();
    m_emptyLabel->setVisible(empty);
    m_emptyLabel->setText(m_totalCount == 0
        ? QStringLiteral("暂无遥测历史记录")
        : QStringLiteral("本页暂无记录"));
    m_historyStatusLabel->setStyleSheet(QString::fromLatin1(kStatusNormal));
    m_historyStatusLabel->setText(
        QStringLiteral("查询成功：本页 %1 条，共 %2 条")
            .arg(result.records.size()).arg(m_totalCount));

    updateTrendFromDatabase();
    return true;
}

void EnvironmentPage::showQueryError(const QString &message)
{
    m_totalCount = 0;
    m_recordTable->setRowCount(0);
    m_recordCountLabel->setText(QStringLiteral("查询失败，未显示遥测记录"));
    m_emptyLabel->setVisible(true);
    m_emptyLabel->setText(QStringLiteral("遥测历史查询失败，请查看错误提示"));
    m_pageLabel->setText(QStringLiteral("第 1/1 页"));
    m_prevButton->setEnabled(false);
    m_nextButton->setEnabled(false);
    m_historyStatusLabel->setStyleSheet(QString::fromLatin1(kStatusError));
    m_historyStatusLabel->setText(message.isEmpty()
        ? QStringLiteral("查询遥测记录失败：未知错误") : message);
    const int index = m_metricCombo->currentIndex();
    QString title;
    QString unit;
    switch (index) {
    case 0: title = QStringLiteral("温度"); unit = QStringLiteral("℃"); break;
    case 1: title = QStringLiteral("空气湿度"); unit = QStringLiteral("%RH"); break;
    case 2: title = QStringLiteral("光照"); unit = QStringLiteral("lx"); break;
    default: title = QStringLiteral("土壤湿度"); unit = QStringLiteral("%"); break;
    }
    m_chart->setSeries(QVector<double>(), title, unit);
}

void EnvironmentPage::showDatabaseError(const QString &message)
{
    showQueryError(message);
}

void EnvironmentPage::updateTrendFromDatabase()
{
    const int index = m_metricCombo->currentIndex();
    QString title;
    QString unit;
    switch (index) {
    case 0: title = QStringLiteral("温度"); unit = QStringLiteral("℃"); break;
    case 1: title = QStringLiteral("空气湿度"); unit = QStringLiteral("%RH"); break;
    case 2: title = QStringLiteral("光照"); unit = QStringLiteral("lx"); break;
    default: title = QStringLiteral("土壤湿度"); unit = QStringLiteral("%"); break;
    }

    if (m_repository == nullptr) {
        m_chart->setSeries(QVector<double>(), title, unit);
        return;
    }
    // Trend uses the same device/source/time filters, newest first bounded to
    // kTrendLimit records; it is then reversed so the chart reads oldest->newest.
    const TelemetryQuery request = currentQuery(kTrendLimit, false, 0);
    const TelemetryQueryResult result = m_repository->query(request);
    if (!result.ok) {
        m_chart->setSeries(QVector<double>(), title, unit);
        return;
    }
    QVector<double> values;
    values.reserve(result.records.size());
    for (int i = result.records.size() - 1; i >= 0; --i) {
        const TelemetryRecord &record = result.records.at(i);
        if (recordHasMetric(record, index)) {
            values.append(recordMetricValue(record, index));
        }
    }
    m_chart->setSeries(values, title, unit);
}

int EnvironmentPage::historyRowCount() const
{
    return m_recordTable != nullptr ? m_recordTable->rowCount() : 0;
}

int EnvironmentPage::trendPointCount() const
{
    return m_chart != nullptr ? m_chart->pointCount() : 0;
}

QString EnvironmentPage::historyStatusText() const
{
    return m_historyStatusLabel != nullptr ? m_historyStatusLabel->text() : QString();
}

QString EnvironmentPage::recordCountText() const
{
    return m_recordCountLabel != nullptr ? m_recordCountLabel->text() : QString();
}

QString EnvironmentPage::currentPageLabel() const
{
    return m_pageLabel != nullptr ? m_pageLabel->text() : QString();
}

QString EnvironmentPage::emptyStateText() const
{
    return m_emptyLabel != nullptr ? m_emptyLabel->text() : QString();
}

} // namespace PlantCare
