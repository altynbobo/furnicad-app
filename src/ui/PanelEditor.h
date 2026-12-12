#pragma once
// Свойства выбранной детали: размеры и положение — формулы (число или «W - 2*t»),
// материал, кромка по сторонам, присадка (координаты отверстий — тоже формулы).

#include "core/Project.h"

#include <QWidget>
#include <array>

class QLineEdit;
class QComboBox;
class QCheckBox;
class QTableWidget;
class QLabel;

class PanelEditor : public QWidget {
    Q_OBJECT
public:
    explicit PanelEditor(QWidget* parent = nullptr);

    void setLibrary(const fc::Library* lib);  // перезаполнить списки материалов
    void setProject(const fc::Project* pr);   // список модулей
    void setPanel(const fc::Panel* p);        // nullptr — ничего не выбрано
    void updateValues(const fc::Panel& p);    // обновить вычисленные значения без перестройки полей
    QUuid panelId() const { return m_has ? m_panel.id : QUuid(); }

signals:
    void panelEdited(const fc::Panel& p);

private:
    struct ExprField {
        QLineEdit* edit;
        QLabel* value;
    };
    ExprField makeExprField(QWidget** container);
    void load();
    void commit();
    void updateInfo();
    void fillModules();
    QComboBox* makeDrillTypeCombo(const QString& current);
    QComboBox* makeFaceCombo(int face);
    void addDrillRow(const fc::Drill& d);

    const fc::Library* m_lib = nullptr;
    const fc::Project* m_pr = nullptr;
    fc::Panel m_panel;
    bool m_has = false;
    bool m_loading = false;

    QLabel* m_info;
    QLineEdit* m_name;
    QComboBox* m_module;
    QComboBox* m_orient;
    ExprField m_length, m_width;
    ExprField m_pos[3];
    QComboBox* m_material;
    std::array<QComboBox*, 4> m_edges;
    QCheckBox* m_grain;
    QTableWidget* m_drills;
    QWidget* m_body;
};
