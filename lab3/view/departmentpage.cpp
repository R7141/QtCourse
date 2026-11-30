#include "departmentpage.h"
#include "ui_departmentpage.h"

#include "model/departmentmodel.h"
#include "view/departmentdialog.h"

#include <QDialog>
#include <QHeaderView>
#include <QLabel>
#include <QMessageBox>
#include <QSortFilterProxyModel>
#include <QSqlRecord>
#include <QTableView>

DepartmentPage::DepartmentPage(QWidget *parent)
    : QWidget(parent)
    , ui(new Ui::DepartmentPage)
{
    ui->setupUi(this);
    setAttribute(Qt::WA_StyledBackground, true);
    buildUi();
}

DepartmentPage::~DepartmentPage()
{
    delete ui;
}

void DepartmentPage::buildUi()
{
    m_model = new DepartmentModel(this);
    m_proxy = new QSortFilterProxyModel(this);
    m_proxy->setSourceModel(m_model);
    m_proxy->setFilterKeyColumn(-1);
    m_proxy->setFilterCaseSensitivity(Qt::CaseInsensitive);
    m_proxy->setDynamicSortFilter(true);

    QTableView *table = ui->departmentTable;
    table->setModel(m_proxy);
    table->setSelectionBehavior(QAbstractItemView::SelectRows);
    table->setSelectionMode(QAbstractItemView::SingleSelection);
    table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    table->sortByColumn(0, Qt::AscendingOrder);
    table->horizontalHeader()->setSortIndicatorShown(false);
    table->verticalHeader()->setDefaultSectionSize(36);
    table->horizontalHeader()->setHighlightSections(false);
    table->horizontalHeader()->setStretchLastSection(true);
    table->horizontalHeader()->setMinimumSectionSize(60);
    table->setColumnWidth(0, 80);
    table->setColumnWidth(1, 280);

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
    connect(ui->addButton, &QPushButton::clicked, this, &DepartmentPage::handleAdd);
    connect(ui->editButton, &QPushButton::clicked, this, &DepartmentPage::handleEdit);
    connect(ui->deleteButton, &QPushButton::clicked, this, &DepartmentPage::handleDelete);
    connect(table, &QTableView::doubleClicked, this, &DepartmentPage::handleDoubleClick);

    updateEmptyState();
}

void DepartmentPage::refresh()
{
    m_model->refresh();
    updateEmptyState();
}

void DepartmentPage::updateEmptyState()
{
    const bool empty = m_proxy->rowCount() == 0;
    if (empty) {
        m_emptyLabel->setText(ui->searchEdit->text().trimmed().isEmpty()
                                  ? QStringLiteral("暂无科室记录")
                                  : QStringLiteral("未找到匹配记录"));
        positionEmptyLabel();
    }
    m_emptyLabel->setVisible(empty);
}

void DepartmentPage::positionEmptyLabel()
{
    if (m_emptyLabel) {
        m_emptyLabel->setGeometry(ui->departmentTable->viewport()->rect());
    }
}

bool DepartmentPage::eventFilter(QObject *watched, QEvent *event)
{
    if (watched == ui->departmentTable->viewport() && event->type() == QEvent::Resize) {
        positionEmptyLabel();
    }
    return QWidget::eventFilter(watched, event);
}

int DepartmentPage::currentId() const
{
    const QModelIndex current = ui->departmentTable->currentIndex();
    if (!current.isValid()) {
        return -1;
    }
    const QModelIndex source = m_proxy->mapToSource(current);
    return m_model->record(source.row()).value(QStringLiteral("ID")).toInt();
}

QString DepartmentPage::currentName() const
{
    const QModelIndex current = ui->departmentTable->currentIndex();
    if (!current.isValid()) {
        return {};
    }
    const QModelIndex source = m_proxy->mapToSource(current);
    return m_model->record(source.row()).value(QStringLiteral("NAME")).toString();
}

void DepartmentPage::selectById(int id)
{
    for (int row = 0; row < m_model->rowCount(); ++row) {
        if (m_model->record(row).value(QStringLiteral("ID")).toInt() == id) {
            const QModelIndex proxyIndex = m_proxy->mapFromSource(m_model->index(row, 0));
            if (proxyIndex.isValid()) {
                ui->departmentTable->selectRow(proxyIndex.row());
                ui->departmentTable->scrollTo(proxyIndex);
            }
            return;
        }
    }
}

void DepartmentPage::handleAdd()
{
    DepartmentDialog dialog(m_model, -1, QString(), this);
    if (dialog.exec() != QDialog::Accepted) {
        return;
    }

    QString error;
    int newId = -1;
    if (!m_model->addDepartment(dialog.name(), &newId, &error)) {
        QMessageBox::critical(this, QStringLiteral("新增失败"), error);
        return;
    }
    refresh();
    selectById(newId);
}

void DepartmentPage::handleEdit()
{
    const int id = currentId();
    if (id < 0) {
        QMessageBox::information(this, QStringLiteral("提示"),
                                 QStringLiteral("请先在表格中选择要修改的科室。"));
        return;
    }

    DepartmentDialog dialog(m_model, id, currentName(), this);
    if (dialog.exec() != QDialog::Accepted) {
        return;
    }

    QString error;
    if (!m_model->updateDepartment(id, dialog.name(), &error)) {
        QMessageBox::critical(this, QStringLiteral("修改失败"), error);
        return;
    }
    refresh();
    selectById(id);
}

void DepartmentPage::handleDelete()
{
    const int id = currentId();
    if (id < 0) {
        QMessageBox::information(this, QStringLiteral("提示"),
                                 QStringLiteral("请先在表格中选择要删除的科室。"));
        return;
    }
    const QString name = currentName();
    const auto answer = QMessageBox::question(
        this, QStringLiteral("删除确认"),
        QStringLiteral("确定要删除科室“%1”吗？").arg(name),
        QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
    if (answer != QMessageBox::Yes) {
        return;
    }

    QString error;
    if (!m_model->deleteDepartment(id, &error)) {
        QMessageBox::warning(this, QStringLiteral("无法删除"), error);
        return;
    }
    refresh();
}

void DepartmentPage::handleDoubleClick(const QModelIndex &)
{
    handleEdit();
}
