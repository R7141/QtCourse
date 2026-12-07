#include "patientpage.h"
#include "ui_patientpage.h"

#include "delegate/sexdelegate.h"
#include "model/patientfilterproxy.h"
#include "model/patientmodel.h"

#include <QHeaderView>
#include <QLabel>
#include <QMessageBox>
#include <QPair>
#include <QResizeEvent>
#include <QSqlRecord>
#include <QTableView>
#include <QVariant>
#include <QVector>

PatientPage::PatientPage(QWidget *parent)
    : QWidget(parent)
    , ui(new Ui::PatientPage)
{
    ui->setupUi(this);
    setAttribute(Qt::WA_StyledBackground, true);
    buildUi();
}

PatientPage::~PatientPage()
{
    delete ui;
}

void PatientPage::buildUi()
{
    m_model = new PatientModel(this);
    m_proxy = new PatientFilterProxy(this);
    m_proxy->setSourceModel(m_model);

    QTableView *table = ui->patientTable;
    table->setModel(m_proxy);
    table->setSelectionBehavior(QAbstractItemView::SelectRows);
    table->setSelectionMode(QAbstractItemView::SingleSelection);
    table->setEditTriggers(QAbstractItemView::DoubleClicked
                           | QAbstractItemView::EditKeyPressed);
    table->setTextElideMode(Qt::ElideRight);
    table->sortByColumn(m_model->fieldIndex(QStringLiteral("ID")), Qt::AscendingOrder);
    table->horizontalHeader()->setSortIndicatorShown(false);
    table->setItemDelegateForColumn(m_model->sexColumn(), new SexDelegate(this));

    table->verticalHeader()->setDefaultSectionSize(36);
    table->horizontalHeader()->setHighlightSections(false);
    table->horizontalHeader()->setStretchLastSection(false);
    table->horizontalHeader()->setMinimumSectionSize(50);

    struct ColumnWidth {
        const char *field;
        int width;
    };
    const ColumnWidth widths[] = {
        {"ID", 60},          {"NAME", 90},       {"SEX", 60},
        {"ID_CARD", 175},    {"DOB", 105},       {"AGE", 55},
        {"HEIGHT", 80},      {"WEIGHT", 80},     {"MOBILEPHONE", 125},
        {"CREATEDTIMESTAMP", 155}
    };
    for (const ColumnWidth &column : widths) {
        const int index = m_model->fieldIndex(QString::fromLatin1(column.field));
        if (index >= 0) {
            table->setColumnWidth(index, column.width);
        }
    }
    const int createdColumn = m_model->fieldIndex(QStringLiteral("CREATEDTIMESTAMP"));
    if (createdColumn >= 0) {
        table->setColumnHidden(createdColumn, true);
    }

    m_emptyLabel = new QLabel(QStringLiteral("未找到匹配记录"), table->viewport());
    m_emptyLabel->setObjectName(QStringLiteral("emptyLabel"));
    m_emptyLabel->setAlignment(Qt::AlignCenter);
    m_emptyLabel->setAttribute(Qt::WA_TransparentForMouseEvents);
    m_emptyLabel->hide();
    table->viewport()->installEventFilter(this);

    connect(ui->searchEdit, &QLineEdit::textChanged, this, [this](const QString &text) {
        m_proxy->setSearchText(text);
        updateEmptyState();
    });
    connect(ui->searchButton, &QPushButton::clicked, this, [this]() {
        m_proxy->setSearchText(ui->searchEdit->text());
        updateEmptyState();
    });
    connect(ui->addButton, &QPushButton::clicked, this, &PatientPage::addRequested);
    connect(ui->editButton, &QPushButton::clicked, this, &PatientPage::handleEdit);
    connect(ui->deleteButton, &QPushButton::clicked, this, &PatientPage::handleDelete);
    connect(table, &QTableView::doubleClicked, this, &PatientPage::handleDoubleClick);

    updateEmptyState();
    fitColumns();
}

void PatientPage::refresh()
{
    m_model->select();
    updateEmptyState();
    fitColumns();
}

void PatientPage::updateEmptyState()
{
    const bool empty = m_proxy->rowCount() == 0;
    if (empty) {
        m_emptyLabel->setText(m_proxy->searchText().isEmpty()
                                  ? QStringLiteral("暂无患者记录")
                                  : QStringLiteral("未找到匹配记录"));
        positionEmptyLabel();
    }
    m_emptyLabel->setVisible(empty);
}

void PatientPage::positionEmptyLabel()
{
    if (m_emptyLabel) {
        m_emptyLabel->setGeometry(ui->patientTable->viewport()->rect());
    }
}

bool PatientPage::eventFilter(QObject *watched, QEvent *event)
{
    if (watched == ui->patientTable->viewport() && event->type() == QEvent::Resize) {
        positionEmptyLabel();
        fitColumns();
    }
    return QWidget::eventFilter(watched, event);
}

void PatientPage::fitColumns()
{
    const int available = ui->patientTable->viewport()->width();
    if (available <= 0) {
        return;
    }

    struct ColumnWeight {
        const char *field;
        int weight;
    };
    const ColumnWeight weights[] = {
        {"ID", 4},          {"ID_CARD", 16},    {"NAME", 10},
        {"SEX", 5},         {"DOB", 10},        {"HEIGHT", 7},
        {"WEIGHT", 7},      {"MOBILEPHONE", 12}, {"AGE", 5}
    };

    int totalWeight = 0;
    QVector<QPair<int, int>> columns;
    for (const ColumnWeight &column : weights) {
        const int index = m_model->fieldIndex(QString::fromLatin1(column.field));
        if (index >= 0 && !ui->patientTable->isColumnHidden(index)) {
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
        ui->patientTable->setColumnWidth(index, width);
        used += width;
    }
}

int PatientPage::currentPatientId() const
{
    const QModelIndex current = ui->patientTable->currentIndex();
    if (!current.isValid()) {
        return -1;
    }
    const QModelIndex sourceIndex = m_proxy->mapToSource(current);
    return m_model->record(sourceIndex.row()).value(QStringLiteral("ID")).toInt();
}

QSqlRecord PatientPage::currentRecord() const
{
    const QModelIndex current = ui->patientTable->currentIndex();
    if (!current.isValid()) {
        return {};
    }
    const QModelIndex sourceIndex = m_proxy->mapToSource(current);
    return m_model->record(sourceIndex.row());
}

QSqlRecord PatientPage::patientRecord(int id) const
{
    for (int row = 0; row < m_model->rowCount(); ++row) {
        const QSqlRecord record = m_model->record(row);
        if (record.value(QStringLiteral("ID")).toInt() == id) {
            return record;
        }
    }
    return {};
}

PatientModel *PatientPage::model() const
{
    return m_model;
}

void PatientPage::selectPatientById(int id)
{
    for (int row = 0; row < m_model->rowCount(); ++row) {
        if (m_model->record(row).value(QStringLiteral("ID")).toInt() == id) {
            const QModelIndex sourceIndex = m_model->index(row, 0);
            const QModelIndex proxyIndex = m_proxy->mapFromSource(sourceIndex);
            if (proxyIndex.isValid()) {
                ui->patientTable->selectRow(proxyIndex.row());
                ui->patientTable->scrollTo(proxyIndex);
            }
            return;
        }
    }
}

void PatientPage::handleDelete()
{
    const int id = currentPatientId();
    if (id < 0) {
        QMessageBox::information(this, QStringLiteral("提示"),
                                 QStringLiteral("请先在表格中选择要删除的患者。"));
        return;
    }

    const QString name = currentRecord().value(QStringLiteral("NAME")).toString();
    const auto answer = QMessageBox::question(
        this, QStringLiteral("删除确认"),
        QStringLiteral("确定要删除患者“%1”（编号 %2）吗？\n删除后不可恢复。")
            .arg(name)
            .arg(id),
        QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
    if (answer != QMessageBox::Yes) {
        return;
    }

    QString error;
    if (!m_model->deletePatient(id, &error)) {
        QMessageBox::critical(this, QStringLiteral("删除失败"), error);
        refresh();
        return;
    }
    refresh();
}

void PatientPage::handleEdit()
{
    const int id = currentPatientId();
    if (id < 0) {
        QMessageBox::information(this, QStringLiteral("提示"),
                                 QStringLiteral("请先在表格中选择要修改的患者。"));
        return;
    }
    emit editRequested(id);
}

void PatientPage::handleDoubleClick(const QModelIndex &index)
{
    if (index.column() == m_model->sexColumn()) {
        return; // 性别列交给下拉代理直接编辑
    }
    handleEdit();
}
