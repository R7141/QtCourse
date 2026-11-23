#include "patientpage.h"
#include "ui_patientpage.h"

#include <QHeaderView>
#include <QLabel>
#include <QMessageBox>
#include <QSortFilterProxyModel>
#include <QStandardItemModel>
#include <QTableView>

namespace {

void appendDemoRow(QStandardItemModel *model, const QStringList &values)
{
    QList<QStandardItem *> items;
    for (const QString &value : values) {
        auto *item = new QStandardItem(value);
        item->setTextAlignment(Qt::AlignCenter);
        items.append(item);
    }
    model->appendRow(items);
}

} // namespace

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
    m_model = new QStandardItemModel(this);
    m_model->setHorizontalHeaderLabels({
        QStringLiteral("编号"), QStringLiteral("身份证号"), QStringLiteral("姓名"),
        QStringLiteral("性别"), QStringLiteral("出生日期"), QStringLiteral("身高(cm)"),
        QStringLiteral("体重(kg)"), QStringLiteral("手机号"), QStringLiteral("年龄"),
        QStringLiteral("创建时间")
    });

    appendDemoRow(m_model, {"1", "441900198503120011", "张伟", "男", "1985-03-12",
                            "175.0", "70.5", "13800138001", "41",
                            "2026-11-23 20:39:30"});
    appendDemoRow(m_model, {"2", "441900199207080022", "李娜", "女", "1992-07-08",
                            "162.0", "52.0", "13900139002", "34",
                            "2026-11-23 20:39:30"});
    appendDemoRow(m_model, {"3", "441900197811300033", "王强", "男", "1978-11-30",
                            "170.0", "78.0", "13700137003", "47",
                            "2026-11-23 20:39:30"});
    appendDemoRow(m_model, {"4", "441900200105190044", "陈静", "女", "2001-05-19",
                            "165.0", "55.5", "13600136004", "25",
                            "2026-11-23 20:39:30"});
    appendDemoRow(m_model, {"5", "441900196909020055", "刘洋", "男", "1969-09-02",
                            "168.0", "65.0", "13500135005", "57",
                            "2026-11-23 20:39:30"});
    appendDemoRow(m_model, {"6", "441900199812250066", "赵敏", "女", "1998-12-25",
                            "158.0", "48.0", "13400134006", "27",
                            "2026-11-23 20:39:30"});
    appendDemoRow(m_model, {"7", "441900199002140077", "孙磊", "男", "1990-02-14",
                            "180.0", "82.0", "13300133007", "36",
                            "2026-11-23 20:39:30"});
    appendDemoRow(m_model, {"8", "441900200506060088", "周婷", "女", "2005-06-06",
                            "160.0", "50.0", "13200132008", "21",
                            "2026-11-23 20:39:30"});

    m_proxy = new QSortFilterProxyModel(this);
    m_proxy->setSourceModel(m_model);
    m_proxy->setFilterKeyColumn(-1);
    m_proxy->setFilterCaseSensitivity(Qt::CaseInsensitive);

    QTableView *table = ui->patientTable;
    table->setModel(m_proxy);
    table->setSelectionBehavior(QAbstractItemView::SelectRows);
    table->setSelectionMode(QAbstractItemView::SingleSelection);
    table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    table->sortByColumn(0, Qt::AscendingOrder);
    table->horizontalHeader()->setSortIndicatorShown(false);
    table->verticalHeader()->setDefaultSectionSize(36);
    table->horizontalHeader()->setHighlightSections(false);
    table->horizontalHeader()->setStretchLastSection(true);
    table->horizontalHeader()->setMinimumSectionSize(50);

    const int widths[] = {60, 175, 90, 60, 105, 80, 80, 125, 55, 155};
    for (int i = 0; i < 10; ++i) {
        table->setColumnWidth(i, widths[i]);
    }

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
    connect(ui->addButton, &QPushButton::clicked, this, &PatientPage::addRequested);
    connect(ui->editButton, &QPushButton::clicked, this, &PatientPage::handleEdit);
    connect(ui->deleteButton, &QPushButton::clicked, this, &PatientPage::handleDelete);
    connect(table, &QTableView::doubleClicked, this, &PatientPage::handleDoubleClick);

    updateEmptyState();
}

void PatientPage::refresh()
{
    updateEmptyState();
}

void PatientPage::updateEmptyState()
{
    const bool empty = m_proxy->rowCount() == 0;
    if (empty) {
        m_emptyLabel->setText(ui->searchEdit->text().trimmed().isEmpty()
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
    }
    return QWidget::eventFilter(watched, event);
}

int PatientPage::currentPatientId() const
{
    const QModelIndex current = ui->patientTable->currentIndex();
    if (!current.isValid()) {
        return -1;
    }
    const QModelIndex source = m_proxy->mapToSource(current);
    return m_model->item(source.row(), 0)->text().toInt();
}

void PatientPage::handleDelete()
{
    const int id = currentPatientId();
    if (id < 0) {
        QMessageBox::information(this, QStringLiteral("提示"),
                                 QStringLiteral("请先在表格中选择要删除的患者。"));
        return;
    }
    const QModelIndex current = ui->patientTable->currentIndex();
    const QModelIndex source = m_proxy->mapToSource(current);
    const QString name = m_model->item(source.row(), 2)->text();

    const auto answer = QMessageBox::question(
        this, QStringLiteral("删除确认"),
        QStringLiteral("确定要删除患者“%1”吗？\n删除后不可恢复。").arg(name),
        QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
    if (answer != QMessageBox::Yes) {
        return;
    }

    m_model->removeRow(source.row());
    updateEmptyState();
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
    if (index.column() == 3) {
        return;
    }
    handleEdit();
}
