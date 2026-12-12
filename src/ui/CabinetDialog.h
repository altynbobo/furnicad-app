#pragma once
// Диалог параметров корпуса (генератор модуля).

#include "core/CabinetBuilder.h"

#include <QDialog>

class QLineEdit;
class QDoubleSpinBox;
class QSpinBox;
class QComboBox;
class QCheckBox;

class CabinetDialog : public QDialog {
    Q_OBJECT
public:
    CabinetDialog(const fc::Library& lib, const fc::CabinetParams& initial, QWidget* parent = nullptr);
    fc::CabinetParams params() const;

private:
    QLineEdit* m_name;
    QDoubleSpinBox *m_w, *m_h, *m_d, *m_legs, *m_x, *m_y, *m_z;
    QSpinBox *m_shelves, *m_doors;
    QComboBox *m_carcass, *m_back, *m_facade, *m_carcassEdge, *m_facadeEdge;
    QCheckBox* m_hasBack;
};
