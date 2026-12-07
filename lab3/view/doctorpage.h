#ifndef DOCTORPAGE_H
#define DOCTORPAGE_H

#include <QModelIndex>
#include <QSqlRecord>
#include <QWidget>

class DoctorModel;
class QLabel;
class QSortFilterProxyModel;

namespace Ui {
class DoctorPage;
}

class DoctorPage : public QWidget
{
    Q_OBJECT

public:
    explicit DoctorPage(QWidget *parent = nullptr);
    ~DoctorPage() override;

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
    void fitColumns();
    void selectById(int id);
    int currentId() const;
    QSqlRecord currentRecord() const;

    Ui::DoctorPage *ui;
    DoctorModel *m_model = nullptr;
    QSortFilterProxyModel *m_proxy = nullptr;
    QLabel *m_emptyLabel = nullptr;
};

#endif // DOCTORPAGE_H
