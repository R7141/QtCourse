#include "doctorpage.h"
#include "ui_doctorpage.h"

#include "model/doctormodel.h"
#include "view/doctordialog.h"

#include <QDialog>
#include <QHeaderView>
#include <QLabel>
#include <QMessageBox>
#include <QPair>
#include <QSortFilterProxyModel>
#include <QTableView>
#include <QVector>

DoctorPage::DoctorPage(QWidget *parent)
    : QWidget(parent)
    , ui(new Ui::DoctorPage)
{
    ui->setupUi(this);
    setAttribute(Qt::WA_StyledBackground, true);
    buildUi();
}

DoctorPage::~DoctorPage()
{
    delete ui;
}

void DoctorPage::buildUi()
{
    m_model = new DoctorModel(this);
    m_proxy = new QSortFilterProxyModel(this);
    m_proxy->setSourceModel(m_model);
    m_proxy->setFilterKeyColumn(-1);
    m_proxy->setFilterCaseSensitivity(Qt::CaseInsensitive);
    m_proxy->setDynamicSortFilter(true);

    QTableView *table = ui->doctorTable;
    table->setModel(m_proxy);
    table->setSelectionBehavior(QAbstractItemView::SelectRows);
    table->setSelectionMode(QAbstractItemView::SingleSelection);
    table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    table->sortByColumn(0, Qt::AscendingOrder);
    table->horizontalHeader()->setSortIndicatorShown(false);
    table->verticalHeader()->setDefaultSectionSize(36);
    table->horizontalHeader()->setHighlightSections(false);
    table->horizontalHeader()->setStretchLastSection(false);
    table->horizontalHeader()->setMinimumSectionSize(60);
    table->setColumnWidth(0, 80);
    table->setColumnWidth(1, 140);
    table->setColumnWidth(2, 140);
    table->setColumnWidth(3, 200);
    table->setColumnWidth(4, 80);
    table->setColumnWidth(5, 80);

    m_emptyLabel = new QLabel(QStringLiteral("未找到匹配记录"), table->viewport());
    m_emptyLabel->setObjectName(QStringLiteral("emptyLabel"));
    m_emptyLabel->setAlignment(Qt::AlignCenter);
    m_emptyLabel->setAttribute(Qt::WA_TransparentForMouseEvents);
    m_emptyLabel->hide();
    table->viewport()->installEventFilter(this);

    connect(ui->searchEdit, &QLineEdit::textChanged, this, [this](const QString &text) {
        m_proxy->setFilterFixedString(text.trimmed());
        updateEmptyState();
    });
    connect(ui->searchButton, &QPushButton::clicked, this, [this]() {
        m_proxy->setFilterFixedString(ui->searchEdit->text().trimmed());
        updateEmptyState();
    });
    connect(ui->addButton, &QPushButton::clicked, this, &DoctorPage::handleAdd);
    connect(ui->editButton, &QPushButton::clicked, this, &DoctorPage::handleEdit);
    connect(ui->deleteButton, &QPushButton::clicked, this, &DoctorPage::handleDelete);
    connect(table, &QTableView::doubleClicked, this, &DoctorPage::handleDoubleClick);

    updateEmptyState();
    fitColumns();
}

void DoctorPage::refresh()
{
    m_model->select();
    updateEmptyState();
    fitColumns();
}

void DoctorPage::updateEmptyState()
{
    const bool empty = m_proxy->rowCount() == 0;
    if (empty) {
        m_emptyLabel->setText(ui->searchEdit->text().trimmed().isEmpty()
                                  ? QStringLiteral("暂无医生记录")
                                  : QStringLiteral("未找到匹配记录"));
        positionEmptyLabel();
    }
    m_emptyLabel->setVisible(empty);
}

void DoctorPage::positionEmptyLabel()
{
    if (m_emptyLabel) {
        m_emptyLabel->setGeometry(ui->doctorTable->viewport()->rect());
    }
}

bool DoctorPage::eventFilter(QObject *watched, QEvent *event)
{
    if (watched == ui->doctorTable->viewport() && event->type() == QEvent::Resize) {
        positionEmptyLabel();
        fitColumns();
    }
    return QWidget::eventFilter(watched, event);
}

void DoctorPage::fitColumns()
{
    const int available = ui->doctorTable->viewport()->width();
    if (available <= 0) {
        return;
    }

    struct ColumnWeight {
        const char *field;
        int weight;
    };
    const ColumnWeight weights[] = {
        {"ID", 5},          {"EMPLOYEENO", 12}, {"NAME", 12},
        {"DEPARTMENT_ID", 16}, {"SEX", 7},     {"AGE", 7}
    };

    int totalWeight = 0;
    QVector<QPair<int, int>> columns;
    for (const ColumnWeight &column : weights) {
        const int index =
            QString::fromLatin1(column.field) == QStringLiteral("DEPARTMENT_ID")
                ? m_model->departmentColumn()
                : m_model->fieldIndex(QString::fromLatin1(column.field));
        if (index >= 0 && !ui->doctorTable->isColumnHidden(index)) {
            columns.append(qMakePair(index, column.weight));
            totalWeight += column.weight;
        }
    }
    if (totalWeight == 0) {
        return;
    }

    int used = 0;
    for (int i = 0; i < columns.size(); ++i) {
        const int index = columns.at(i).first;
        const int weight = columns.at(i).second;
        const int width = (i == columns.size() - 1)
                              ? qMax(50, available - used)
                              : qMax(50, available * weight / totalWeight);
        ui->doctorTable->setColumnWidth(index, width);
        used += width;
    }
}

int DoctorPage::currentId() const
{
    const QModelIndex current = ui->doctorTable->currentIndex();
    if (!current.isValid()) {
        return -1;
    }
    const QModelIndex source = m_proxy->mapToSource(current);
    return m_model->record(source.row()).value(QStringLiteral("ID")).toInt();
}

QSqlRecord DoctorPage::currentRecord() const
{
    const QModelIndex current = ui->doctorTable->currentIndex();
    if (!current.isValid()) {
        return {};
    }
    const QModelIndex source = m_proxy->mapToSource(current);
    return m_model->record(source.row());
}

void DoctorPage::selectById(int id)
{
    for (int row = 0; row < m_model->rowCount(); ++row) {
        if (m_model->record(row).value(QStringLiteral("ID")).toInt() == id) {
            const QModelIndex proxyIndex = m_proxy->mapFromSource(m_model->index(row, 0));
            if (proxyIndex.isValid()) {
                ui->doctorTable->selectRow(proxyIndex.row());
                ui->doctorTable->scrollTo(proxyIndex);
            }
            return;
        }
    }
}

void DoctorPage::handleAdd()
{
    DoctorDialog dialog(m_model, -1, QString(), QString(), 0, 0, -1, this);
    if (dialog.exec() != QDialog::Accepted) {
        return;
    }

    QString error;
    int newId = -1;
    if (!m_model->addDoctor(dialog.input(), &newId, &error)) {
        QMessageBox::critical(this, QStringLiteral("新增失败"), error);
        return;
    }
    refresh();
    selectById(newId);
}

void DoctorPage::handleEdit()
{
    const int id = currentId();
    if (id < 0) {
        QMessageBox::information(this, QStringLiteral("提示"),
                                 QStringLiteral("请先在表格中选择要修改的医生。"));
        return;
    }

    const QSqlRecord record = currentRecord();
    const int departmentId = m_model->departmentIdForDoctor(id, nullptr);
    DoctorDialog dialog(m_model, id,
                        record.value(QStringLiteral("EMPLOYEENO")).toString(),
                        record.value(QStringLiteral("NAME")).toString(),
                        record.value(QStringLiteral("SEX")).toInt(),
                        record.value(QStringLiteral("AGE")).toInt(),
                        departmentId,
                        this);
    if (dialog.exec() != QDialog::Accepted) {
        return;
    }

    QString error;
    if (!m_model->updateDoctor(id, dialog.input(), &error)) {
        QMessageBox::critical(this, QStringLiteral("修改失败"), error);
        return;
    }
    refresh();
    selectById(id);
}

void DoctorPage::handleDelete()
{
    const int id = currentId();
    if (id < 0) {
        QMessageBox::information(this, QStringLiteral("提示"),
                                 QStringLiteral("请先在表格中选择要删除的医生。"));
        return;
    }
    const QString name = currentRecord().value(QStringLiteral("NAME")).toString();
    const auto answer = QMessageBox::question(
        this, QStringLiteral("删除确认"),
        QStringLiteral("确定要删除医生“%1”吗？").arg(name),
        QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
    if (answer != QMessageBox::Yes) {
        return;
    }

    QString error;
    if (!m_model->deleteDoctor(id, &error)) {
        QMessageBox::critical(this, QStringLiteral("删除失败"), error);
        return;
    }
    refresh();
}

void DoctorPage::handleDoubleClick(const QModelIndex &)
{
    handleEdit();
}
