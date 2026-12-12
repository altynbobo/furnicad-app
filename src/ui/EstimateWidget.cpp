#include "ui/EstimateWidget.h"

#include <QFile>
#include <QFileDialog>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QMessageBox>
#include <QPdfWriter>
#include <QPushButton>
#include <QTableWidget>
#include <QTextDocument>
#include <QVBoxLayout>

using namespace fc;

static QString fmt(double v)
{
    return QLocale(QLocale::Russian).toString(v, 'f', 2);
}

EstimateWidget::EstimateWidget(QWidget* parent) : QWidget(parent)
{
    auto* lay = new QVBoxLayout(this);
    auto* top = new QHBoxLayout;
    auto* recalc = new QPushButton("Пересчитать");
    auto* csv = new QPushButton("Экспорт CSV (Excel)…");
    auto* pdf = new QPushButton("Экспорт PDF…");
    top->addWidget(recalc);
    top->addStretch();
    top->addWidget(csv);
    top->addWidget(pdf);
    lay->addLayout(top);

    m_table = new QTableWidget(0, 6);
    m_table->setHorizontalHeaderLabels({"Раздел", "Наименование", "Ед.", "Кол-во", "Цена", "Сумма"});
    m_table->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Stretch);
    m_table->verticalHeader()->hide();
    m_table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_table->setAlternatingRowColors(true);
    lay->addWidget(m_table);

    m_total = new QLabel;
    m_total->setStyleSheet("font-size: 15px;");
    m_total->setTextFormat(Qt::RichText);
    lay->addWidget(m_total);
    m_warn = new QLabel;
    m_warn->setStyleSheet("color: #b04000;");
    m_warn->setWordWrap(true);
    lay->addWidget(m_warn);

    connect(recalc, &QPushButton::clicked, this, &EstimateWidget::recalcRequested);
    connect(csv, &QPushButton::clicked, this, &EstimateWidget::exportCsv);
    connect(pdf, &QPushButton::clicked, this, &EstimateWidget::exportPdf);
}

void EstimateWidget::setData(const EstimateResult& r, const Project* pr, const Library* lib)
{
    m_res = r;
    m_pr = pr;
    m_lib = lib;
    m_table->setRowCount(r.lines.size());
    for (int i = 0; i < r.lines.size(); ++i) {
        const auto& l = r.lines[i];
        auto right = [](const QString& s) {
            auto* it = new QTableWidgetItem(s);
            it->setTextAlignment(Qt::AlignRight | Qt::AlignVCenter);
            return it;
        };
        m_table->setItem(i, 0, new QTableWidgetItem(l.section));
        m_table->setItem(i, 1, new QTableWidgetItem(l.name));
        m_table->setItem(i, 2, new QTableWidgetItem(l.unit));
        m_table->setItem(i, 3, right(QLocale(QLocale::Russian).toString(l.qty, 'g', 10)));
        m_table->setItem(i, 4, right(fmt(l.price)));
        m_table->setItem(i, 5, right(fmt(l.sum())));
    }
    m_table->resizeColumnToContents(0);
    const QString cur = lib->settings.currency.toHtmlEscaped();
    QString t = QString("Итого без наценки: %1 %2").arg(fmt(r.subtotal), cur);
    if (r.markup != 0) t += QString("&nbsp;&nbsp;|&nbsp;&nbsp;Наценка: %1 %2").arg(fmt(r.markup), cur);
    t += QString("&nbsp;&nbsp;|&nbsp;&nbsp;<b>ИТОГО: %1 %2</b>").arg(fmt(r.total), cur);
    m_total->setText(t);
    m_warn->setText(r.warnings.isEmpty() ? QString() : "Замечания:\n• " + r.warnings.join("\n• "));
}

void EstimateWidget::exportCsv()
{
    if (!m_lib) return;
    const QString path = QFileDialog::getSaveFileName(this, "Экспорт сметы", "Смета.csv", "CSV (*.csv)");
    if (path.isEmpty()) return;
    QFile f(path);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        QMessageBox::warning(this, "Ошибка", f.errorString());
        return;
    }
    f.write("\xEF\xBB\xBF"); // BOM — чтобы Excel открыл кириллицу правильно
    f.write(estimateToCsv(m_res, *m_lib).toUtf8());
}

void EstimateWidget::exportPdf()
{
    if (!m_lib || !m_pr) return;
    const QString path = QFileDialog::getSaveFileName(this, "Экспорт сметы", "Смета.pdf", "PDF (*.pdf)");
    if (path.isEmpty()) return;
    QPdfWriter pdf(path);
    pdf.setPageSize(QPageSize(QPageSize::A4));
    pdf.setPageMargins(QMarginsF(15, 15, 15, 15), QPageLayout::Millimeter);
    pdf.setResolution(150);
    QTextDocument doc;
    doc.setHtml(estimateToHtml(m_res, *m_pr, *m_lib));
    doc.print(&pdf);
}
