#ifndef PLANCARE_ENVIRONMENT_PAGE_H
#define PLANCARE_ENVIRONMENT_PAGE_H

#include "../models/devicestate.h"
#include "../models/telemetryrecord.h"

#include <QDateTime>
#include <QList>
#include <QVector>
#include <QWidget>

class QCheckBox;
class QComboBox;
class QDateTimeEdit;
class QFrame;
class QLabel;
class QPushButton;
class QTableWidget;

namespace PlantCare {

class TelemetryRepository;
struct TelemetryQuery;
struct TelemetryQueryResult;

class TrendChartWidget : public QWidget
{
    Q_OBJECT
public:
    explicit TrendChartWidget(QWidget *parent = nullptr);

    void setSeries(const QVector<double> &values, const QString &title, const QString &unit);
    int pointCount() const { return m_values.size(); }
    QSize sizeHint() const override;

protected:
    void paintEvent(QPaintEvent *event) override;

private:
    QVector<double> m_values;
    QString m_title;
    QString m_unit;
};

// Environment monitoring page. The four metric cards stay live (driven by the
// latest in-memory DeviceState), while the history table and trend chart read
// persisted telemetry from SQLite through TelemetryRepository using bounded,
// paginated, filtered queries. Missing sensor fields are shown as "—" (stored
// as SQL NULL; never filled with 0 or another field).
class EnvironmentPage : public QWidget
{
    Q_OBJECT
public:
    static const int kPageSize = 100;
    static const int kTrendLimit = 200;

    explicit EnvironmentPage(TelemetryRepository *repository = nullptr,
                             QWidget *parent = nullptr);

    void updateLatestDevices(const QList<DeviceState> &devices);

    // Re-runs the current history query keeping the current page when valid.
    bool reloadHistory();
    // Applies the visible filter controls from page 0.
    bool applyFiltersAndReload();
    // Clears the history view and shows an explicit database error.
    void showDatabaseError(const QString &message);

    int historyRowCount() const;
    int historyTotalCount() const { return m_totalCount; }
    int trendPointCount() const;
    QString historyStatusText() const;
    QString recordCountText() const;
    QString currentPageLabel() const;
    QString emptyStateText() const;

private:
    QFrame *createMetricCard(const QString &title, const QString &fieldName,
                             QLabel **valueLabel, QLabel **sourceLabel);
    TelemetryQuery currentQuery(int limit, bool ascending, int offset) const;
    bool populateFromResult(const TelemetryQueryResult &result);
    void updateTrendFromDatabase();
    void showQueryError(const QString &message);
    void refreshDeviceFilterOptions();

    TelemetryRepository *m_repository = nullptr;

    QLabel *m_tempValue = nullptr;
    QLabel *m_tempSource = nullptr;
    QLabel *m_airValue = nullptr;
    QLabel *m_airSource = nullptr;
    QLabel *m_lightValue = nullptr;
    QLabel *m_lightSource = nullptr;
    QLabel *m_soilValue = nullptr;
    QLabel *m_soilSource = nullptr;

    QComboBox *m_metricCombo = nullptr;
    TrendChartWidget *m_chart = nullptr;

    QComboBox *m_deviceCombo = nullptr;
    QComboBox *m_sourceCombo = nullptr;
    QComboBox *m_sortCombo = nullptr;
    QCheckBox *m_startCheck = nullptr;
    QDateTimeEdit *m_startEdit = nullptr;
    QCheckBox *m_endCheck = nullptr;
    QDateTimeEdit *m_endEdit = nullptr;
    QPushButton *m_queryButton = nullptr;
    QPushButton *m_prevButton = nullptr;
    QPushButton *m_nextButton = nullptr;
    QLabel *m_pageLabel = nullptr;

    QLabel *m_recordCountLabel = nullptr;
    QLabel *m_historyStatusLabel = nullptr;
    QLabel *m_emptyLabel = nullptr;
    QTableWidget *m_recordTable = nullptr;

    int m_page = 0;
    int m_totalCount = 0;
};

} // namespace PlantCare

#endif // PLANCARE_ENVIRONMENT_PAGE_H
