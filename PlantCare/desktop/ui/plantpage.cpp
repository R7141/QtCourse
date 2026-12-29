#include "uiscale.h"
#include "plantpage.h"

#include "planteditordialog.h"
#include "../models/plantprofilemodel.h"

#include <QFrame>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QMessageBox>
#include <QPushButton>
#include <QTableView>
#include <QVBoxLayout>

namespace PlantCare {

PlantPage::PlantPage(PlantProfileModel *model, QWidget *parent)
    : QWidget(parent)
    , m_model(model)
{
    setObjectName(QStringLiteral("plantPage"));
    QVBoxLayout *root = new QVBoxLayout(this);
    root->setContentsMargins(UiScale::px(24), UiScale::px(20), UiScale::px(24), UiScale::px(20));
    root->setSpacing(UiScale::px(12));

    QLabel *title = new QLabel(QStringLiteral("植物管理"), this);
    title->setObjectName(QStringLiteral("pageTitle"));
    QLabel *subtitle = new QLabel(
        QStringLiteral("维护基础植物档案：植物名称、类型、适宜温度/空气湿度范围、土壤湿度目标范围、光照需求与备注。"
                       "新增、编辑和删除会同步写入本地 SQLite 数据库，应用重启后自动加载。"), this);
    subtitle->setObjectName(QStringLiteral("pageSubtitle"));
    subtitle->setWordWrap(true);
    root->addWidget(title);
    root->addWidget(subtitle);

    QFrame *card = new QFrame(this);
    card->setObjectName(QStringLiteral("card"));
    QVBoxLayout *cardLayout = new QVBoxLayout(card);
    cardLayout->setContentsMargins(UiScale::px(16), UiScale::px(12), UiScale::px(16), UiScale::px(14));
    cardLayout->setSpacing(UiScale::px(10));

    QHBoxLayout *toolbar = new QHBoxLayout();
    toolbar->setSpacing(UiScale::px(8));
    m_addButton = new QPushButton(QStringLiteral("新增植物"), card);
    m_addButton->setObjectName(QStringLiteral("addPlantButton"));
    m_addButton->setProperty("primary", true);
    m_addButton->setCursor(Qt::PointingHandCursor);
    m_editButton = new QPushButton(QStringLiteral("编辑"), card);
    m_editButton->setObjectName(QStringLiteral("editPlantButton"));
    m_deleteButton = new QPushButton(QStringLiteral("删除"), card);
    m_deleteButton->setObjectName(QStringLiteral("deletePlantButton"));
    m_viewButton = new QPushButton(QStringLiteral("查看"), card);
    m_viewButton->setObjectName(QStringLiteral("viewPlantButton"));
    for (QPushButton *button : {m_editButton, m_deleteButton, m_viewButton}) {
        button->setCursor(Qt::PointingHandCursor);
    }
    m_countLabel = new QLabel(QStringLiteral("共 0 份植物档案"), card);
    m_countLabel->setObjectName(QStringLiteral("plantCountLabel"));
    m_countLabel->setProperty("role", QStringLiteral("mutedLabel"));

    toolbar->addWidget(m_addButton);
    toolbar->addWidget(m_editButton);
    toolbar->addWidget(m_viewButton);
    toolbar->addWidget(m_deleteButton);
    toolbar->addStretch();
    toolbar->addWidget(m_countLabel);
    cardLayout->addLayout(toolbar);

    m_emptyLabel = new QLabel(
        QStringLiteral("暂无植物档案。点击“新增植物”创建第一条记录。"), card);
    m_emptyLabel->setObjectName(QStringLiteral("plantEmptyLabel"));
    m_emptyLabel->setProperty("role", QStringLiteral("emptyHint"));
    m_emptyLabel->setAlignment(Qt::AlignCenter);
    m_emptyLabel->setMinimumHeight(UiScale::px(80));
    cardLayout->addWidget(m_emptyLabel);

    m_tableView = new QTableView(card);
    m_tableView->setObjectName(QStringLiteral("plantTableView"));
    m_tableView->setModel(m_model);
    m_tableView->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_tableView->setSelectionMode(QAbstractItemView::SingleSelection);
    m_tableView->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_tableView->setAlternatingRowColors(true);
    m_tableView->verticalHeader()->setVisible(false);
    m_tableView->verticalHeader()->setDefaultSectionSize(UiScale::px(34));
    m_tableView->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    m_tableView->horizontalHeader()->setHighlightSections(false);
    m_tableView->setShowGrid(false);
    m_tableView->setMinimumHeight(UiScale::px(220));
    cardLayout->addWidget(m_tableView, 1);

    QLabel *boundaryNote = new QLabel(
        QStringLiteral("说明：植物档案中的土壤湿度目标范围仅用于后续养护配置；当前没有真实土壤湿度传感器，"
                       "也没有真实水泵。自动灌溉逻辑不在本阶段实现，未来判断依据只能是 soil_moisture，"
                       "不得将 air_humidity 当作土壤湿度。"), card);
    boundaryNote->setWordWrap(true);
    boundaryNote->setObjectName(QStringLiteral("mutedLabel"));
    cardLayout->addWidget(boundaryNote);

    root->addWidget(card, 1);

    connect(m_addButton, &QPushButton::clicked, this, &PlantPage::onAddClicked);
    connect(m_editButton, &QPushButton::clicked, this, &PlantPage::onEditClicked);
    connect(m_deleteButton, &QPushButton::clicked, this, &PlantPage::onDeleteClicked);
    connect(m_viewButton, &QPushButton::clicked, this, &PlantPage::onViewClicked);
    connect(m_tableView, &QTableView::doubleClicked, this, [this](const QModelIndex &) {
        onEditClicked();
    });
    connect(m_tableView->selectionModel(), &QItemSelectionModel::selectionChanged,
            this, [this]() { updateActionState(); });
    connect(m_model, &QAbstractItemModel::rowsInserted, this, [this]() {
        updateEmptyState();
    });
    connect(m_model, &QAbstractItemModel::rowsRemoved, this, [this]() {
        updateEmptyState();
    });
    connect(m_model, &QAbstractItemModel::modelReset, this, [this]() {
        updateEmptyState();
    });

    updateEmptyState();
}

int PlantPage::selectedRow() const
{
    if (m_tableView->selectionModel() == nullptr) {
        return -1;
    }
    const QModelIndexList rows = m_tableView->selectionModel()->selectedRows();
    if (!rows.isEmpty()) {
        return rows.first().row();
    }
    const QModelIndex current = m_tableView->currentIndex();
    return current.isValid() ? current.row() : -1;
}

void PlantPage::updateActionState()
{
    const bool hasSelection = selectedRow() >= 0;
    m_editButton->setEnabled(hasSelection);
    m_deleteButton->setEnabled(hasSelection);
    m_viewButton->setEnabled(hasSelection);
}

void PlantPage::updateEmptyState()
{
    const int count = m_model->rowCount();
    m_emptyLabel->setVisible(count == 0);
    m_tableView->setVisible(count > 0);
    m_countLabel->setText(QStringLiteral("共 %1 份植物档案").arg(count));
    updateActionState();
    emit plantCountChanged(count);
}

void PlantPage::onAddClicked()
{
    PlantEditorDialog dialog(PlantEditorDialog::Mode::Add, PlantProfile(), this);
    if (dialog.exec() != QDialog::Accepted) {
        return;
    }
    QString error;
    if (!m_model->addPlant(dialog.profile(), &error)) {
        const QString message = error.isEmpty()
            ? QStringLiteral("新增植物档案失败") : error;
        emit databaseError(QStringLiteral("新增植物档案失败：%1").arg(message));
        QMessageBox::warning(this, QStringLiteral("新增失败"), message);
        return;
    }
    const int row = m_model->rowCount() - 1;
    m_tableView->selectRow(row);
}

void PlantPage::onEditClicked()
{
    const int row = selectedRow();
    if (row < 0) {
        QMessageBox::information(this, QStringLiteral("提示"),
                                 QStringLiteral("请先选择一条植物档案。"));
        return;
    }
    PlantEditorDialog dialog(PlantEditorDialog::Mode::Edit, m_model->plantAt(row), this);
    if (dialog.exec() != QDialog::Accepted) {
        return;
    }
    QString error;
    if (!m_model->updatePlant(row, dialog.profile(), &error)) {
        const QString message = error.isEmpty()
            ? QStringLiteral("保存植物档案失败") : error;
        emit databaseError(QStringLiteral("更新植物档案失败：%1").arg(message));
        QMessageBox::warning(this, QStringLiteral("保存失败"), message);
        return;
    }
    m_tableView->selectRow(row);
}

void PlantPage::onDeleteClicked()
{
    const int row = selectedRow();
    if (row < 0) {
        QMessageBox::information(this, QStringLiteral("提示"),
                                 QStringLiteral("请先选择一条植物档案。"));
        return;
    }
    const PlantProfile plant = m_model->plantAt(row);
    const QMessageBox::StandardButton answer = QMessageBox::question(
        this, QStringLiteral("删除植物档案"),
        QStringLiteral("确定删除“%1”吗？该档案会同时从本地数据库删除，且无法撤销。").arg(plant.name),
        QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
    if (answer == QMessageBox::Yes) {
        QString error;
        if (!m_model->removePlant(row, &error)) {
            const QString message = error.isEmpty()
                ? QStringLiteral("删除植物档案失败") : error;
            emit databaseError(QStringLiteral("删除植物档案失败：%1").arg(message));
            QMessageBox::warning(this, QStringLiteral("删除失败"), message);
        }
    }
}

void PlantPage::onViewClicked()
{
    const int row = selectedRow();
    if (row < 0) {
        QMessageBox::information(this, QStringLiteral("提示"),
                                 QStringLiteral("请先选择一条植物档案。"));
        return;
    }
    PlantEditorDialog dialog(PlantEditorDialog::Mode::View, m_model->plantAt(row), this);
    dialog.exec();
}

} // namespace PlantCare
