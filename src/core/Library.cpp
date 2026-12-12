#include "core/Library.h"

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QUuid>

namespace fc {

QString makeId(const QString& prefix)
{
    return prefix + "_" + QUuid::createUuid().toString(QUuid::Id128).left(8);
}

template <class T>
static const T* findById(const QVector<T>& v, const QString& id)
{
    if (id.isEmpty()) return nullptr;
    for (const T& x : v)
        if (x.id == id) return &x;
    return nullptr;
}

const SheetMaterial* Library::material(const QString& id) const { return findById(materials, id); }
const EdgeBand* Library::edge(const QString& id) const { return findById(edges, id); }
const DrillType* Library::drill(const QString& id) const { return findById(drills, id); }
const HardwareItem* Library::hw(const QString& id) const { return findById(hardware, id); }

QJsonObject Library::toJson() const
{
    QJsonArray m, e, d, h;
    for (const auto& x : materials)
        m.append(QJsonObject{{"id", x.id}, {"name", x.name}, {"thickness", x.thickness},
                             {"sheetLength", x.sheetLength}, {"sheetWidth", x.sheetWidth},
                             {"trim", x.trim}, {"pricePerSheet", x.pricePerSheet},
                             {"color", x.color.name()}, {"texture", x.texture}, {"hasGrain", x.hasGrain}});
    for (const auto& x : edges)
        e.append(QJsonObject{{"id", x.id}, {"name", x.name}, {"thickness", x.thickness},
                             {"width", x.width}, {"pricePerMeter", x.pricePerMeter},
                             {"allowance", x.allowance}, {"color", x.color.name()}});
    for (const auto& x : drills)
        d.append(QJsonObject{{"id", x.id}, {"name", x.name}, {"diameter", x.diameter},
                             {"depth", x.depth}, {"pricePerHole", x.pricePerHole}});
    for (const auto& x : hardware)
        h.append(QJsonObject{{"id", x.id}, {"name", x.name}, {"unit", x.unit}, {"price", x.price},
                             {"article", x.article}, {"model", x.model}, {"modelScale", x.modelScale}});

    QJsonObject s{{"currency", settings.currency}, {"kerf", settings.kerf},
                  {"edgeOverhang", settings.edgeOverhang}, {"cutPricePerMeter", settings.cutPricePerMeter},
                  {"edgingPricePerMeter", settings.edgingPricePerMeter}, {"markupPercent", settings.markupPercent}};

    return QJsonObject{{"format", "furnicad-library"}, {"version", 1}, {"materials", m}, {"edges", e},
                       {"drills", d}, {"hardware", h}, {"settings", s}};
}

Library Library::fromJson(const QJsonObject& o)
{
    Library L;
    for (const auto& v : o["materials"].toArray()) {
        const auto x = v.toObject();
        SheetMaterial m;
        m.id = x["id"].toString();
        m.name = x["name"].toString();
        m.thickness = x["thickness"].toDouble(16);
        m.sheetLength = x["sheetLength"].toDouble(2750);
        m.sheetWidth = x["sheetWidth"].toDouble(1830);
        m.trim = x["trim"].toDouble(10);
        m.pricePerSheet = x["pricePerSheet"].toDouble();
        m.color = QColor(x["color"].toString("#d2bea0"));
        m.texture = x["texture"].toString();
        m.hasGrain = x["hasGrain"].toBool(true);
        L.materials.append(m);
    }
    for (const auto& v : o["edges"].toArray()) {
        const auto x = v.toObject();
        EdgeBand e;
        e.id = x["id"].toString();
        e.name = x["name"].toString();
        e.thickness = x["thickness"].toDouble(0.4);
        e.width = x["width"].toDouble(19);
        e.pricePerMeter = x["pricePerMeter"].toDouble();
        e.allowance = x["allowance"].toDouble();
        e.color = QColor(x["color"].toString("#c8b496"));
        L.edges.append(e);
    }
    for (const auto& v : o["drills"].toArray()) {
        const auto x = v.toObject();
        DrillType d;
        d.id = x["id"].toString();
        d.name = x["name"].toString();
        d.diameter = x["diameter"].toDouble(5);
        d.depth = x["depth"].toDouble(12);
        d.pricePerHole = x["pricePerHole"].toDouble();
        L.drills.append(d);
    }
    for (const auto& v : o["hardware"].toArray()) {
        const auto x = v.toObject();
        HardwareItem h;
        h.id = x["id"].toString();
        h.name = x["name"].toString();
        h.unit = x["unit"].toString("шт");
        h.price = x["price"].toDouble();
        h.article = x["article"].toString();
        h.model = x["model"].toString();
        h.modelScale = x["modelScale"].toDouble(1);
        L.hardware.append(h);
    }
    const auto s = o["settings"].toObject();
    L.settings.currency = s["currency"].toString("сом");
    L.settings.kerf = s["kerf"].toDouble(4);
    L.settings.edgeOverhang = s["edgeOverhang"].toDouble(20);
    L.settings.cutPricePerMeter = s["cutPricePerMeter"].toDouble();
    L.settings.edgingPricePerMeter = s["edgingPricePerMeter"].toDouble();
    L.settings.markupPercent = s["markupPercent"].toDouble();
    return L;
}

bool Library::load(const QString& path, QString* error)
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

bool Library::save(const QString& path, QString* error) const
{
    QFile f(path);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        if (error) *error = f.errorString();
        return false;
    }
    f.write(QJsonDocument(toJson()).toJson(QJsonDocument::Indented));
    return true;
}

Library Library::defaults()
{
    Library L;
    // Цены — примерные, цех заменит своими.
    L.materials = {
        {"ldsp16_white", "ЛДСП 16 Белый", 16, 2750, 1830, 10, 4200, QColor("#f2f2ee"), "", false},
        {"ldsp16_oak",   "ЛДСП 16 Дуб сонома", 16, 2750, 1830, 10, 4600, QColor("#c9a774"), "", true},
        {"ldsp16_anth",  "ЛДСП 16 Антрацит", 16, 2750, 1830, 10, 4800, QColor("#4a4d52"), "", false},
        {"mdf18_paint",  "МДФ 18 под покраску", 18, 2800, 2070, 10, 6500, QColor("#e9e4da"), "", false},
        {"hdf3_white",   "ХДФ 3 Белый", 3, 2800, 2070, 5, 1300, QColor("#f7f7f5"), "", false},
    };
    L.edges = {
        {"pvc04_white", "ПВХ 0.4×19 Белый", 0.4, 19, 8, 0, QColor("#f2f2ee")},
        {"pvc2_white",  "ПВХ 2×19 Белый", 2, 19, 18, 1, QColor("#f2f2ee")},
        {"pvc2_oak",    "ПВХ 2×19 Дуб сонома", 2, 19, 22, 1, QColor("#c9a774")},
        {"pvc2_anth",   "ПВХ 2×19 Антрацит", 2, 19, 22, 1, QColor("#4a4d52")},
    };
    L.drills = {
        {"conf_face", "Конфирмат, пласть Ø7", 7, 16, 3},
        {"conf_edge", "Конфирмат, торец Ø5", 5, 50, 4},
        {"pin5",      "Полкодержатель Ø5", 5, 12, 2},
        {"hinge35",   "Чашка петли Ø35", 35, 12, 15},
        {"dowel8",    "Шкант Ø8", 8, 30, 3},
        {"slide5",    "Крепление направляющей Ø5", 5, 12, 1},
    };
    L.hardware = {
        {"confirmat", "Конфирмат 7×50", "шт", 3, "", "", 1},
        {"shelf_pin", "Полкодержатель", "шт", 4, "", "", 1},
        {"hinge",     "Петля накладная с доводчиком", "шт", 180, "", "builtin:hinge", 1},
        {"handle",    "Ручка-скоба 128 мм", "шт", 120, "", "builtin:handle", 1},
        {"leg",       "Опора регулируемая 100 мм", "шт", 45, "", "builtin:leg", 1},
        {"cap",       "Заглушка конфирмата", "шт", 1, "", "", 1},
        {"slide",     "Направляющие шариковые (пара)", "компл", 350, "", "builtin:slide", 1},
    };
    L.settings.cutPricePerMeter = 25;
    L.settings.edgingPricePerMeter = 20;
    return L;
}

void Library::mergeMissingDefaults()
{
    const Library d = defaults();
    for (const auto& x : d.drills)
        if (!drill(x.id)) drills.append(x);
    for (const auto& x : d.hardware)
        if (!hw(x.id)) hardware.append(x);
}

} // namespace fc
