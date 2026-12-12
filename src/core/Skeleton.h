#pragma once
// Модуль-скелет (как SWOODBox / iBox): корпус с деревом ниш.
//
// Корпус: боковины, дно, крыша, задняя стенка — по параметрам модуля W, H, D, Legs, Back.
// Внутренний объём — корневая ниша. Любую нишу можно:
//   • разделить перегородками (вертикально, по X) или неподвижными полками (горизонтально, по Y);
//     размеры частей — «*» (поровну из остатка), число или формула;
//   • заполнить съёмными полками на полкодержателях;
//   • закрыть одной/двумя дверями или ящиками (фасад перекрывает нишу, учитывая зазоры Gap/Side).
// Детали модуля генерируются заново при каждом изменении (id сохраняются по ключу genKey),
// фурнитура считается сама, её положения (петли, ручки, опоры, направляющие) идут в 3D.

#include "core/Project.h"

#include <QJsonObject>

namespace fc {

struct Zone {
    int id = 0;
    int split = 0;              // 0 — нет, 1 — перегородками (по X), 2 — неподвижными полками (по Y)
    QStringList sizes;          // размеры частей: «*» или формула (мм)
    QVector<Zone> children;     // слева направо / снизу вверх
    int shelves = 0;            // съёмные полки (только в неразделённой нише)
    int front = 0;              // 0 — нет, 1 — дверь, 2 — две двери, 3 — ящики
    int drawers = 0;            // число ящиков при front = 3
    int hingeSide = 0;          // одна дверь: 0 — петли слева, 1 — справа

    bool isLeaf() const { return split == 0 || children.isEmpty(); }
    Zone* find(int zid);
    const Zone* find(int zid) const;
    int maxId() const;
    QJsonObject toJson() const;
    static Zone fromJson(const QJsonObject& o);
};

// Блоки, которые вставляются в нишу
enum class Block {
    Partition,      // перегородки: count штук
    FixedShelf,     // неподвижные полки: count штук
    Shelves,        // съёмные полки: count штук
    Door,           // одна дверь
    DoubleDoor,     // две двери
    Drawers,        // ящики: count штук
    ClearFront,     // убрать фасад
    Clear           // очистить нишу полностью
};
QString blockName(Block b);
bool blockNeedsCount(Block b);

Zone zonesOf(const Module& m);
void setZones(Module& m, const Zone& root);

// Применить блок к нише. При ошибке возвращает текст причины.
QString applyBlock(Module& m, int zoneId, Block b, int count = 1);

// Сторона петель одиночной двери ниши: 0 — слева, 1 — справа
QString setHingeSide(Module& m, int zoneId, int side);

// Задать размер части разделённой ниши (index — номер части)
QString setZoneSize(Module& m, int zoneId, int index, const QString& expr);

// Создать модуль-скелет (корпус) в проекте. Корень: shelves съёмных полок и doors дверей.
struct CabinetParams;
QUuid addBox(Project& pr, const CabinetParams& p, const Library& lib);

// Построить детали, фурнитуру и ниши модуля-скелета (вызывается из regenerateProject)
QStringList buildBox(Project& pr, Module& m, const Library& lib);

// Описание ниши для интерфейса: «Ниша 3: 568 × 342, 2 полки, дверь»
QString zoneSummary(const Module& m, const Zone& z, const Project& pr);

} // namespace fc
