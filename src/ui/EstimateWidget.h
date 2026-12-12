#pragma once
#include "core/Estimate.h"

#include <QWidget>

class QTableWidget;
class QLabel;

class EstimateWidget : public QWidget {
    Q_OBJECT
public:
    explicit EstimateWidget(QWidget* parent = nullptr);
    void setData(const fc::EstimateResult& r, const fc::Project* pr, const fc::Library* lib);

public slots:
    void exportCsv();
    void exportPdf();

signals:
    void recalcRequested();

private:
    fc::EstimateResult m_res;
    const fc::Project* m_pr = nullptr;
    const fc::Library* m_lib = nullptr;
    QTableWidget* m_table;
    QLabel* m_total;
    QLabel* m_warn;
};
