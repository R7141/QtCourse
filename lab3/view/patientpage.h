#ifndef PATIENTPAGE_H
#define PATIENTPAGE_H

#include <QModelIndex>
#include <QSqlRecord>
#include <QWidget>

class QLabel;
class PatientFilterProxy;
class PatientModel;

namespace Ui {
class PatientPage;
}

class PatientPage : public QWidget
{
    Q_OBJECT

public:
    explicit PatientPage(QWidget *parent = nullptr);
    ~PatientPage() override;

    void refresh();
    void selectPatientById(int id);
    QSqlRecord patientRecord(int id) const;
    PatientModel *model() const;

signals:
    void addRequested();
    void editRequested(int id);

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private slots:
    void handleDelete();
    void handleEdit();
    void handleDoubleClick(const QModelIndex &index);

private:
    void buildUi();
    void updateEmptyState();
    void positionEmptyLabel();
    void fitColumns();
    int currentPatientId() const;
    QSqlRecord currentRecord() const;

    Ui::PatientPage *ui;
    PatientModel *m_model = nullptr;
    PatientFilterProxy *m_proxy = nullptr;
    QLabel *m_emptyLabel = nullptr;
};

#endif // PATIENTPAGE_H
