#include "planteditordialog.h"

#include <QComboBox>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QVBoxLayout>

namespace PlantCare {

namespace {

QDoubleSpinBox *createSpin(const QString &objectName, double minimum, double maximum,
                           double decimals, const QString &suffix, double value, QWidget *parent)
{
    QDoubleSpinBox *spin = new QDoubleSpinBox(parent);
    spin->setObjectName(objectName);
    spin->setDecimals(static_cast<int>(decimals));
    spin->setRange(minimum, maximum);
    spin->setSingleStep(decimals > 0.0 ? 0.5 : 100.0);
    spin->setSuffix(suffix);
    spin->setValue(value);
    spin->setMinimumWidth(110);
    return spin;
}

} // namespace

PlantEditorDialog::PlantEditorDialog(Mode mode, const PlantProfile &profile, QWidget *parent)
    : QDialog(parent)
    , m_mode(mode)
    , m_profile(profile)
{
    if (mode == Mode::Add) {
        setWindowTitle(QStringLiteral("新增植物档案"));
    } else if (mode == Mode::Edit) {
        setWindowTitle(QStringLiteral("编辑植物档案"));
    } else {
        setWindowTitle(QStringLiteral("查看植物档案"));
    }
    setModal(true);
    setMinimumWidth(560);

    QVBoxLayout *root = new QVBoxLayout(this);
    root->setContentsMargins(20, 18, 20, 16);
    root->setSpacing(12);

    QLabel *hint = new QLabel(
        mode == Mode::View
            ? QStringLiteral("只读查看植物档案信息。")
            : QStringLiteral("请填写植物档案。所有范围会在保存时检查上下限与合法范围；保存后写入本地 SQLite 数据库。"),
        this);
    hint->setWordWrap(true);
    hint->setObjectName(QStringLiteral("mutedLabel"));
    root->addWidget(hint);

    QFormLayout *form = new QFormLayout();
    form->setLabelAlignment(Qt::AlignRight | Qt::AlignVCenter);
    form->setHorizontalSpacing(12);
    form->setVerticalSpacing(9);

    m_nameEdit = new QLineEdit(this);
    m_nameEdit->setObjectName(QStringLiteral("plantNameEdit"));
    m_nameEdit->setPlaceholderText(QStringLiteral("例如：龟背竹"));
    m_nameEdit->setText(profile.name);
    form->addRow(QStringLiteral("植物名称"), m_nameEdit);

    m_typeCombo = new QComboBox(this);
    m_typeCombo->setObjectName(QStringLiteral("plantTypeCombo"));
    m_typeCombo->setEditable(true);
    m_typeCombo->addItems(plantTypeSuggestions());
    m_typeCombo->setCurrentText(profile.type.isEmpty() ? plantTypeSuggestions().first() : profile.type);
    form->addRow(QStringLiteral("植物类型"), m_typeCombo);

    QWidget *tempEditor = createRangeEditor(
        QStringLiteral("plantTempMinSpin"), QStringLiteral("plantTempMaxSpin"),
        -40.0, 125.0, 1.0, QStringLiteral(" ℃"),
        profile.tempMin, profile.tempMax, &m_tempMinSpin, &m_tempMaxSpin);
    form->addRow(QStringLiteral("适宜温度范围"), tempEditor);

    QWidget *airEditor = createRangeEditor(
        QStringLiteral("plantAirMinSpin"), QStringLiteral("plantAirMaxSpin"),
        0.0, 100.0, 1.0, QStringLiteral(" %RH"),
        profile.airHumidityMin, profile.airHumidityMax, &m_airMinSpin, &m_airMaxSpin);
    form->addRow(QStringLiteral("适宜空气湿度范围"), airEditor);

    QWidget *soilEditor = createRangeEditor(
        QStringLiteral("plantSoilMinSpin"), QStringLiteral("plantSoilMaxSpin"),
        0.0, 100.0, 1.0, QStringLiteral(" %"),
        profile.soilMoistureMin, profile.soilMoistureMax, &m_soilMinSpin, &m_soilMaxSpin);
    form->addRow(QStringLiteral("土壤湿度目标范围"), soilEditor);

    m_lightCombo = new QComboBox(this);
    m_lightCombo->setObjectName(QStringLiteral("plantLightCombo"));
    m_lightCombo->setEditable(true);
    m_lightCombo->addItems(lightRequirementSuggestions());
    m_lightCombo->setCurrentText(profile.lightRequirement.isEmpty()
                                     ? lightRequirementSuggestions().at(1)
                                     : profile.lightRequirement);
    form->addRow(QStringLiteral("光照需求"), m_lightCombo);

    m_notesEdit = new QPlainTextEdit(this);
    m_notesEdit->setObjectName(QStringLiteral("plantNotesEdit"));
    m_notesEdit->setPlaceholderText(QStringLiteral("可选：浇水习惯、摆放位置等"));
    m_notesEdit->setPlainText(profile.notes);
    m_notesEdit->setFixedHeight(86);
    form->addRow(QStringLiteral("备注"), m_notesEdit);

    root->addLayout(form);

    m_errorLabel = new QLabel(this);
    m_errorLabel->setObjectName(QStringLiteral("plantDialogErrorLabel"));
    m_errorLabel->setWordWrap(true);
    m_errorLabel->setStyleSheet(QStringLiteral("color:#b91c1c;"));
    m_errorLabel->setVisible(false);
    root->addWidget(m_errorLabel);

    QDialogButtonBox *buttonBox = nullptr;
    if (mode == Mode::View) {
        buttonBox = new QDialogButtonBox(QDialogButtonBox::Close, this);
        connect(buttonBox, &QDialogButtonBox::rejected, this, &QDialog::reject);
        m_nameEdit->setReadOnly(true);
        m_typeCombo->setEnabled(false);
        m_tempMinSpin->setEnabled(false);
        m_tempMaxSpin->setEnabled(false);
        m_airMinSpin->setEnabled(false);
        m_airMaxSpin->setEnabled(false);
        m_soilMinSpin->setEnabled(false);
        m_soilMaxSpin->setEnabled(false);
        m_lightCombo->setEnabled(false);
        m_notesEdit->setReadOnly(true);
    } else {
        buttonBox = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
        buttonBox->button(QDialogButtonBox::Ok)->setText(
            mode == Mode::Add ? QStringLiteral("新增") : QStringLiteral("保存"));
        buttonBox->button(QDialogButtonBox::Cancel)->setText(QStringLiteral("取消"));
        connect(buttonBox, &QDialogButtonBox::accepted, this, &PlantEditorDialog::accept);
        connect(buttonBox, &QDialogButtonBox::rejected, this, &QDialog::reject);
    }
    root->addWidget(buttonBox);
}

QWidget *PlantEditorDialog::createRangeEditor(const QString &minObjectName,
                                             const QString &maxObjectName,
                                             double minimum, double maximum, double decimals,
                                             const QString &suffix,
                                             double defaultMin, double defaultMax,
                                             QDoubleSpinBox **minSpin, QDoubleSpinBox **maxSpin)
{
    QWidget *container = new QWidget(this);
    QHBoxLayout *layout = new QHBoxLayout(container);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(8);
    *minSpin = createSpin(minObjectName, minimum, maximum, decimals, suffix, defaultMin, container);
    *maxSpin = createSpin(maxObjectName, minimum, maximum, decimals, suffix, defaultMax, container);
    layout->addWidget(*minSpin);
    QLabel *separator = new QLabel(QStringLiteral("至"), container);
    layout->addWidget(separator);
    layout->addWidget(*maxSpin);
    layout->addStretch();
    return container;
}

QString PlantEditorDialog::errorText() const
{
    return m_errorLabel->text();
}

void PlantEditorDialog::accept()
{
    if (m_mode == Mode::View) {
        QDialog::accept();
        return;
    }

    PlantProfile candidate;
    candidate.name = m_nameEdit->text().trimmed();
    candidate.type = m_typeCombo->currentText().trimmed();
    candidate.tempMin = m_tempMinSpin->value();
    candidate.tempMax = m_tempMaxSpin->value();
    candidate.airHumidityMin = m_airMinSpin->value();
    candidate.airHumidityMax = m_airMaxSpin->value();
    candidate.soilMoistureMin = m_soilMinSpin->value();
    candidate.soilMoistureMax = m_soilMaxSpin->value();
    candidate.lightRequirement = m_lightCombo->currentText().trimmed();
    candidate.notes = m_notesEdit->toPlainText().trimmed();

    const QString error = validatePlantProfile(candidate);
    if (!error.isEmpty()) {
        m_errorLabel->setText(error);
        m_errorLabel->setVisible(true);
        return;
    }
    m_errorLabel->clear();
    m_errorLabel->setVisible(false);
    m_profile = candidate;
    QDialog::accept();
}

} // namespace PlantCare
