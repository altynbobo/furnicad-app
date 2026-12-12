#include "core/CabinetBuilder.h"
#include "core/Skeleton.h"

#include <QHash>
#include <QSet>
#include <cmath>

namespace fc {

namespace {

int iv(const Module& m, const char* n, int def) { return int(std::lround(m.value(n, def))); }

int hingesPerDoor(double doorHeight)
{
    if (doorHeight > 1600) return 4;
    if (doorHeight > 1000) return 3;
    return 2;
}

const QString kDoorW = "(W - 2*Side - Gap*(Doors - 1)) / Doors";

} // namespace

QString cabinetStructure(const Module& m)
{
    const int doors = std::max(0, iv(m, "Doors", 1));
    const double dh = m.value("H", 720) - 2 * m.value("Side", 1);
    return QString("s%1 d%2 b%3 h%4 l%5")
        .arg(std::max(0, iv(m, "Shelves", 1)))
        .arg(doors)
        .arg(m.value("Back", 1) != 0 ? 1 : 0)
        .arg(doors > 0 ? hingesPerDoor(dh) : 0)
        .arg(m.value("Legs", 0) > 0 ? (m.value("W", 600) > 900 ? 6 : 4) : 0);
}

void rebuildCabinet(Project& pr, Module& m, const Library& lib)
{
    Q_UNUSED(lib);
    const QString carcassMat = m.genData["carcassMat"].toString();
    const QString backMat = m.genData["backMat"].toString();
    const QString facadeMat = m.genData["facadeMat"].toString();
    const QString carcassEdge = m.genData["carcassEdge"].toString();
    const QString facadeEdge = m.genData["facadeEdge"].toString();

    const int shelves = std::max(0, iv(m, "Shelves", 1));
    const int doors = std::max(0, iv(m, "Doors", 1));
    const bool back = m.value("Back", 1) != 0;
    const double dh = m.value("H", 720) - 2 * m.value("Side", 1);

    // Старые ids деталей по имени — чтобы выделение и ссылки не терялись
    QHash<QString, QUuid> oldIds;
    for (const auto& p : pr.panels)
        if (p.moduleId == m.id) oldIds.insert(p.name, p.id);

    QVector<Panel> out;
    auto make = [&](const QString& name, Orient orient, const QString& len, const QString& wid,
                    const QString& x, const QString& y, const QString& z, const QString& mat) {
        Panel p;
        p.id = oldIds.value(name, QUuid::createUuid());
        p.name = name;
        p.group = m.name;
        p.moduleId = m.id;
        p.orient = orient;
        p.lengthExpr = len;
        p.widthExpr = wid;
        p.posExpr = {x, y, z};
        p.materialId = mat;
        return p;
    };
    auto drill = [](const char* type, int face, const QString& u, const QString& v) {
        Drill d;
        d.typeId = type;
        d.face = face;
        d.uExpr = u;
        d.vExpr = v;
        return d;
    };

    int confirmats = 0;

    // Боковины: L=Y (высота), W=Z (глубина), T=X. Кромка спереди — сторона 1.
    Panel left = make("Боковина левая", Orient::Side, "H", "D", "0", "Legs", "0", carcassMat);
    Panel right = make("Боковина правая", Orient::Side, "H", "D", "W - t", "Legs", "0", carcassMat);
    left.edges[1] = right.edges[1] = carcassEdge;
    for (const QString u : {"t/2", "H - t/2"})
        for (const QString v : {"50", "D - 50"}) {
            left.drills.append(drill("conf_face", FaceB, u, v));   // наружная пласть левой — Б
            right.drills.append(drill("conf_face", FaceA, u, v));  // наружная пласть правой — А
            confirmats += 2;
        }
    // Полкодержатели во внутренних пластях
    for (int i = 1; i <= shelves; ++i) {
        const QString u = QString("t + (H - 2*t)*%1/(Shelves + 1) - t/2 - 7").arg(i);
        for (const QString v : {"37", "D - Recess - 37"}) {
            left.drills.append(drill("pin5", FaceA, u, v));
            right.drills.append(drill("pin5", FaceB, u, v));
        }
    }
    out << left << right;

    // Дно и крыша между боковинами: L=X, W=Z, T=Y
    Panel bottom = make("Дно", Orient::Horiz, "W - 2*t", "D", "t", "Legs", "0", carcassMat);
    Panel top = make("Крыша", Orient::Horiz, "W - 2*t", "D", "t", "Legs + H - t", "0", carcassMat);
    bottom.edges[1] = top.edges[1] = carcassEdge;
    for (Panel* p : {&bottom, &top})
        for (int f : {Edge2, Edge3})
            for (const QString u : {"50", "D - 50"}) p->drills.append(drill("conf_edge", f, u, "t/2"));
    out << bottom << top;

    for (int i = 1; i <= shelves; ++i) {
        Panel s = make(QString("Полка %1").arg(i), Orient::Horiz, "W - 2*t - 2", "D - Recess", "t + 1",
                       QString("Legs + t + (H - 2*t)*%1/(Shelves + 1) - t/2").arg(i), "0", carcassMat);
        s.edges[1] = carcassEdge;
        out << s;
    }

    if (back) {
        Panel b = make("Задняя стенка", Orient::Front, "W", "H", "0", "Legs", "-t", backMat);
        b.grain = false;
        out << b;
    }

    int hinges = 0;
    for (int i = 0; i < doors; ++i) {
        Panel d = make(doors == 1 ? QString("Дверь") : QString("Дверь %1").arg(i + 1), Orient::FrontV,
                       "H - 2*Side", kDoorW,
                       i == 0 ? QString("Side") : QString("Side + %1*(%2 + Gap)").arg(i).arg(kDoorW),
                       "Legs + Side", "D", facadeMat);
        for (auto& e : d.edges) e = facadeEdge;
        const bool hingeLeft = (doors == 1) || i < doors / 2;
        const QString v = hingeLeft ? QString("22.5") : QString("%1 - 22.5").arg(kDoorW);
        QStringList us{"100", "H - 2*Side - 100"};
        const int hn = hingesPerDoor(dh);
        if (hn == 3) us.insert(1, "(H - 2*Side)/2");
        if (hn == 4) us = {"100", "(H - 2*Side)/3", "2*(H - 2*Side)/3", "H - 2*Side - 100"};
        for (const auto& u : us) d.drills.append(drill("hinge35", FaceB, u, v));
        hinges += us.size();
        out << d;
    }

    // Заменяем детали модуля
    pr.panels.erase(std::remove_if(pr.panels.begin(), pr.panels.end(),
                                   [&](const Panel& p) { return p.moduleId == m.id; }),
                    pr.panels.end());
    pr.panels += out;

    // Фурнитура модуля: количество — формулы
    pr.hardware.erase(std::remove_if(pr.hardware.begin(), pr.hardware.end(),
                                     [&](const HardwareUse& h) { return h.moduleId == m.id; }),
                      pr.hardware.end());
    auto hw = [&](const QString& id, const QString& qtyExpr) {
        HardwareUse h;
        h.hwId = id;
        h.qtyExpr = qtyExpr;
        h.group = m.name;
        h.moduleId = m.id;
        pr.hardware.append(h);
    };
    hw("confirmat", QString::number(confirmats));
    hw("cap", QString::number(confirmats));
    if (shelves > 0) hw("shelf_pin", "4*Shelves");
    if (doors > 0) {
        hw("hinge", QString::number(hinges));
        hw("handle", "Doors");
    }
    hw("leg", "if(Legs > 0, if(W > 900, 6, 4), 0)");

    m.structure = cabinetStructure(m);
}

QUuid addCabinet(Project& pr, const CabinetParams& cp, const Library& lib)
{
    // Новые корпуса — модули-скелеты с нишами
    return addBox(pr, cp, lib);
}

QStringList regenerateProject(Project& pr, const Library& lib)
{
    // Убираем данные удалённых модулей
    QSet<QUuid> alive;
    for (const auto& m : pr.modules) alive.insert(m.id);
    pr.placements.erase(std::remove_if(pr.placements.begin(), pr.placements.end(),
                                       [&](const HardwarePlacement& h) { return !alive.contains(h.moduleId); }),
                        pr.placements.end());
    pr.zoneBoxes.erase(std::remove_if(pr.zoneBoxes.begin(), pr.zoneBoxes.end(),
                                      [&](const ZoneBox& b) { return !alive.contains(b.moduleId); }),
                       pr.zoneBoxes.end());

    pr.evaluate(lib);
    QStringList genErrors;
    for (auto& m : pr.modules) {
        if (m.kind == "cabinet" && cabinetStructure(m) != m.structure) rebuildCabinet(pr, m, lib);
        if (m.kind == "box") genErrors += buildBox(pr, m, lib);
    }
    return genErrors + pr.evaluate(lib);
}

} // namespace fc
