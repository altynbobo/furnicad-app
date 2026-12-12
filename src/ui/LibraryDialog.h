#pragma once
// Редактор библиотеки цеха: плиты, кромка, присадка, фурнитура, настройки.
// Двойной щелчок по ячейке «Цвет» — выбор цвета, по «Текстура» — выбор файла изображения.

#include "core/Library.h"

#include <QDialog>

class QTableWidget;
class QLineEdit;
class QDoubleSpinBox;

class LibraryDialog : public QDialog {
    Q_OBJECT
public:
    explicit LibraryDialog(const fc::Library& lib, QWidget* parent = nullptr);
    fc::Library library() const;

private:
    QTableWidget* makeTable(const QStringList& headers);
    void fill();
    void fillHardware(const QVector<fc::HardwareItem>& items);
    void setHwModel(int row, const QString& model);

    fc::Library m_src;
    QTableWidget* m_mat;
    QTableWidget* m_edge;
    QTableWidget* m_drill;
    QTableWidget* m_hw;
    QLineEdit* m_currency;
    QDoubleSpinBox* m_kerf;
    QDoubleSpinBox* m_overhang;
    QDoubleSpinBox* m_cutPrice;
    QDoubleSpinBox* m_edgingPrice;
    QDoubleSpinBox* m_markup;
};
