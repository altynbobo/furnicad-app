// Консольный тест ядра: корпус → раскрой → смета, сохранение/загрузка.
#include "core/CabinetBuilder.h"
#include "core/Estimate.h"
#include "core/Expr.h"
#include "core/Skeleton.h"
#include "core/Mesh.h"
#include "core/PriceImport.h"
#include <QFile>

#include <QCoreApplication>
#include <QDir>
#include <QTextStream>
#include <cmath>

static int failures = 0;
#define CHECK(cond)                                                                   \
    do {                                                                              \
        if (!(cond)) {                                                                \
            QTextStream(stderr) << "FAIL: " #cond " (" __FILE__ ":" << __LINE__ << ")\n"; \
            ++failures;                                                               \
        }                                                                             \
    } while (0)

int main(int argc, char** argv)
{
    QCoreApplication app(argc, argv);
    QTextStream out(stdout);
    using namespace fc;

    const Library lib = Library::defaults();

    // Размер в раскрой: 2 мм кромка с припуском 1 мм → минус 1 мм на кромкуемую сторону
    {
        Panel p;
        p.length = 720; p.width = 560; p.materialId = "ldsp16_white";
        p.edges[1] = "pvc2_white";
        const CutSize cs = cutSizeOf(p, lib);
        CHECK(std::abs(cs.length - 720) < 1e-9);
        CHECK(std::abs(cs.width - 559) < 1e-9);
    }

    CabinetParams cp;
    cp.carcassMat = "ldsp16_white"; cp.backMat = "hdf3_white"; cp.facadeMat = "ldsp16_oak";
    cp.carcassEdge = "pvc04_white"; cp.facadeEdge = "pvc2_oak";
    cp.width = 800; cp.shelves = 2; cp.doors = 2; cp.legHeight = 100;
    Project pr;
    const QUuid modId = addCabinet(pr, cp, lib);
    CHECK(pr.panels.size() == 2 + 2 + 2 + 1 + 2);
    CHECK(pr.evaluate(lib).isEmpty());

    auto bounds = [&](float* maxX, float* minY, float* maxY) {
        *maxX = -1e9f; *maxY = -1e9f; *minY = 1e9f;
        for (const auto& p : pr.panels) {
            if (p.name.startsWith("Двер") || p.name.startsWith("Задн")) continue;
            const QVector3D s = sizeOf(p, lib);
            *maxX = std::max(*maxX, p.pos.x() + s.x());
            *maxY = std::max(*maxY, p.pos.y() + s.y());
            *minY = std::min(*minY, p.pos.y());
        }
    };
    // Габарит корпуса без задней стенки/дверей: 800×720×560 над опорами 100 мм
    float maxX, maxY, minY;
    bounds(&maxX, &minY, &maxY);
    CHECK(std::abs(maxX - 800) < 1e-3);
    CHECK(std::abs(minY - 100) < 1e-3);
    CHECK(std::abs(maxY - 820) < 1e-3);
    // Отверстия конфирмата левой боковины на наружной пласти (X = 0)
    {
        QVector3D pt, dir;
        const Panel& left = pr.panels[0];
        drillWorld(left, left.drills[0], lib, &pt, &dir);
        CHECK(std::abs(pt.x() - 0) < 1e-3);
        CHECK(dir.x() > 0);
    }

    // --- Параметрика: изменили W — всё пересчиталось по формулам
    {
        Project p2 = pr;
        Module* m = p2.module(modId);
        for (auto& x : m->params) if (x.name == "W") x.expr = "1000";
        regenerateProject(p2, lib);
        CHECK(p2.panels.size() == pr.panels.size()); // структура та же
        float mx, mn, my;
        std::swap(pr, p2); bounds(&mx, &mn, &my); std::swap(pr, p2);
        CHECK(std::abs(mx - 1000) < 1e-3);
        const Panel* bottom = nullptr;
        for (const auto& p : p2.panels) if (p.name == "Дно") bottom = &p;
        CHECK(bottom && std::abs(bottom->length - (1000 - 32)) < 1e-6);
        // Двери: (1000 - 2 - 3) / 2 = 497.5
        int doors = 0;
        for (const auto& p : p2.panels) if (p.name.startsWith("Дверь")) { ++doors; CHECK(std::abs(p.width - 497.5) < 1e-6); }
        CHECK(doors == 2);
        // Опоры для ширины > 900 — 6 шт
        for (const auto& h : p2.hardware) if (h.hwId == "leg") CHECK(std::abs(h.qty - 6) < 1e-9);

        // Ниши: перегородка делит корпус на две части, в левой — 3 ящика, в правой — полки и дверь
        {
            Module* mm = p2.module(modId);
            CHECK(applyBlock(*mm, 1, Block::ClearFront).isEmpty());
            CHECK(applyBlock(*mm, 1, Block::Partition, 1).isEmpty());
            const Zone root = zonesOf(*mm);
            CHECK(root.children.size() == 2);
            const int leftZ = root.children[0].id, rightZ = root.children[1].id;
            CHECK(root.children[0].shelves == 2);       // полки ушли в первую часть
            CHECK(applyBlock(*mm, leftZ, Block::Drawers, 3).isEmpty());
            CHECK(applyBlock(*mm, rightZ, Block::Shelves, 2).isEmpty());
            CHECK(applyBlock(*mm, rightZ, Block::Door).isEmpty());
            CHECK(!applyBlock(*mm, 1, Block::Shelves, 2).isEmpty()); // в разделённую нишу нельзя
            CHECK(setZoneSize(*mm, 1, 0, "450").isEmpty());
            const QUuid leftId = p2.panels[0].id;
            const QStringList e2 = regenerateProject(p2, lib);
            CHECK(e2.isEmpty());
            int drawers = 0, partitions = 0, doors = 0, shelves = 0;
            const Panel* part = nullptr;
            for (const auto& p : p2.panels) {
                if (p.name.endsWith(": фасад")) ++drawers;
                if (p.name.startsWith("Перегородка")) { ++partitions; part = &p; }
                if (p.name.startsWith("Дверь")) ++doors;
                if (p.name.startsWith("Полка ")) ++shelves;
            }
            CHECK(drawers == 3);
            CHECK(partitions == 1);
            CHECK(doors == 1);
            CHECK(shelves == 2);
            // перегородка стоит на 16 + 450 = 466 мм от левого края (origin X = 0)
            CHECK(part && std::abs(part->pos.x() - 466) < 1e-3);
            // полкодержатели правой ниши — в перегородке (пласть А) и правой боковине (пласть Б)
            int pinsInPartition = 0;
            for (const auto& d : part->drills) if (d.typeId == "pin5" && d.face == FaceA) ++pinsInPartition;
            CHECK(pinsInPartition == 4);
            CHECK(p2.find(leftId) != nullptr); // id боковины сохранился
            double slides = 0, hinges = 0;
            for (const auto& h : p2.hardware) {
                if (h.hwId == "slide") slides = h.qty;
                if (h.hwId == "hinge") hinges = h.qty;
            }
            CHECK(std::abs(slides - 3) < 1e-9);
            CHECK(std::abs(hinges - 2) < 1e-9);
            int hingePlaced = 0;
            for (const auto& h : p2.placements) if (h.hwId == "hinge") ++hingePlaced;
            CHECK(hingePlaced == 2);
            // нишу можно найти в 3D: корень + 2 части
            int boxes = 0;
            for (const auto& b : p2.zoneBoxes) if (b.moduleId == modId) ++boxes;
            CHECK(boxes == 3);
            // фасад ящиков: от X = 1 (край корпуса − Side) до 466 + 16/2 − Gap/2 = 472.5
            for (const auto& p : p2.panels)
                if (p.name == "Ящик 1: фасад") CHECK(std::abs(p.length - 471.5) < 1e-6);
        }

        // Параметр проекта и ссылка на него
        p2.params.append({"Глубина", "600", ""});
        for (auto& x : m->params) if (x.name == "D") x.expr = "Глубина - 40";
        regenerateProject(p2, lib);
        CHECK(std::abs(m->value("D") - 560) < 1e-9);

        // Цикл и ошибка
        m->params.append({"A", "B + 1", ""});
        m->params.append({"B", "A * 2", ""});
        const QStringList errs = regenerateProject(p2, lib);
        CHECK(!errs.isEmpty());
        CHECK(!m->param("A")->error.isEmpty());

        // Перемещение модуля: сдвинули origin — детали пошли вместе
        m->params.removeLast(); m->params.removeLast();
        const float x0 = p2.panels[0].pos.x();
        m->origin += QVector3D(250, 0, 0);
        regenerateProject(p2, lib);
        CHECK(std::abs(p2.panels[0].pos.x() - (x0 + 250)) < 1e-3);
    }
    CHECK(addOffset("W - t", 10) == "W - t + 10");
    CHECK(addOffset("W - t + 10", 5) == "W - t + 15");
    CHECK(addOffset("W - t + 10", -10) == "W - t");
    CHECK(addOffset("100", -30) == "70");
    CHECK(addOffset("(W + 10)", 5) == "(W + 10) + 5");

    // Раскрой: детали не пересекаются и лежат в пределах листа
    const NestingResult nest = nestProject(pr, lib);
    CHECK(nest.warnings.isEmpty());
    int placed = 0;
    for (const auto& s : nest.sheets) {
        for (int i = 0; i < s.parts.size(); ++i) {
            const auto& a = s.parts[i];
            CHECK(a.x >= s.trim - 1e-6 && a.y >= s.trim - 1e-6);
            CHECK(a.x + a.length <= s.sheetLength - s.trim + 1e-6);
            CHECK(a.y + a.width <= s.sheetWidth - s.trim + 1e-6);
            const QRectF ra(a.x, a.y, a.length, a.width);
            for (int j = i + 1; j < s.parts.size(); ++j) {
                const auto& b = s.parts[j];
                CHECK(!ra.intersects(QRectF(b.x, b.y, b.length, b.width)));
            }
            ++placed;
        }
        out << "Лист " << s.materialId << ": деталей " << s.parts.size()
            << ", использование " << QString::number(s.usage() * 100, 'f', 1) << "%\n";
    }
    CHECK(placed == pr.panels.size());

    // Большой тест раскроя: 60 случайных деталей
    {
        Project big;
        srand(1);
        for (int i = 0; i < 60; ++i) {
            Panel p;
            p.name = QString("P%1").arg(i);
            p.materialId = "ldsp16_white";
            p.length = 100 + rand() % 1500;
            p.width = 80 + rand() % 700;
            big.panels << p;
        }
        const auto n = nestProject(big, lib);
        int cnt = 0;
        for (const auto& s : n.sheets) {
            for (int i = 0; i < s.parts.size(); ++i) {
                const auto& a = s.parts[i];
                CHECK(a.x + a.length <= s.sheetLength - s.trim + 1e-6);
                CHECK(a.y + a.width <= s.sheetWidth - s.trim + 1e-6);
                for (int j = i + 1; j < s.parts.size(); ++j) {
                    const auto& b = s.parts[j];
                    CHECK(!QRectF(a.x, a.y, a.length, a.width).intersects(QRectF(b.x, b.y, b.length, b.width)));
                }
                ++cnt;
            }
        }
        CHECK(cnt == 60);
        double area = 0;
        for (const auto& p : big.panels) area += p.length * p.width;
        out << "60 деталей: листов " << n.sheets.size() << ", нижняя граница "
            << QString::number(area / (2730.0 * 1810.0), 'f', 2) << "\n";
    }

    // Смета
    const EstimateResult est = computeEstimate(pr, lib, &nest);
    CHECK(est.total > 0);
    for (const auto& l : est.lines)
        out << l.section << " | " << l.name << " | " << l.qty << " " << l.unit << " × " << l.price
            << " = " << l.sum() << "\n";
    out << "ИТОГО: " << est.total << " " << lib.settings.currency << "\n";

    // Сохранение и загрузка
    const QString path = QDir::temp().filePath("furnicad_test.fcad");
    pr.name = "Тест";
    CHECK(pr.save(path));
    Project pr2;
    CHECK(pr2.load(path));
    CHECK(pr2.panels.size() == pr.panels.size());
    CHECK(pr2.panels[0].drills.size() == pr.panels[0].drills.size());
    CHECK(pr2.panels.last().orient == Orient::FrontV);
    CHECK(pr2.hardware.size() == pr.hardware.size());
    CHECK(pr2.modules.size() == 1 && pr2.modules[0].params.size() == pr.modules[0].params.size());
    CHECK(pr2.modules[0].kind == "box");
    CHECK(pr2.evaluate(lib).isEmpty());
    CHECK(std::abs(pr2.panels[1].pos.x() - pr.panels[1].pos.x()) < 1e-3);
    const Library lib2 = Library::fromJson(lib.toJson());
    CHECK(lib2.materials.size() == lib.materials.size());
    CHECK(lib2.material("ldsp16_oak")->hasGrain);

    // --- Импорт прайса
    {
        QString err;
        const Table t = readTable(QString(TEST_DATA) + "/price_test.xlsx", &err);
        CHECK(err.isEmpty());
        CHECK(t.size() >= 308);
        const PriceMapping map = guessPriceMapping(t);
        CHECK(map.headerRow == 2);
        CHECK(map.colArticle == 1 && map.colName == 2 && map.colUnit == 3 && map.colPrice == 4);
        double v = 0;
        CHECK(parsePrice("1 250,00", &v) && std::abs(v - 1250) < 1e-9);
        CHECK(parsePrice("1,234.50 сом", &v) && std::abs(v - 1234.5) < 1e-9);
        Library L = Library::defaults();
        const int before = L.hardware.size();
        const PriceMergeResult r = mergePrice(L, t, map, true);
        out << "Прайс: обновлено " << r.updated << ", добавлено " << r.added << ", пропущено " << r.skipped << "\n";
        CHECK(r.updated == 4);            // петля, ручка, конфирмат, опора — по названию
        CHECK(r.added == 301);            // направляющие 450 (другое название) + 300 позиций
        CHECK(L.hardware.size() == before + 301);
        CHECK(std::abs(L.hw("handle")->price - 1250) < 1e-9);
        CHECK(L.hw("hinge")->article == "71B3550");
        // Повторный импорт находит по артикулу, ничего не добавляет
        const PriceMergeResult r2 = mergePrice(L, t, map, true, 1.1);
        CHECK(r2.added == 0 && r2.updated == 305);
        CHECK(std::abs(L.hw("hinge")->price - 215.05) < 1e-6);

        const Table c = readTable(QString(TEST_DATA) + "/price_test_1251.csv", &err);
        CHECK(c.size() == 3);
        CHECK(c.size() == 3 && c[2].size() == 3 && c[2][1] == "Опора; регулируемая 150 мм");
        const PriceMapping cm = guessPriceMapping(c);
        CHECK(cm.headerRow == 0 && cm.colPrice == 2);
        const PriceMergeResult r3 = mergePrice(L, c, cm, false);
        CHECK(r3.updated == 1 && r3.skipped == 1);
        CHECK(std::abs(L.hw("hinge")->price - 199.9) < 1e-9);
    }

    // --- 3D-модели
    {
        CHECK(!builtinMesh("handle").isEmpty() && !builtinMesh("hinge").isEmpty());
        const QString obj = QDir::temp().filePath("furnicad_t.obj");
        QFile f(obj);
        f.open(QIODevice::WriteOnly);
        f.write("v 0 0 0\nv 1 0 0\nv 1 1 0\nv 0 1 0\nf 1 2 3 4\nf -4 -2 -1\n");
        f.close();
        QString err;
        const Mesh m = meshForModel(obj, 1000, &err);
        CHECK(m.tri.size() == 9);
        CHECK(std::abs(m.bmax.x() - 1000) < 1e-3);
    }

    out << (failures ? "ОШИБОК: " + QString::number(failures) : QString("ВСЕ ПРОВЕРКИ ПРОЙДЕНЫ")) << "\n";
    return failures ? 1 : 0;
}
