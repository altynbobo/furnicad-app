#pragma once
// Импорт прайса фурнитуры (xlsx/csv): предпросмотр, выбор колонок, слияние в библиотеку.

#include "core/PriceImport.h"

#include <QDialog>

class QTableWidget;
class QComboBox;
class QSpinBox;
class QDoubleSpinBox;
class QCheckBox;
class QLabel;

class PriceImportDialog : public QDialog {
    Q_OBJECT
public:
    PriceImportDialog(const fc::Library& lib, QWidget* parent = nullptr);
    fc::Library library() const { return m_lib; }
    bool openFile(const QString& path);

private:
    void fillColumns();
    void updatePreview();
    fc::PriceMapping mapping() const;
    void apply();

    fc::Library m_lib;
    fc::Table m_table;
    QLabel* m_file;
    QTableWidget* m_preview;
    QSpinBox* m_header;
    QComboBox *m_article, *m_name, *m_unit, *m_price;
    QCheckBox* m_addNew;
    QDoubleSpinBox* m_mult;
    QLabel* m_status;
    class QPushButton* m_ok;
};
