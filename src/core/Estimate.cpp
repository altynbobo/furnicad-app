#include "core/Estimate.h"

#include <QHash>
#include <QLocale>
#include <cmath>

namespace fc {

EstimateResult computeEstimate(const Project& pr, const Library& lib, const NestingResult* nest)
{
    EstimateResult r;
    const auto& st = lib.settings;

    // --- Плитные материалы
    QStringList matOrder;
    QHash<QString, double> matArea; // м² деталей
    for (const auto& p : pr.panels) {
        if (!lib.material(p.materialId)) {
            r.warnings << QString("«%1»: нет материала").arg(p.name);
            continue;
        }
        const CutSize cs = cutSizeOf(p, lib);
        if (!matArea.contains(p.materialId)) matOrder << p.materialId;
        matArea[p.materialId] += cs.length * cs.width / 1e6;
    }
    for (const QString& mid : matOrder) {
        const auto* m = lib.material(mid);
        int sheets = nest ? nest->sheetsOf(mid) : 0;
        if (!nest || sheets == 0) {
            const double sheetArea = (m->sheetLength - 2 * m->trim) * (m->sheetWidth - 2 * m->trim) / 1e6;
            sheets = sheetArea > 0 ? int(std::ceil(matArea[mid] / sheetArea)) : 0;
        }
        r.lines.append({"Плитные материалы",
                        QString("%1 (деталей %2 м²)").arg(m->name).arg(matArea[mid], 0, 'f', 2),
                        "лист", double(sheets), m->pricePerSheet});
    }

    // --- Кромка
    QStringList edgeOrder;
    QHash<QString, double> edgeLen; // мм
    for (const auto& p : pr.panels)
        for (int s = 0; s < 4; ++s) {
            const QString& eid = p.edges[s];
            if (eid.isEmpty()) continue;
            if (!lib.edge(eid)) {
                r.warnings << QString("«%1»: кромка «%2» не найдена").arg(p.name, eid);
                continue;
            }
            if (!edgeLen.contains(eid)) edgeOrder << eid;
            edgeLen[eid] += sideLength(p, s) + 2 * st.edgeOverhang;
        }
    double totalEdgeM = 0;
    for (const QString& eid : edgeOrder) {
        const auto* e = lib.edge(eid);
        const double m = std::ceil(edgeLen[eid] / 100.0) / 10.0; // до 0.1 м вверх
        totalEdgeM += m;
        r.lines.append({"Кромка", e->name, "м", m, e->pricePerMeter});
    }

    // --- Присадка
    QStringList drillOrder;
    QHash<QString, int> drillCount;
    for (const auto& p : pr.panels)
        for (const auto& d : p.drills) {
            if (!lib.drill(d.typeId)) continue;
            if (!drillCount.contains(d.typeId)) drillOrder << d.typeId;
            ++drillCount[d.typeId];
        }
    for (const QString& did : drillOrder) {
        const auto* d = lib.drill(did);
        r.lines.append({"Присадка", d->name, "отв.", double(drillCount[did]), d->pricePerHole});
    }

    // --- Фурнитура
    QStringList hwOrder;
    QHash<QString, double> hwQty;
    for (const auto& h : pr.hardware) {
        if (!lib.hw(h.hwId)) {
            r.warnings << QString("Фурнитура «%1» не найдена в библиотеке").arg(h.hwId);
            continue;
        }
        if (!hwQty.contains(h.hwId)) hwOrder << h.hwId;
        hwQty[h.hwId] += h.qty;
    }
    for (const QString& hid : hwOrder) {
        const auto* h = lib.hw(hid);
        r.lines.append({"Фурнитура", h->name, h->unit, hwQty[hid], h->price});
    }

    // --- Услуги
    if (nest && st.cutPricePerMeter > 0) {
        double cut = 0;
        for (const auto& s : nest->sheets) cut += s.cutLength;
        r.lines.append({"Услуги", "Распил", "м", std::ceil(cut / 100.0) / 10.0, st.cutPricePerMeter});
    }
    if (totalEdgeM > 0 && st.edgingPricePerMeter > 0)
        r.lines.append({"Услуги", "Кромкование", "м", totalEdgeM, st.edgingPricePerMeter});

    for (const auto& l : r.lines) r.subtotal += l.sum();
    r.markup = r.subtotal * st.markupPercent / 100.0;
    r.total = r.subtotal + r.markup;
    if (nest) r.warnings += nest->warnings;
    r.warnings.removeDuplicates();
    return r;
}

static QString num(double v, int prec = 2)
{
    QString s = QString::number(v, 'f', prec);
    if (s.contains('.')) {
        while (s.endsWith('0')) s.chop(1);
        if (s.endsWith('.')) s.chop(1);
    }
    return s;
}

static QString csvCell(QString s)
{
    // Защита от формул в Excel и экранирование
    if (!s.isEmpty() && QString("=+-@").contains(s[0])) s.prepend('\'');
    if (s.contains(';') || s.contains('"') || s.contains('\n')) s = '"' + s.replace("\"", "\"\"") + '"';
    return s;
}

QString estimateToCsv(const EstimateResult& r, const Library& lib)
{
    auto dec = [](double v) { return num(v).replace('.', ','); };
    QString out = "Раздел;Наименование;Ед.;Кол-во;Цена;Сумма\n";
    for (const auto& l : r.lines)
        out += QStringList{csvCell(l.section), csvCell(l.name), csvCell(l.unit), dec(l.qty), dec(l.price),
                           dec(l.sum())}.join(';') + '\n';
    out += QString(";Итого без наценки;;;;%1\n").arg(dec(r.subtotal));
    if (r.markup != 0) out += QString(";Наценка %1%;;;;%2\n").arg(dec(lib.settings.markupPercent), dec(r.markup));
    out += QString(";ИТОГО, %1;;;;%2\n").arg(csvCell(lib.settings.currency), dec(r.total));
    return out;
}

QString estimateToHtml(const EstimateResult& r, const Project& pr, const Library& lib)
{
    const QString cur = lib.settings.currency.toHtmlEscaped();
    QString h = "<html><head><meta charset='utf-8'><style>"
                "body{font-family:Arial,sans-serif;font-size:10pt}"
                "table{border-collapse:collapse;width:100%}"
                "td,th{border:1px solid #999;padding:3px 6px}"
                "th{background:#e6e6e6}.n{text-align:right}.sec{background:#f3f3f3;font-weight:bold}"
                "</style></head><body>";
    h += QString("<h2>Смета: %1</h2>").arg(pr.name.toHtmlEscaped());
    h += "<table><tr><th>Наименование</th><th>Ед.</th><th>Кол-во</th><th>Цена</th><th>Сумма</th></tr>";
    QString section;
    for (const auto& l : r.lines) {
        if (l.section != section) {
            section = l.section;
            h += QString("<tr><td class='sec' colspan='5'>%1</td></tr>").arg(section.toHtmlEscaped());
        }
        h += QString("<tr><td>%1</td><td>%2</td><td class='n'>%3</td><td class='n'>%4</td><td class='n'>%5</td></tr>")
                 .arg(l.name.toHtmlEscaped(), l.unit.toHtmlEscaped(), num(l.qty), num(l.price), num(l.sum()));
    }
    h += QString("<tr><td colspan='4'><b>Итого без наценки</b></td><td class='n'>%1</td></tr>").arg(num(r.subtotal));
    if (r.markup != 0)
        h += QString("<tr><td colspan='4'>Наценка %1%</td><td class='n'>%2</td></tr>")
                 .arg(num(lib.settings.markupPercent), num(r.markup));
    h += QString("<tr><td colspan='4'><b>ИТОГО, %1</b></td><td class='n'><b>%2</b></td></tr></table>")
             .arg(cur, num(r.total));
    if (!r.warnings.isEmpty()) {
        h += "<p><b>Замечания:</b></p><ul>";
        for (const auto& w : r.warnings) h += "<li>" + w.toHtmlEscaped() + "</li>";
        h += "</ul>";
    }
    h += "</body></html>";
    return h;
}

} // namespace fc
