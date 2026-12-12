#include "core/Nesting.h"

#include <QHash>
#include <algorithm>
#include <cmath>
#include <limits>

namespace fc {

int NestingResult::sheetsOf(const QString& materialId) const
{
    return int(std::count_if(sheets.begin(), sheets.end(),
                             [&](const SheetLayout& s) { return s.materialId == materialId; }));
}

namespace {

struct Part {
    QUuid id;
    QString name;
    QString group;
    double l, w;
    bool canRotate;
};

struct WorkSheet {
    SheetLayout layout;
    QVector<QRectF> free;
};

constexpr double kEps = 1e-6;

// Подходит ли деталь (pl × pw) в прямоугольник r. Возвращает «оценку» — меньше лучше.
double fitScore(const QRectF& r, double pl, double pw)
{
    if (pl > r.width() + kEps || pw > r.height() + kEps) return std::numeric_limits<double>::max();
    return std::min(r.width() - pl, r.height() - pw);
}

void placeInto(WorkSheet& ws, int ri, const Part& part, bool rot, double kerf)
{
    const QRectF r = ws.free[ri];
    const double pl = rot ? part.w : part.l;
    const double pw = rot ? part.l : part.w;

    PlacedPart pp;
    pp.panelId = part.id;
    pp.name = part.name;
    pp.group = part.group;
    pp.x = r.x();
    pp.y = r.y();
    pp.length = pl;
    pp.width = pw;
    pp.rotated = rot;
    ws.layout.parts.append(pp);
    ws.layout.usedArea += pl * pw;

    const double restW = r.width() - pl - kerf;  // справа
    const double restH = r.height() - pw - kerf; // сверху

    // Вариант A: сначала рез поперёк всей ширины r (горизонтальный), потом короткий вертикальный.
    QRectF aRight(r.x() + pl + kerf, r.y(), restW, pw);
    QRectF aTop(r.x(), r.y() + pw + kerf, r.width(), restH);
    // Вариант B: сначала вертикальный рез на всю высоту r, потом короткий горизонтальный.
    QRectF bRight(r.x() + pl + kerf, r.y(), restW, r.height());
    QRectF bTop(r.x(), r.y() + pw + kerf, pl, restH);

    auto area = [](const QRectF& q) { return (q.width() > 0 && q.height() > 0) ? q.width() * q.height() : 0.0; };
    const bool useA = std::max(area(aRight), area(aTop)) >= std::max(area(bRight), area(bTop));

    ws.free.removeAt(ri);
    if (useA) {
        if (restH > 0) ws.layout.cutLength += r.width();
        if (restW > 0) ws.layout.cutLength += pw;
        if (area(aRight) > 0) ws.free.append(aRight);
        if (area(aTop) > 0) ws.free.append(aTop);
    } else {
        if (restW > 0) ws.layout.cutLength += r.height();
        if (restH > 0) ws.layout.cutLength += pl;
        if (area(bRight) > 0) ws.free.append(bRight);
        if (area(bTop) > 0) ws.free.append(bTop);
    }
}

} // namespace

NestingResult nestProject(const Project& pr, const Library& lib)
{
    NestingResult res;
    const double kerf = lib.settings.kerf;

    // Группируем детали по материалу, сохраняя порядок появления материалов
    QStringList order;
    QHash<QString, QVector<Part>> byMat;
    for (const auto& p : pr.panels) {
        const auto* m = lib.material(p.materialId);
        if (!m) {
            res.warnings << QString("«%1»: материал не найден в библиотеке").arg(p.name);
            continue;
        }
        const CutSize cs = cutSizeOf(p, lib);
        if (cs.length <= 0 || cs.width <= 0) {
            res.warnings << QString("«%1»: неверный размер").arg(p.name);
            continue;
        }
        if (!byMat.contains(m->id)) order << m->id;
        byMat[m->id].append({p.id, p.name, p.group, cs.length, cs.width, !(m->hasGrain && p.grain)});
    }

    for (const QString& mid : order) {
        const SheetMaterial& m = *lib.material(mid);
        auto parts = byMat[mid];
        std::stable_sort(parts.begin(), parts.end(), [](const Part& a, const Part& b) {
            const double ma = std::max(a.l, a.w), mb = std::max(b.l, b.w);
            if (std::abs(ma - mb) > kEps) return ma > mb;
            return a.l * a.w > b.l * b.w;
        });

        const double usableL = m.sheetLength - 2 * m.trim;
        const double usableW = m.sheetWidth - 2 * m.trim;
        QVector<WorkSheet> sheets;

        auto newSheet = [&]() {
            WorkSheet ws;
            ws.layout.materialId = mid;
            ws.layout.sheetLength = m.sheetLength;
            ws.layout.sheetWidth = m.sheetWidth;
            ws.layout.trim = m.trim;
            ws.layout.cutLength = 0; // обпил листа в метраж распила не входит
            ws.free.append(QRectF(m.trim, m.trim, usableL, usableW));
            sheets.append(ws);
        };

        for (const Part& part : parts) {
            const bool fitsStraight = part.l <= usableL + kEps && part.w <= usableW + kEps;
            const bool fitsRot = part.canRotate && part.w <= usableL + kEps && part.l <= usableW + kEps;
            if (!fitsStraight && !fitsRot) {
                res.warnings << QString("«%1» (%2×%3) не помещается на лист «%4»")
                                    .arg(part.name).arg(part.l).arg(part.w).arg(m.name);
                continue;
            }
            int bestSheet = -1, bestRect = -1;
            bool bestRot = false;
            double bestScore = std::numeric_limits<double>::max();
            for (int s = 0; s < sheets.size(); ++s) {
                const auto& fr = sheets[s].free;
                for (int r = 0; r < fr.size(); ++r) {
                    const double s0 = fitScore(fr[r], part.l, part.w);
                    if (s0 < bestScore) { bestScore = s0; bestSheet = s; bestRect = r; bestRot = false; }
                    if (part.canRotate) {
                        const double s1 = fitScore(fr[r], part.w, part.l);
                        if (s1 < bestScore) { bestScore = s1; bestSheet = s; bestRect = r; bestRot = true; }
                    }
                }
                if (bestSheet >= 0) break; // заполняем листы по порядку
            }
            if (bestSheet < 0) {
                newSheet();
                bestSheet = sheets.size() - 1;
                bestRect = 0;
                bestRot = !fitsStraight;
                if (fitsStraight && fitsRot)
                    bestRot = fitScore(sheets[bestSheet].free[0], part.w, part.l)
                              < fitScore(sheets[bestSheet].free[0], part.l, part.w);
            }
            placeInto(sheets[bestSheet], bestRect, part, bestRot, kerf);
        }

        for (auto& ws : sheets) {
            ws.layout.offcuts = ws.free;
            res.sheets.append(ws.layout);
        }
    }
    return res;
}

} // namespace fc
