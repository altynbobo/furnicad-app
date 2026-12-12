#pragma once
// Параметрический корпус. Все размеры, положения и отверстия — формулы от параметров модуля:
//   W, H, D   — ширина, высота, глубина корпуса (без задней стенки и дверей)
//   Legs      — высота опор (0 — без опор)
//   Shelves   — число полок, Doors — число дверей, Back — задняя стенка (1/0)
//   Gap       — зазор между дверями, Side — зазор фасада по краю, Recess — отступ полок от фронта
//   t         — толщина самой детали (берётся из её материала)
// Конструкция: боковины на всю высоту, дно и крыша между боковинами (конфирматы),
// задняя стенка накладная, двери накладные.
//
// Если меняется число полок/дверей/петель — корпус перестраивается (детали создаются заново),
// иначе просто пересчитываются формулы.

#include "core/Project.h"

namespace fc {

struct CabinetParams {
    QString name = "Шкаф";
    double width = 600, height = 720, depth = 560;
    QString carcassMat, backMat, facadeMat;
    QString carcassEdge, facadeEdge;
    int shelves = 1;
    int doors = 1;          // 0 — открытый
    bool back = true;
    double legHeight = 0;   // 0 — без опор
    QVector3D origin;       // левый нижний задний угол корпуса (на полу)
};

// Создать корпус в проекте (модуль-скелет с нишами, см. Skeleton.h). Возвращает id модуля.
QUuid addCabinet(Project& pr, const CabinetParams& p, const Library& lib);

// Перестроить детали корпуса по его параметрам (ids деталей с теми же именами сохраняются)
void rebuildCabinet(Project& pr, Module& m, const Library& lib);

// Подпись структуры корпуса по текущим значениям параметров
QString cabinetStructure(const Module& m);

// Полный пересчёт проекта: формулы + перестройка корпусов, у которых изменилась структура.
QStringList regenerateProject(Project& pr, const Library& lib);

} // namespace fc
