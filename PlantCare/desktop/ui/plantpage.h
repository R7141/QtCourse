#ifndef PLANCARE_PLANT_PAGE_H
#define PLANCARE_PLANT_PAGE_H

#include <QWidget>

class QLabel;
class QPushButton;
class QTableView;

namespace PlantCare {

class PlantProfileModel;

class PlantPage : public QWidget
{
    Q_OBJECT
public:
    explicit PlantPage(PlantProfileModel *model, QWidget *parent = nullptr);

    PlantProfileModel *model() const { return m_model; }

signals:
    void plantCountChanged(int count);
    void databaseError(const QString &message);

private slots:
    void onAddClicked();
    void onEditClicked();
    void onDeleteClicked();
    void onViewClicked();

private:
    int selectedRow() const;
    void updateActionState();
    void updateEmptyState();

    PlantProfileModel *m_model = nullptr;
    QPushButton *m_addButton = nullptr;
    QPushButton *m_editButton = nullptr;
    QPushButton *m_deleteButton = nullptr;
    QPushButton *m_viewButton = nullptr;
    QTableView *m_tableView = nullptr;
    QLabel *m_emptyLabel = nullptr;
    QLabel *m_countLabel = nullptr;
};

} // namespace PlantCare

#endif // PLANCARE_PLANT_PAGE_H
