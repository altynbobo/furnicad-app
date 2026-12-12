#include "core/Project.h"

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <algorithm>
#include <QRegularExpression>
#include <functional>

namespace fc {

Axes axesOf(Orient o)
{
    switch (o) {
    case Orient::Front: return {0, 1, 2};
    case Orient::Horiz: return {0, 2, 1};
    case Orient::Side:  return {1, 2, 0};
    case Orient::FrontV: return {1, 0, 2};
    }
    return {0, 1, 2};
}

QString orientName(Orient o)
{
    switch (o) {
    case Orient::Front: return "Фронтальная";
    case Orient::Horiz: return "Горизонтальная";
    case Orient::Side:  return "Боковина";
    case Orient::FrontV: return "Фронтальная, вертик. текстура";
    }
    return {};
}

QString faceName(int face)
{
    static const char* names[] = {"Пласть А", "Пласть Б", "Торец 1 (длин.)", "Торец 2 (длин.)",
                                  "Торец 3 (корот.)", "Торец 4 (корот.)"};
    return (face >= 0 && face < 6) ? QString::fromUtf8(names[face]) : QString();
}

Panel* Project::find(const QUuid& id)
{
    for (auto& p : panels)
        if (p.id == id) return &p;
    return nullptr;
}

const Panel* Project::find(const QUuid& id) const
{
    for (const auto& p : panels)
        if (p.id == id) return &p;
    return nullptr;
}

int Project::indexOf(const QUuid& id) const
{
    for (int i = 0; i < panels.size(); ++i)
        if (panels[i].id == id) return i;
    return -1;
}

QJsonObject Project::toJson() const
{
    QJsonArray ps, hs;
    for (const auto& p : panels) {
        QJsonArray e, d;
        for (const auto& x : p.edges) e.append(x);
        for (const auto& x : p.drills)
            d.append(QJsonObject{{"type", x.typeId}, {"face", x.face}, {"u", x.u}, {"v", x.v},
                                 {"uExpr", x.uExpr}, {"vExpr", x.vExpr}});
        ps.append(QJsonObject{{"id", p.id.toString(QUuid::WithoutBraces)}, {"name", p.name},
                              {"group", p.group}, {"orient", int(p.orient)},
                              {"length", p.length}, {"width", p.width},
                              {"pos", QJsonArray{p.pos.x(), p.pos.y(), p.pos.z()}},
                              {"material", p.materialId}, {"edges", e}, {"grain", p.grain},
                              {"drills", d}, {"module", p.moduleId.isNull() ? QString() : p.moduleId.toString(QUuid::WithoutBraces)},
                              {"lengthExpr", p.lengthExpr}, {"widthExpr", p.widthExpr}, {"genKey", p.genKey},
                              {"posExpr", QJsonArray{p.posExpr[0], p.posExpr[1], p.posExpr[2]}}});
    }
    for (const auto& h : hardware)
        hs.append(QJsonObject{{"hw", h.hwId}, {"qty", h.qty}, {"group", h.group}, {"qtyExpr", h.qtyExpr},
                              {"module", h.moduleId.isNull() ? QString() : h.moduleId.toString(QUuid::WithoutBraces)}});
    auto paramsJson = [](const QVector<Param>& v) {
        QJsonArray a;
        for (const auto& x : v) a.append(QJsonObject{{"name", x.name}, {"expr", x.expr}, {"comment", x.comment}});
        return a;
    };
    QJsonArray ms;
    for (const auto& m : modules)
        ms.append(QJsonObject{{"id", m.id.toString(QUuid::WithoutBraces)}, {"name", m.name}, {"kind", m.kind},
                              {"params", paramsJson(m.params)},
                              {"origin", QJsonArray{m.origin.x(), m.origin.y(), m.origin.z()}},
                              {"genData", m.genData}, {"structure", m.structure}});
    return QJsonObject{{"format", "furnicad-project"}, {"version", 2}, {"name", name},
                       {"params", paramsJson(params)}, {"modules", ms},
                       {"panels", ps}, {"hardware", hs}};
}

Project Project::fromJson(const QJsonObject& o)
{
    Project pr;
    pr.name = o["name"].toString("Проект");
    for (const auto& v : o["panels"].toArray()) {
        const auto x = v.toObject();
        Panel p;
        const QUuid id(x["id"].toString());
        if (!id.isNull()) p.id = id;
        p.name = x["name"].toString();
        p.group = x["group"].toString();
        p.orient = Orient(std::clamp(x["orient"].toInt(), 0, 3));
        p.length = x["length"].toDouble(600);
        p.width = x["width"].toDouble(400);
        const auto pos = x["pos"].toArray();
        p.pos = QVector3D(pos.at(0).toDouble(), pos.at(1).toDouble(), pos.at(2).toDouble());
        p.materialId = x["material"].toString();
        const auto e = x["edges"].toArray();
        for (int i = 0; i < 4 && i < e.size(); ++i) p.edges[i] = e[i].toString();
        p.grain = x["grain"].toBool(true);
        for (const auto& dv : x["drills"].toArray()) {
            const auto d = dv.toObject();
            p.drills.append({d["type"].toString(), std::clamp(d["face"].toInt(), 0, 5),
                             d["u"].toDouble(), d["v"].toDouble(), d["uExpr"].toString(), d["vExpr"].toString()});
        }
        p.moduleId = QUuid(x["module"].toString());
        p.lengthExpr = x["lengthExpr"].toString();
        p.genKey = x["genKey"].toString();
        p.widthExpr = x["widthExpr"].toString();
        const auto pe = x["posExpr"].toArray();
        for (int i = 0; i < 3 && i < pe.size(); ++i) p.posExpr[i] = pe[i].toString();
        pr.panels.append(p);
    }
    for (const auto& v : o["hardware"].toArray()) {
        const auto x = v.toObject();
        pr.hardware.append({x["hw"].toString(), x["qty"].toDouble(1), x["group"].toString(),
                            QUuid(x["module"].toString()), x["qtyExpr"].toString()});
    }
    auto readParams = [](const QJsonArray& a) {
        QVector<Param> v;
        for (const auto& pv : a) {
            const auto o = pv.toObject();
            Param p;
            p.name = o["name"].toString();
            p.expr = o["expr"].toString();
            p.comment = o["comment"].toString();
            v.append(p);
        }
        return v;
    };
    pr.params = readParams(o["params"].toArray());
    for (const auto& v : o["modules"].toArray()) {
        const auto x = v.toObject();
        Module m;
        const QUuid id(x["id"].toString());
        if (!id.isNull()) m.id = id;
        m.name = x["name"].toString();
        m.kind = x["kind"].toString();
        m.params = readParams(x["params"].toArray());
        const auto og = x["origin"].toArray();
        m.origin = QVector3D(og.at(0).toDouble(), og.at(1).toDouble(), og.at(2).toDouble());
        m.genData = x["genData"].toObject();
        m.structure = x["structure"].toString();
        pr.modules.append(m);
    }
    pr.fillMissingExprs();
    return pr;
}

bool Project::load(const QString& path, QString* error)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) {
        if (error) *error = f.errorString();
        return false;
    }
    QJsonParseError pe;
    const auto doc = QJsonDocument::fromJson(f.readAll(), &pe);
    if (pe.error != QJsonParseError::NoError || !doc.isObject()) {
        if (error) *error = pe.errorString();
        return false;
    }
    *this = fromJson(doc.object());
    return true;
}

bool Project::save(const QString& path, QString* error) const
{
    QFile f(path);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        if (error) *error = f.errorString();
        return false;
    }
    f.write(QJsonDocument(toJson()).toJson(QJsonDocument::Indented));
    return true;
}

double thicknessOf(const Panel& p, const Library& lib)
{
    const auto* m = lib.material(p.materialId);
    return m ? m->thickness : 16.0;
}

QVector3D sizeOf(const Panel& p, const Library& lib)
{
    const Axes a = axesOf(p.orient);
    QVector3D s;
    s[a.l] = float(p.length);
    s[a.w] = float(p.width);
    s[a.t] = float(thicknessOf(p, lib));
    return s;
}

CutSize cutSizeOf(const Panel& p, const Library& lib)
{
    auto reduce = [&](int side) {
        const auto* e = lib.edge(p.edges[side]);
        return e ? e->thickness - e->allowance : 0.0;
    };
    // Стороны 0/1 идут вдоль длины — уменьшают ширину; стороны 2/3 — уменьшают длину.
    return {p.length - reduce(2) - reduce(3), p.width - reduce(0) - reduce(1)};
}

double sideLength(const Panel& p, int side)
{
    return side < 2 ? p.length : p.width;
}

void drillWorld(const Panel& p, const Drill& d, const Library& lib, QVector3D* point, QVector3D* inward)
{
    const Axes a = axesOf(p.orient);
    const double t = thicknessOf(p, lib);
    double l = 0, w = 0, tt = 0; // локальные координаты точки
    int dirAxis = a.t;
    float dirSign = -1;
    switch (d.face) {
    case FaceA: l = d.u; w = d.v; tt = t; dirAxis = a.t; dirSign = -1; break;
    case FaceB: l = d.u; w = d.v; tt = 0; dirAxis = a.t; dirSign = +1; break;
    case Edge0: l = d.u; w = 0; tt = d.v; dirAxis = a.w; dirSign = +1; break;
    case Edge1: l = d.u; w = p.width; tt = d.v; dirAxis = a.w; dirSign = -1; break;
    case Edge2: l = 0; w = d.u; tt = d.v; dirAxis = a.l; dirSign = +1; break;
    case Edge3: l = p.length; w = d.u; tt = d.v; dirAxis = a.l; dirSign = -1; break;
    }
    QVector3D pt = p.pos;
    pt[a.l] += float(l);
    pt[a.w] += float(w);
    pt[a.t] += float(tt);
    QVector3D dir;
    dir[dirAxis] = dirSign;
    if (point) *point = pt;
    if (inward) *inward = dir;
}

// --- Параметры и формулы

const Param* Module::param(const QString& n) const
{
    for (const auto& p : params)
        if (p.name == n) return &p;
    return nullptr;
}

double Module::value(const QString& n, double def) const
{
    const Param* p = param(n);
    return (p && p->error.isEmpty()) ? p->value : def;
}

Module* Project::module(const QUuid& id)
{
    if (id.isNull()) return nullptr;
    for (auto& m : modules)
        if (m.id == id) return &m;
    return nullptr;
}

const Module* Project::module(const QUuid& id) const
{
    if (id.isNull()) return nullptr;
    for (const auto& m : modules)
        if (m.id == id) return &m;
    return nullptr;
}

void evalParams(QVector<Param>& ps, const VarLookup& parent)
{
    QHash<QString, int> idx;
    for (int i = 0; i < ps.size(); ++i) {
        ps[i].error.clear();
        if (!isValidParamName(ps[i].name)) ps[i].error = "недопустимое имя";
        else if (idx.contains(ps[i].name)) ps[i].error = "имя повторяется";
        else idx.insert(ps[i].name, i);
    }
    QVector<int> state(ps.size(), 0); // 0 — не считали, 1 — считаем, 2 — готово
    std::function<double(int, bool*)> ev = [&](int i, bool* ok) -> double {
        if (state[i] == 2) { *ok = ps[i].error.isEmpty(); return ps[i].value; }
        if (state[i] == 1) { ps[i].error = "циклическая ссылка"; *ok = false; return 0; }
        state[i] = 1;
        if (ps[i].error.isEmpty()) {
            const ExprResult r = evalExpr(ps[i].expr, [&](const QString& n, bool* ok2) -> double {
                if (n == ps[i].name) { *ok2 = false; return 0; }
                if (idx.contains(n)) {
                    const double v = ev(idx[n], ok2);
                    return v;
                }
                if (parent) return parent(n, ok2);
                *ok2 = false;
                return 0;
            });
            if (r.ok) ps[i].value = r.value;
            else if (ps[i].error.isEmpty()) ps[i].error = r.error;
        }
        state[i] = 2;
        *ok = ps[i].error.isEmpty();
        return ps[i].value;
    };
    for (int i = 0; i < ps.size(); ++i) {
        bool ok = false;
        ev(i, &ok);
    }
}

VarLookup Project::lookupFor(const Panel* p, const Module* m, const Library& lib) const
{
    const double t = p ? thicknessOf(*p, lib) : 0;
    return [this, p, m, t](const QString& n, bool* ok) -> double {
        if (p && n == "t") { *ok = true; return t; }
        if (m)
            for (const auto& x : m->params)
                if (x.name == n) { *ok = x.error.isEmpty(); return x.value; }
        for (const auto& x : params)
            if (x.name == n) { *ok = x.error.isEmpty(); return x.value; }
        *ok = false;
        return 0;
    };
}

QStringList Project::evaluate(const Library& lib)
{
    QStringList errors;
    evalParams(params, nullptr);
    for (const auto& p : params)
        if (!p.error.isEmpty()) errors << QString("Параметр проекта %1: %2").arg(p.name, p.error);

    const VarLookup global = lookupFor(nullptr, nullptr, lib);
    for (auto& m : modules) {
        evalParams(m.params, global);
        for (const auto& p : m.params)
            if (!p.error.isEmpty()) errors << QString("%1 / %2: %3").arg(m.name, p.name, p.error);
    }

    for (auto& p : panels) {
        p.error.clear();
        const Module* m = module(p.moduleId);
        if (m) p.group = m->name;
        const VarLookup vars = lookupFor(&p, m, lib);
        auto calc = [&](const QString& expr, double fallback, const char* what) {
            if (expr.trimmed().isEmpty()) return fallback;
            const ExprResult r = evalExpr(expr, vars);
            if (!r.ok) {
                if (p.error.isEmpty()) p.error = QString("%1: %2").arg(QString::fromUtf8(what), r.error);
                return fallback;
            }
            return r.value;
        };
        const QVector3D origin = m ? m->origin : QVector3D();
        p.length = std::max(1.0, calc(p.lengthExpr, p.length, "длина"));
        p.width = std::max(1.0, calc(p.widthExpr, p.width, "ширина"));
        static const char* axisNames[] = {"X", "Y", "Z"};
        for (int i = 0; i < 3; ++i)
            p.pos[i] = float(origin[i] + calc(p.posExpr[i], p.pos[i] - origin[i], axisNames[i]));
        for (auto& d : p.drills) {
            d.u = calc(d.uExpr, d.u, "отверстие u");
            d.v = calc(d.vExpr, d.v, "отверстие v");
        }
        if (!p.error.isEmpty()) errors << QString("«%1»: %2").arg(p.name, p.error);
    }

    for (auto& h : hardware) {
        const Module* m = module(h.moduleId);
        if (m) h.group = m->name;
        if (h.qtyExpr.trimmed().isEmpty()) continue;
        const ExprResult r = evalExpr(h.qtyExpr, lookupFor(nullptr, m, lib));
        if (r.ok) h.qty = std::max(0.0, r.value);
        else errors << QString("Фурнитура %1: %2").arg(h.hwId, r.error);
    }
    return errors;
}

void Project::fillMissingExprs()
{
    for (auto& p : panels) {
        const Module* m = module(p.moduleId);
        const QVector3D origin = m ? m->origin : QVector3D();
        if (p.lengthExpr.isEmpty()) p.lengthExpr = numToExpr(p.length);
        if (p.widthExpr.isEmpty()) p.widthExpr = numToExpr(p.width);
        for (int i = 0; i < 3; ++i)
            if (p.posExpr[i].isEmpty()) p.posExpr[i] = numToExpr(p.pos[i] - origin[i]);
        for (auto& d : p.drills) {
            if (d.uExpr.isEmpty()) d.uExpr = numToExpr(d.u);
            if (d.vExpr.isEmpty()) d.vExpr = numToExpr(d.v);
        }
    }
}

QString addOffset(const QString& expr, double d)
{
    double v = 0;
    if (isPlainNumber(expr, &v)) return numToExpr(v + d);
    // Хвост « + 10» / « - 10» — меняем число
    static const QRegularExpression tail(R"(^(.*?)\s*([+-])\s*(\d+(?:[.,]\d+)?)\s*$)");
    const auto mt = tail.match(expr);
    if (mt.hasMatch() && !mt.captured(1).trimmed().isEmpty()) {
        const QString head = mt.captured(1).trimmed();
        // хвост не должен быть внутри скобок: проверим баланс головы
        if (head.count('(') == head.count(')')) {
            double n = QString(mt.captured(3)).replace(',', '.').toDouble();
            if (mt.captured(2) == "-") n = -n;
            n += d;
            if (std::abs(n) < 1e-9) return head;
            return head + (n > 0 ? " + " : " - ") + numToExpr(std::abs(n));
        }
    }
    return expr.trimmed() + (d > 0 ? " + " : " - ") + numToExpr(std::abs(d));
}

} // namespace fc
