#ifndef PATIENTFILTERPROXY_H
#define PATIENTFILTERPROXY_H

#include <QSortFilterProxyModel>

class PatientFilterProxy : public QSortFilterProxyModel
{
    Q_OBJECT

public:
    explicit PatientFilterProxy(QObject *parent = nullptr);

    void setSearchText(const QString &text);
    QString searchText() const;

protected:
    bool filterAcceptsRow(int sourceRow, const QModelIndex &sourceParent) const override;

private:
    QString m_searchText;
};

#endif // PATIENTFILTERPROXY_H
