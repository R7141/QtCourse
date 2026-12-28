#ifndef PLANCARE_PLANT_EDITOR_DIALOG_H
#define PLANCARE_PLANT_EDITOR_DIALOG_H

#include "../models/plantprofile.h"

#include <QDialog>

class QComboBox;
class QDoubleSpinBox;
class QLabel;
class QLineEdit;
class QPlainTextEdit;

namespace PlantCare {

class PlantEditorDialog : public QDialog
{
    Q_OBJECT
public:
    enum class Mode {
        Add,
        Edit,
        View
    };

    explicit PlantEditorDialog(Mode mode, const PlantProfile &profile = PlantProfile(),
                               QWidget *parent = nullptr);

    PlantProfile profile() const { return m_profile; }
    QString errorText() const;

    void accept() override;

private:
    QWidget *createRangeEditor(const QString &minObjectName, const QString &maxObjectName,
                               double minimum, double maximum, double decimals,
                               const QString &suffix, double defaultMin, double defaultMax,
                               QDoubleSpinBox **minSpin, QDoubleSpinBox **maxSpin);

    Mode m_mode;
    PlantProfile m_profile;

    QLineEdit *m_nameEdit = nullptr;
    QComboBox *m_typeCombo = nullptr;
    QDoubleSpinBox *m_tempMinSpin = nullptr;
    QDoubleSpinBox *m_tempMaxSpin = nullptr;
    QDoubleSpinBox *m_airMinSpin = nullptr;
    QDoubleSpinBox *m_airMaxSpin = nullptr;
    QDoubleSpinBox *m_soilMinSpin = nullptr;
    QDoubleSpinBox *m_soilMaxSpin = nullptr;
    QComboBox *m_lightCombo = nullptr;
    QPlainTextEdit *m_notesEdit = nullptr;
    QLabel *m_errorLabel = nullptr;
};

} // namespace PlantCare

#endif // PLANCARE_PLANT_EDITOR_DIALOG_H
