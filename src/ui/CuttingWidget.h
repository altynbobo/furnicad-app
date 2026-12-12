#pragma once
// Карты раскроя: список листов, чертёж выбранного листа, экспорт в PDF.

#include "core/Nesting.h"

#include <QWidget>

class QListWidget;
class QLabel;
class QPainter;

class SheetView : public QWidget {
    Q_OBJECT
public:
    explicit SheetView(QWidget* parent = nullptr) : QWidget(parent) { setMinimumSize(400, 260); }
    void setSheet(const fc::SheetLayout* s, const fc::Library* lib) { m_sheet = s; m_lib = lib; update(); }

protected:
    void paintEvent(QPaintEvent*) override;

private:
    const fc::SheetLayout* m_sheet = nullptr;
    const fc::Library* m_lib = nullptr;
};

// Рисует лист в прямоугольник target (используется и на экране, и в PDF)
void paintSheet(QPainter& p, const QRectF& target, const fc::SheetLayout& s, const fc::Library& lib);

class CuttingWidget : public QWidget {
    Q_OBJECT
public:
    explicit CuttingWidget(QWidget* parent = nullptr);
    void setData(const fc::NestingResult& r, const fc::Project* pr, const fc::Library* lib);

public slots:
    void exportPdf();

signals:
    void recalcRequested();

private:
    fc::NestingResult m_res;
    const fc::Project* m_pr = nullptr;
    const fc::Library* m_lib = nullptr;
    QListWidget* m_list;
    SheetView* m_view;
    QLabel* m_summary;
};
