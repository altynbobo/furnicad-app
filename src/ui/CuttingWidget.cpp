#include "ui/CuttingWidget.h"

#include <QFileDialog>
#include <QHBoxLayout>
#include <QLabel>
#include <QListWidget>
#include <QPainter>
#include <QPdfWriter>
#include <QPushButton>
#include <QSplitter>
#include <QVBoxLayout>
#include <cmath>

using namespace fc;

static QString n0(double v) { return QString::number(v, 'f', v == std::floor(v) ? 0 : 1); }

void paintSheet(QPainter& p, const QRectF& target, const SheetLayout& s, const Library& lib)
{
    p.save();
    p.setRenderHint(QPainter::Antialiasing, true);
    // Масштаб с сохранением пропорций, место под подпись размеров
    const double margin = std::min(target.width(), target.height()) * 0.06;
    const QRectF area = target.adjusted(margin, margin, -margin * 0.4, -margin * 0.4);
    const double k = std::min(area.width() / s.sheetLength, area.height() / s.sheetWidth);
    const QPointF o(area.left(), area.top());
    auto R = [&](double x, double y, double w, double h) {
        // Y листа вверх — на экране вниз; рисуем как есть (вид на лист сверху)
        return QRectF(o.x() + x * k, o.y() + y * k, w * k, h * k);
    };

    const auto* mat = lib.material(s.materialId);
    const QColor base = mat ? mat->color : QColor(220, 210, 190);

    // Лист и обпил
    p.setPen(QPen(Qt::black, 1));
    p.setBrush(QColor(235, 235, 235));
    p.drawRect(R(0, 0, s.sheetLength, s.sheetWidth));
    // Обрезки (свободные куски)
    p.setPen(Qt::NoPen);
    p.setBrush(QBrush(QColor(200, 200, 200), Qt::BDiagPattern));
    for (const auto& r : s.offcuts) p.drawRect(R(r.x(), r.y(), r.width(), r.height()));

    // Детали
    QFont f = p.font();
    f.setPixelSize(std::max(7, int(std::min(14.0, 60 * k))));
    p.setFont(f);
    const QFontMetricsF fm(f);
    for (const auto& part : s.parts) {
        const QRectF r = R(part.x, part.y, part.length, part.width);
        p.setPen(QPen(QColor(40, 40, 40), 1));
        p.setBrush(base.lightness() < 110 ? base.lighter(180) : base);
        p.drawRect(r);
        // Подпись: название и размеры (длина × ширина в раскрой, как лежит на листе)
        const QString dims = QString("%1 × %2").arg(n0(part.length), n0(part.width));
        const QString label = part.name + (part.rotated ? " ↻" : "");
        p.setPen(Qt::black);
        if (!part.group.isEmpty() && r.width() > fm.horizontalAdvance(dims) + 4 && r.height() > fm.height() * 3.4) {
            p.drawText(r.adjusted(2, 2, -2, -2), Qt::AlignCenter | Qt::TextWordWrap,
                       label + "\n" + part.group + "\n" + dims);
        } else if (r.width() > fm.horizontalAdvance(dims) + 4 && r.height() > fm.height() * 2.2) {
            p.drawText(r.adjusted(2, 2, -2, -2), Qt::AlignCenter | Qt::TextWordWrap, label + "\n" + dims);
        } else if (r.width() > fm.horizontalAdvance(dims) + 4 && r.height() > fm.height()) {
            p.drawText(r, Qt::AlignCenter, dims);
        } else if (r.height() > fm.horizontalAdvance(dims) + 4 && r.width() > fm.height()) {
            p.save();
            p.translate(r.center());
            p.rotate(-90);
            p.drawText(QRectF(-r.height() / 2, -r.width() / 2, r.height(), r.width()), Qt::AlignCenter, dims);
            p.restore();
        }
    }

    // Размеры листа
    p.setPen(Qt::black);
    const QRectF sheet = R(0, 0, s.sheetLength, s.sheetWidth);
    p.drawText(QRectF(sheet.left(), sheet.top() - margin, sheet.width(), margin), Qt::AlignCenter,
               n0(s.sheetLength));
    p.save();
    p.translate(sheet.left() - margin / 2, sheet.center().y());
    p.rotate(-90);
    p.drawText(QRectF(-sheet.height() / 2, -margin / 2, sheet.height(), margin), Qt::AlignCenter, n0(s.sheetWidth));
    p.restore();
    p.restore();
}

void SheetView::paintEvent(QPaintEvent*)
{
    QPainter p(this);
    p.fillRect(rect(), Qt::white);
    if (!m_sheet || !m_lib) {
        p.drawText(rect(), Qt::AlignCenter, "Нет данных. Нажмите «Пересчитать».");
        return;
    }
    paintSheet(p, QRectF(rect()).adjusted(8, 8, -8, -8), *m_sheet, *m_lib);
}

CuttingWidget::CuttingWidget(QWidget* parent) : QWidget(parent)
{
    auto* lay = new QVBoxLayout(this);
    auto* top = new QHBoxLayout;
    auto* recalc = new QPushButton("Пересчитать");
    auto* pdf = new QPushButton("Экспорт карт раскроя в PDF…");
    m_summary = new QLabel;
    top->addWidget(recalc);
    top->addWidget(m_summary, 1);
    top->addWidget(pdf);
    lay->addLayout(top);

    auto* split = new QSplitter;
    m_list = new QListWidget;
    m_view = new SheetView;
    split->addWidget(m_list);
    split->addWidget(m_view);
    split->setStretchFactor(1, 1);
    split->setSizes({260, 900});
    lay->addWidget(split, 1);

    connect(recalc, &QPushButton::clicked, this, &CuttingWidget::recalcRequested);
    connect(pdf, &QPushButton::clicked, this, &CuttingWidget::exportPdf);
    connect(m_list, &QListWidget::currentRowChanged, this, [this](int r) {
        m_view->setSheet(r >= 0 && r < m_res.sheets.size() ? &m_res.sheets[r] : nullptr, m_lib);
    });
}

void CuttingWidget::setData(const NestingResult& r, const Project* pr, const Library* lib)
{
    m_res = r;
    m_pr = pr;
    m_lib = lib;
    m_view->setSheet(nullptr, lib);
    m_list->clear();
    double used = 0, total = 0;
    for (int i = 0; i < r.sheets.size(); ++i) {
        const auto& s = r.sheets[i];
        const auto* m = lib->material(s.materialId);
        m_list->addItem(QString("Лист %1 — %2\n%3 дет., использование %4%")
                            .arg(i + 1)
                            .arg(m ? m->name : s.materialId)
                            .arg(s.parts.size())
                            .arg(s.usage() * 100, 0, 'f', 1));
        used += s.usedArea;
        total += s.sheetLength * s.sheetWidth;
    }
    m_summary->setText(r.sheets.isEmpty()
                           ? QString("Нет деталей")
                           : QString("Листов: %1, средн. использование %2%%3")
                                 .arg(r.sheets.size())
                                 .arg(total > 0 ? used / total * 100 : 0, 0, 'f', 1)
                                 .arg(r.warnings.isEmpty() ? QString() : "  ⚠ " + r.warnings.join("; ")));
    if (!r.sheets.isEmpty()) m_list->setCurrentRow(0);
}

void CuttingWidget::exportPdf()
{
    if (!m_lib || m_res.sheets.isEmpty()) return;
    const QString path = QFileDialog::getSaveFileName(this, "Карты раскроя", "Раскрой.pdf", "PDF (*.pdf)");
    if (path.isEmpty()) return;
    QPdfWriter pdf(path);
    pdf.setPageSize(QPageSize(QPageSize::A4));
    pdf.setPageOrientation(QPageLayout::Landscape);
    pdf.setPageMargins(QMarginsF(10, 10, 10, 10), QPageLayout::Millimeter);
    pdf.setResolution(150);
    QPainter p(&pdf);
    const QRectF page(0, 0, pdf.width(), pdf.height());
    QFont title = p.font();
    title.setPixelSize(28);
    for (int i = 0; i < m_res.sheets.size(); ++i) {
        if (i > 0) pdf.newPage();
        const auto& s = m_res.sheets[i];
        const auto* m = m_lib->material(s.materialId);
        p.setFont(title);
        p.setPen(Qt::black);
        p.drawText(QRectF(0, 0, page.width(), 40), Qt::AlignLeft | Qt::AlignVCenter,
                   QString("%1 — Лист %2 из %3 — %4 — %5×%6 мм — деталей %7, использование %8%")
                       .arg(m_pr ? m_pr->name : QString())
                       .arg(i + 1).arg(m_res.sheets.size())
                       .arg(m ? m->name : s.materialId)
                       .arg(s.sheetLength).arg(s.sheetWidth)
                       .arg(s.parts.size())
                       .arg(s.usage() * 100, 0, 'f', 1));
        QFont small = p.font();
        small.setPixelSize(18);
        p.setFont(small);
        paintSheet(p, QRectF(0, 50, page.width(), page.height() - 50), s, *m_lib);
    }
}
