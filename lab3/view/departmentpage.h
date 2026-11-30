#ifndef DEPARTMENTPAGE_H
#define DEPARTMENTPAGE_H

#include <QModelIndex>
#include <QWidget>

class DepartmentModel;
class QLabel;
class QSortFilterProxyModel;

namespace Ui {
class DepartmentPage;
}

class DepartmentPage : public QWidget
{
    Q_OBJECT

public:
    explicit DepartmentPage(QWidget *parent = nullptr);
    ~DepartmentPage() override;

    void refresh();

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private slots:
    void handleAdd();
    void handleEdit();
    void handleDelete();
    void handleDoubleClick(const QModelIndex &index);

private:
    void buildUi();
    void updateEmptyState();
    void positionEmptyLabel();
    void selectById(int id);
    int currentId() const;
    QString currentName() const;

    Ui::DepartmentPage *ui;
    DepartmentModel *m_model = nullptr;
    QSortFilterProxyModel *m_proxy = nullptr;
    QLabel *m_emptyLabel = nullptr;
};

#endif // DEPARTMENTPAGE_H
