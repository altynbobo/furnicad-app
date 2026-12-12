#include "core/Skeleton.h"

#include "core/CabinetBuilder.h"

#include <QHash>
#include <QJsonArray>
#include <cmath>
#include <functional>

namespace fc {

// --- Zone

Zone* Zone::find(int zid)
{
    if (id == zid) return this;
    for (auto& c : children)
        if (Zone* z = c.find(zid)) return z;
    return nullptr;
}

const Zone* Zone::find(int zid) const
{
    if (id == zid) return this;
    for (const auto& c : children)
        if (const Zone* z = c.find(zid)) return z;
    return nullptr;
}

int Zone::maxId() const
{
    int m = id;
    for (const auto& c : children) m = std::max(m, c.maxId());
    return m;
}

QJsonObject Zone::toJson() const
{
    QJsonArray ch;
    for (const auto& c : children) ch.append(c.toJson());
    return QJsonObject{{"id", id}, {"split", split}, {"sizes", QJsonArray::fromStringList(sizes)},
                       {"children", ch}, {"shelves", shelves}, {"front", front},
                       {"drawers", drawers}, {"hingeSide", hingeSide}};
}

Zone Zone::fromJson(const QJsonObject& o)
{
    Zone z;
    z.id = o["id"].toInt();
    z.split = o["split"].toInt();
    for (const auto& s : o["sizes"].toArray()) z.sizes << s.toString();
    for (const auto& c : o["children"].toArray()) z.children.append(fromJson(c.toObject()));
    z.shelves = o["shelves"].toInt();
    z.front = o["front"].toInt();
    z.drawers = o["drawers"].toInt();
    z.hingeSide = o["hingeSide"].toInt();
    while (z.sizes.size() < z.children.size()) z.sizes << "*";
    return z;
}

Zone zonesOf(const Module& m)
{
    if (!m.genData.contains("zones")) {
        Zone z;
        z.id = 1;
        return z;
    }
    return Zone::fromJson(m.genData["zones"].toObject());
}

void setZones(Module& m, const Zone& root)
{
    m.genData["zones"] = root.toJson();
}

QString blockName(Block b)
{
    switch (b) {
    case Block::Partition: return "Перегородка";
    case Block::FixedShelf: return "Полка неподвижная";
    case Block::Shelves: return "Полки съёмные";
    case Block::Door: return "Дверь";
    case Block::DoubleDoor: return "Две двери";
    case Block::Drawers: return "Ящики";
    case Block::ClearFront: return "Убрать фасад";
    case Block::Clear: return "Очистить нишу";
    }
    return {};
}

bool blockNeedsCount(Block b)
{
    return b == Block::Partition || b == Block::FixedShelf || b == Block::Shelves || b == Block::Drawers;
}

static void clearFronts(Zone& z)
{
    z.front = 0;
    z.drawers = 0;
    for (auto& c : z.children) clearFronts(c);
}

static bool anyFrontAbove(const Zone& root, int zid)
{
    // есть ли фасад у предка ниши zid
    std::function<bool(const Zone&, bool)> walk = [&](const Zone& z, bool covered) -> bool {
        if (z.id == zid) return covered;
        for (const auto& c : z.children)
            if (walk(c, covered || z.front != 0)) return true;
        return false;
    };
    return walk(root, false);
}

QString applyBlock(Module& m, int zoneId, Block b, int count)
{
    if (m.kind != "box") return "Ниши есть только у модулей-скелетов (корпусов из «Добавить корпус»)";
    Zone root = zonesOf(m);
    Zone* z = root.find(zoneId);
    if (!z) return "Ниша не найдена";
    count = std::clamp(count, 1, 20);
    int next = root.maxId() + 1;

    switch (b) {
    case Block::Partition:
    case Block::FixedShelf: {
        const int dir = b == Block::Partition ? 1 : 2;
        if (z->front == 3) return "В нише ящики — сначала уберите фасад";
        if (!z->isLeaf() && z->split != dir)
            return "Ниша уже разделена в другом направлении — выберите одну из её частей";
        if (z->isLeaf()) {
            z->split = dir;
            z->children.clear();
            z->sizes.clear();
            for (int i = 0; i <= count; ++i) {
                Zone c;
                c.id = next++;
                z->children.append(c);
                z->sizes << "*";
            }
            // съёмные полки переходят в первую часть — иначе их некуда девать
            if (z->shelves > 0) {
                z->children[0].shelves = z->shelves;
                z->shelves = 0;
            }
        } else {
            for (int i = 0; i < count; ++i) {
                Zone c;
                c.id = next++;
                z->children.append(c);
                z->sizes << "*";
            }
        }
        break;
    }
    case Block::Shelves:
        if (!z->isLeaf()) return "Съёмные полки — только в неразделённую нишу";
        if (z->front == 3) return "В нише ящики";
        z->shelves = count;
        break;
    case Block::Door:
    case Block::DoubleDoor:
        if (anyFrontAbove(root, zoneId)) return "Ниша уже закрыта фасадом объемлющей ниши";
        clearFronts(*z);
        z->front = b == Block::Door ? 1 : 2;
        break;
    case Block::Drawers:
        if (!z->isLeaf()) return "Ящики — только в неразделённую нишу";
        if (anyFrontAbove(root, zoneId)) return "Ниша уже закрыта фасадом объемлющей ниши";
        z->front = 3;
        z->drawers = count;
        z->shelves = 0;
        break;
    case Block::ClearFront:
        z->front = 0;
        z->drawers = 0;
        break;
    case Block::Clear: {
        const int id = z->id;
        *z = Zone();
        z->id = id;
        break;
    }
    }
    setZones(m, root);
    return {};
}

QString setHingeSide(Module& m, int zoneId, int side)
{
    Zone root = zonesOf(m);
    Zone* z = root.find(zoneId);
    if (!z) return "Ниша не найдена";
    if (z->front != 1) return "Сторона петель — только для одиночной двери";
    z->hingeSide = side ? 1 : 0;
    setZones(m, root);
    return {};
}

QString setZoneSize(Module& m, int zoneId, int index, const QString& expr)
{
    Zone root = zonesOf(m);
    Zone* z = root.find(zoneId);
    if (!z || index < 0 || index >= z->children.size()) return "Нет такой части";
    QString e = expr.trimmed();
    if (e.isEmpty()) e = "*";
    z->sizes[index] = e;
    setZones(m, root);
    return {};
}

// --- Построение

namespace {

int hingesFor(double h)
{
    if (h > 1600) return 4;
    if (h > 1000) return 3;
    return 2;
}

struct Outer { bool l, r, b, t; };

struct Builder {
    Project& pr;
    Module& m;
    const Library& lib;
    QStringList errors;

    double W, H, D, legs, gap, side, recess;
    bool back;
    double t = 16, tb = 3, tf = 16;
    QString carcassMat, backMat, facadeMat, carcassEdge, facadeEdge;

    QHash<QString, QUuid> oldIds;
    QVector<Panel> out;
    QHash<QString, int> byKey;
    QVector<HardwarePlacement> place;
    QVector<ZoneBox> boxes;
    int nPartition = 0, nFixed = 0, nShelf = 0, nDoor = 0, nDrawer = 0;
    int confirmats = 0, pins = 0, hinges = 0, handles = 0, slides = 0;

    Builder(Project& p, Module& mod, const Library& l) : pr(p), m(mod), lib(l)
    {
        W = m.value("W", 600);
        H = m.value("H", 720);
        D = m.value("D", 560);
        legs = std::max(0.0, m.value("Legs", 0));
        back = m.value("Back", 1) != 0;
        gap = m.value("Gap", 3);
        side = m.value("Side", 1);
        recess = m.value("Recess", 20);
        carcassMat = m.genData["carcassMat"].toString();
        backMat = m.genData["backMat"].toString();
        facadeMat = m.genData["facadeMat"].toString();
        carcassEdge = m.genData["carcassEdge"].toString();
        facadeEdge = m.genData["facadeEdge"].toString();
        if (auto* x = lib.material(carcassMat)) t = x->thickness;
        if (auto* x = lib.material(backMat)) tb = x->thickness;
        if (auto* x = lib.material(facadeMat)) tf = x->thickness;
        for (const auto& p : pr.panels)
            if (p.moduleId == m.id && !p.genKey.isEmpty()) oldIds.insert(p.genKey, p.id);
        out.reserve(256);
    }

    QVector3D O() const { return m.origin; }

    Panel& add(const QString& key, const QString& name, Orient o, double len, double wid, double x, double y,
               double z, const QString& mat)
    {
        // размеры деталей — с точностью 0.1 мм
        len = std::round(len * 10) / 10;
        wid = std::round(wid * 10) / 10;
        Panel p;
        p.id = oldIds.value(key, QUuid::createUuid());
        p.genKey = key;
        p.name = name;
        p.group = m.name;
        p.moduleId = m.id;
        p.orient = o;
        p.lengthExpr = numToExpr(len);
        p.widthExpr = numToExpr(wid);
        p.posExpr = {numToExpr(x), numToExpr(y), numToExpr(z)};
        p.length = len;
        p.width = wid;
        p.pos = O() + QVector3D(float(x), float(y), float(z));
        p.materialId = mat;
        if (len <= 0 || wid <= 0) errors << QString("«%1»: размер ≤ 0 — ниша слишком мала").arg(name);
        byKey.insert(key, out.size());
        out.append(p);
        return out.last();
    }

    Drill drill(const char* type, int face, double u, double v)
    {
        Drill d;
        d.typeId = type;
        d.face = face;
        d.u = u;
        d.v = v;
        d.uExpr = numToExpr(u);
        d.vExpr = numToExpr(v);
        return d;
    }

    void placeHw(const QString& id, QVector3D localPos, QVector3D ax = {1, 0, 0}, QVector3D ay = {0, 1, 0},
                 QVector3D az = {0, 0, 1})
    {
        HardwarePlacement h;
        h.hwId = id;
        h.pos = O() + localPos;
        h.axisX = ax;
        h.axisY = ay;
        h.axisZ = az;
        h.moduleId = m.id;
        place.append(h);
    }

    double evalSize(const QString& e, bool* flexible)
    {
        if (e.trimmed() == "*" || e.trimmed().isEmpty()) {
            *flexible = true;
            return 0;
        }
        *flexible = false;
        const ExprResult r = evalExpr(e, pr.lookupFor(nullptr, &m, lib));
        if (!r.ok) {
            errors << QString("%1: размер ниши «%2»: %3").arg(m.name, e, r.error);
            *flexible = true;
            return 0;
        }
        return r.value;
    }

    QVector<double> splitSizes(const Zone& z, double total)
    {
        const int n = z.children.size();
        QVector<double> s(n, 0);
        QVector<bool> flex(n, false);
        double fixed = 0;
        int nflex = 0;
        for (int i = 0; i < n; ++i) {
            bool f = false;
            s[i] = evalSize(i < z.sizes.size() ? z.sizes[i] : "*", &f);
            flex[i] = f;
            if (f) ++nflex;
            else fixed += s[i];
        }
        const double rest = total - fixed;
        if (nflex > 0)
            for (int i = 0; i < n; ++i)
                if (flex[i]) s[i] = rest / nflex;
        if (rest < -0.01 || (nflex > 0 && rest / nflex < 1))
            errors << QString("%1: размеры частей ниши больше доступного (%2 мм)").arg(m.name, numToExpr(total));
        return s;
    }

    // Ниша: x0..x1, y0..y1 (локально), z 0..D. leftKey/rightKey — вертикальные детали по бокам (для полкодержателей)
    void layout(const Zone& z, double x0, double x1, double y0, double y1, Outer outer, const QString& leftKey,
                const QString& rightKey, int depth)
    {
        ZoneBox zb;
        zb.moduleId = m.id;
        zb.zoneId = z.id;
        zb.min = O() + QVector3D(float(x0), float(y0), 0);
        zb.max = O() + QVector3D(float(x1), float(y1), float(D));
        zb.depth = depth;
        boxes.append(zb);

        if (!z.isLeaf()) {
            const int n = z.children.size();
            if (z.split == 1) {
                const QVector<double> s = splitSizes(z, (x1 - x0) - (n - 1) * t);
                double x = x0;
                for (int i = 0; i < n; ++i) {
                    const double cx1 = x + s[i];
                    const QString pk = QString("z%1p%2").arg(z.id).arg(i);
                    const QString lk = i == 0 ? leftKey : QString("z%1p%2").arg(z.id).arg(i - 1);
                    const QString rk = i == n - 1 ? rightKey : pk;
                    if (i < n - 1) {
                        Panel& p = add(pk, QString("Перегородка %1").arg(++nPartition), Orient::Side, y1 - y0, D,
                                       cx1, y0, 0, carcassMat);
                        p.edges[1] = carcassEdge;
                    }
                    layout(z.children[i], x, cx1, y0, y1,
                           {i == 0 && outer.l, i == n - 1 && outer.r, outer.b, outer.t}, lk, rk, depth + 1);
                    x = cx1 + t;
                }
            } else {
                const QVector<double> s = splitSizes(z, (y1 - y0) - (n - 1) * t);
                double y = y0;
                for (int i = 0; i < n; ++i) {
                    const double cy1 = y + s[i];
                    if (i < n - 1) {
                        Panel& p = add(QString("z%1f%2").arg(z.id).arg(i),
                                       QString("Полка неподвижная %1").arg(++nFixed), Orient::Horiz, x1 - x0, D,
                                       x0, cy1, 0, carcassMat);
                        p.edges[1] = carcassEdge;
                    }
                    layout(z.children[i], x0, x1, y, cy1,
                           {outer.l, outer.r, i == 0 && outer.b, i == n - 1 && outer.t}, leftKey, rightKey,
                           depth + 1);
                    y = cy1 + t;
                }
            }
        } else if (z.shelves > 0 && z.front != 3) {
            for (int i = 1; i <= z.shelves; ++i) {
                const double y = y0 + (y1 - y0) * i / (z.shelves + 1) - t / 2;
                Panel& p = add(QString("z%1s%2").arg(z.id).arg(i), QString("Полка %1").arg(++nShelf), Orient::Horiz,
                               (x1 - x0) - 2, D - recess, x0 + 1, y, 0, carcassMat);
                p.edges[1] = carcassEdge;
                // полкодержатели во внутренних пластях соседних вертикальных деталей
                for (const auto& [key, face] : {std::pair{leftKey, int(FaceA)}, std::pair{rightKey, int(FaceB)}}) {
                    const int idx = byKey.value(key, -1);
                    if (idx < 0) continue;
                    Panel& v = out[idx];
                    const double u = (O().y() + y - 7) - v.pos.y();
                    for (double dv : {37.0, D - recess - 37})
                        v.drills.append(drill("pin5", face, u, dv - (v.pos.z() - O().z())));
                    pins += 2;
                }
            }
        }

        if (z.front == 1 || z.front == 2) doors(z, x0, x1, y0, y1, outer);
        if (z.front == 3) drawersIn(z, x0, x1, y0, y1, outer);
    }

    // Габарит фасада, перекрывающего нишу: наружные края — до края корпуса минус Side,
    // внутренние — до середины разделяющей детали минус половина Gap
    void frontRect(double x0, double x1, double y0, double y1, Outer o, double* fx0, double* fx1, double* fy0,
                   double* fy1)
    {
        const double outerOv = t - side, innerOv = t / 2 - gap / 2;
        *fx0 = x0 - (o.l ? outerOv : innerOv);
        *fx1 = x1 + (o.r ? outerOv : innerOv);
        *fy0 = y0 - (o.b ? outerOv : innerOv);
        *fy1 = y1 + (o.t ? outerOv : innerOv);
    }

    void doors(const Zone& z, double x0, double x1, double y0, double y1, Outer o)
    {
        double fx0, fx1, fy0, fy1;
        frontRect(x0, x1, y0, y1, o, &fx0, &fx1, &fy0, &fy1);
        const int leaves = z.front == 2 ? 2 : 1;
        const double dw = (fx1 - fx0 - gap * (leaves - 1)) / leaves;
        const double dh = fy1 - fy0;
        for (int i = 0; i < leaves; ++i) {
            const double dx = fx0 + i * (dw + gap);
            Panel& d = add(QString("z%1d%2").arg(z.id).arg(i), QString("Дверь %1").arg(++nDoor), Orient::FrontV, dh, dw,
                           dx, fy0, D, facadeMat);
            for (auto& e : d.edges) e = facadeEdge;
            const bool hingeLeft = leaves == 2 ? i == 0 : z.hingeSide == 0;
            const double v = hingeLeft ? 22.5 : dw - 22.5;
            QVector<double> us{100, dh - 100};
            const int hn = hingesFor(dh);
            if (hn == 3) us = {100, dh / 2, dh - 100};
            if (hn == 4) us = {100, dh / 3, 2 * dh / 3, dh - 100};
            for (double u : us) {
                d.drills.append(drill("hinge35", FaceB, u, v));
                // петля: на тыльной пласти двери, плечо — внутрь корпуса к стороне петель
                if (hingeLeft) placeHw("hinge", {float(dx + v), float(fy0 + u), float(D)});
                else placeHw("hinge", {float(dx + v), float(fy0 + u), float(D)}, {-1, 0, 0}, {0, -1, 0}, {0, 0, 1});
            }
            hinges += us.size();
            // ручка вертикально у края, противоположного петлям
            const double hx = hingeLeft ? dx + dw - 40 : dx + 40;
            const double hy = std::min(fy0 + dh - 100 - 64, fy0 + dh / 2);
            placeHw("handle", {float(hx), float(hy), float(D + tf)}, {0, 1, 0}, {-1, 0, 0}, {0, 0, 1});
            ++handles;
        }
    }

    void drawersIn(const Zone& z, double x0, double x1, double y0, double y1, Outer o)
    {
        double fx0, fx1, fy0, fy1;
        frontRect(x0, x1, y0, y1, o, &fx0, &fx1, &fy0, &fy1);
        const int n = std::max(1, z.drawers);
        const double fh = (fy1 - fy0 - gap * (n - 1)) / n;
        const double fw = fx1 - fx0;
        const double slideL = std::clamp(std::floor((D - 10) / 50) * 50, 250.0, 600.0);
        const double clear = 13;                  // зазор под шариковую направляющую с каждой стороны
        const double bw = (x1 - x0) - 2 * clear;  // наружная ширина короба
        const double cell = (y1 - y0) / n;
        const double hb = std::max(60.0, std::min(fh - 40, cell - 40));
        for (int j = 0; j < n; ++j) {
            const int num = ++nDrawer;
            const QString k = QString("z%1w%2").arg(z.id).arg(j);
            const double fy = fy0 + j * (fh + gap);
            Panel& f = add(k + "f", QString("Ящик %1: фасад").arg(num), Orient::Front, fw, fh, fx0, fy, D, facadeMat);
            for (auto& e : f.edges) e = facadeEdge;
            placeHw("handle", {float(fx0 + fw / 2), float(fy + fh * 0.6), float(D + tf)});
            ++handles;

            const double by = y0 + j * cell + 20;     // низ короба
            const double bz = D - slideL;              // зад короба
            Panel& sl = add(k + "sl", QString("Ящик %1: бок левый").arg(num), Orient::Side, hb, slideL, x0 + clear, by,
                            bz, carcassMat);
            sl.edges[0] = sl.edges[1] = carcassEdge;
            Panel& sr = add(k + "sr", QString("Ящик %1: бок правый").arg(num), Orient::Side, hb, slideL,
                            x1 - clear - t, by, bz, carcassMat);
            sr.edges[0] = sr.edges[1] = carcassEdge;
            add(k + "fr", QString("Ящик %1: передняя стенка").arg(num), Orient::Front, bw - 2 * t, hb - 12,
                x0 + clear + t, by + 12, D - t, carcassMat);
            add(k + "bk", QString("Ящик %1: задняя стенка").arg(num), Orient::Front, bw - 2 * t, hb - 12,
                x0 + clear + t, by + 12, bz, carcassMat);
            Panel& bt = add(k + "bt", QString("Ящик %1: дно").arg(num), Orient::Horiz, bw, slideL, x0 + clear,
                            by - tb, bz, backMat);
            bt.grain = false;
            // направляющие: крепление к вертикальным деталям ниши
            placeHw("slide", {float(x0), float(by + 10), float(bz)}, {1, 0, 0}, {0, 1, 0}, {0, 0, float(slideL)});
            placeHw("slide", {float(x1), float(by + 10), float(bz)}, {-1, 0, 0}, {0, 1, 0}, {0, 0, float(slideL)});
            ++slides;
        }
    }

    void run()
    {
        // Корпус
        Panel& left = add("left", "Боковина левая", Orient::Side, H, D, 0, legs, 0, carcassMat);
        left.edges[1] = carcassEdge;
        Panel& right = add("right", "Боковина правая", Orient::Side, H, D, W - t, legs, 0, carcassMat);
        right.edges[1] = carcassEdge;
        for (double u : {t / 2, H - t / 2})
            for (double v : {50.0, D - 50}) {
                out[byKey["left"]].drills.append(drill("conf_face", FaceB, u, v));
                out[byKey["right"]].drills.append(drill("conf_face", FaceA, u, v));
                confirmats += 2;
            }
        Panel& bottom = add("bottom", "Дно", Orient::Horiz, W - 2 * t, D, t, legs, 0, carcassMat);
        bottom.edges[1] = carcassEdge;
        Panel& top = add("top", "Крыша", Orient::Horiz, W - 2 * t, D, t, legs + H - t, 0, carcassMat);
        top.edges[1] = carcassEdge;
        for (const char* key : {"bottom", "top"})
            for (int f : {Edge2, Edge3})
                for (double u : {50.0, D - 50}) out[byKey[key]].drills.append(drill("conf_edge", f, u, t / 2));
        if (back) {
            Panel& b = add("back", "Задняя стенка", Orient::Front, W, H, 0, legs, -tb, backMat);
            b.grain = false;
        }

        layout(zonesOf(m), t, W - t, legs + t, legs + H - t, {true, true, true, true}, "left", "right", 0);

        // Опоры
        int nLegs = 0;
        if (legs > 0) {
            QVector<double> xs{50, W - 50};
            if (W > 900) xs.insert(1, W / 2);
            for (double x : xs)
                for (double z : {50.0, D - 50}) {
                    placeHw("leg", {float(x), float(legs), float(z)}, {1, 0, 0}, {0, float(legs / 100), 0}, {0, 0, 1});
                    ++nLegs;
                }
        }

        // Заменяем детали и фурнитуру модуля
        pr.panels.erase(std::remove_if(pr.panels.begin(), pr.panels.end(),
                                       [&](const Panel& p) { return p.moduleId == m.id; }),
                        pr.panels.end());
        pr.panels += out;
        pr.hardware.erase(std::remove_if(pr.hardware.begin(), pr.hardware.end(),
                                         [&](const HardwareUse& h) { return h.moduleId == m.id; }),
                          pr.hardware.end());
        auto hw = [&](const QString& id, int q) {
            if (q <= 0) return;
            HardwareUse h;
            h.hwId = id;
            h.qtyExpr = QString::number(q);
            h.qty = q;
            h.group = m.name;
            h.moduleId = m.id;
            pr.hardware.append(h);
        };
        hw("confirmat", confirmats);
        hw("cap", confirmats);
        hw("shelf_pin", pins);
        hw("hinge", hinges);
        hw("handle", handles);
        hw("slide", slides);
        hw("leg", nLegs);
        pr.placements.erase(std::remove_if(pr.placements.begin(), pr.placements.end(),
                                           [&](const HardwarePlacement& h) { return h.moduleId == m.id; }),
                            pr.placements.end());
        pr.placements += place;
        pr.zoneBoxes.erase(std::remove_if(pr.zoneBoxes.begin(), pr.zoneBoxes.end(),
                                          [&](const ZoneBox& b) { return b.moduleId == m.id; }),
                           pr.zoneBoxes.end());
        pr.zoneBoxes += boxes;
    }
};

} // namespace

QStringList buildBox(Project& pr, Module& m, const Library& lib)
{
    Builder b(pr, m, lib);
    b.run();
    return b.errors;
}

QUuid addBox(Project& pr, const CabinetParams& cp, const Library& lib)
{
    Module m;
    m.name = cp.name;
    m.kind = "box";
    m.origin = cp.origin;
    auto P = [&](const char* n, double v, const char* c) {
        Param p;
        p.name = n;
        p.expr = numToExpr(v);
        p.comment = QString::fromUtf8(c);
        m.params.append(p);
    };
    P("W", cp.width, "Ширина корпуса");
    P("H", cp.height, "Высота корпуса");
    P("D", cp.depth, "Глубина корпуса");
    P("Legs", cp.legHeight, "Высота опор, 0 — без опор");
    P("Back", cp.back ? 1 : 0, "Задняя стенка: 1 — есть, 0 — нет");
    P("Gap", 3, "Зазор между фасадами");
    P("Side", 1, "Зазор фасада по краю корпуса");
    P("Recess", 20, "Отступ съёмных полок от фронта");
    m.genData = QJsonObject{{"carcassMat", cp.carcassMat}, {"backMat", cp.backMat}, {"facadeMat", cp.facadeMat},
                            {"carcassEdge", cp.carcassEdge}, {"facadeEdge", cp.facadeEdge}};
    Zone root;
    root.id = 1;
    root.shelves = cp.shelves;
    if (cp.doors == 1) root.front = 1;
    else if (cp.doors == 2) root.front = 2;
    else if (cp.doors > 2) {
        // больше двух дверей — делим перегородками, по двери на часть
        root.split = 1;
        root.shelves = 0;
        for (int i = 0; i < cp.doors; ++i) {
            Zone c;
            c.id = 2 + i;
            c.front = 1;
            c.hingeSide = i % 2;
            c.shelves = cp.shelves;
            root.children.append(c);
            root.sizes << "*";
        }
    }
    setZones(m, root);
    const QUuid id = m.id;
    pr.modules.append(m);
    regenerateProject(pr, lib);
    return id;
}

QString zoneSummary(const Module& m, const Zone& z, const Project& pr)
{
    QString s = QString("Ниша %1").arg(z.id);
    for (const auto& b : pr.zoneBoxes)
        if (b.moduleId == m.id && b.zoneId == z.id) {
            s += QString(": %1 × %2").arg(numToExpr(std::round(b.max.x() - b.min.x())),
                                          numToExpr(std::round(b.max.y() - b.min.y())));
            break;
        }
    QStringList what;
    if (z.split == 1 && !z.children.isEmpty()) what << QString("перегородок %1").arg(z.children.size() - 1);
    if (z.split == 2 && !z.children.isEmpty()) what << QString("неподв. полок %1").arg(z.children.size() - 1);
    if (z.shelves) what << QString("полок %1").arg(z.shelves);
    if (z.front == 1) what << "дверь";
    if (z.front == 2) what << "2 двери";
    if (z.front == 3) what << QString("ящиков %1").arg(z.drawers);
    if (!what.isEmpty()) s += " — " + what.join(", ");
    return s;
}

} // namespace fc
