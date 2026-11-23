#include "patientfilterproxy.h"

#include "patientmodel.h"

PatientFilterProxy::PatientFilterProxy(QObject *parent)
    : QSortFilterProxyModel(parent)
{
    setDynamicSortFilter(true);
    setFilterCaseSensitivity(Qt::CaseInsensitive);
    setSortCaseSensitivity(Qt::CaseInsensitive);
}

void PatientFilterProxy::setSearchText(const QString &text)
{
    const QString trimmed = text.trimmed();
    if (m_searchText == trimmed) {
        return;
    }
    m_searchText = trimmed;
    invalidateFilter();
}

QString PatientFilterProxy::searchText() const
{
    return m_searchText;
}

bool PatientFilterProxy::filterAcceptsRow(int sourceRow, const QModelIndex &sourceParent) const
{
    if (m_searchText.isEmpty()) {
        return true;
    }

    const auto *model = qobject_cast<const PatientModel *>(sourceModel());
    if (!model) {
        return true;
    }

    const char *fields[] = {"NAME", "ID_CARD", "MOBILEPHONE"};
    for (const char *field : fields) {
        const int column = model->fieldIndex(QString::fromLatin1(field));
        if (column < 0) {
            continue;
        }
        const QString value = model->data(model->index(sourceRow, column, sourceParent),
                                          Qt::DisplayRole)
                                  .toString();
        if (value.contains(m_searchText, Qt::CaseInsensitive)) {
            return true;
        }
    }
    return false;
}
