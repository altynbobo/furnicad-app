#pragma once
// Гильотинный раскрой листов: каждый рез проходит через всю заготовку (как на форматно-раскроечном станке).
// Эвристика: детали по убыванию площади, «лучшее совпадение по короткой стороне», разбиение
// остатка так, чтобы сохранить самый крупный кусок.

#include "core/Project.h"

#include <QRectF>
#include <QStringList>

namespace fc {

struct PlacedPart {
    QUuid panelId;
    QString name;
    QString group;
    double x = 0, y = 0;        // от угла листа, мм (X — вдоль длины листа)
    double length = 0, width = 0; // как лежит на листе (с учётом поворота)
    bool rotated = false;
};

struct SheetLayout {
    QString materialId;
    double sheetLength = 0, sheetWidth = 0, trim = 0;
    QVector<PlacedPart> parts;
    QVector<QRectF> offcuts;    // свободные куски после раскроя
    double usedArea = 0;        // мм²
    double cutLength = 0;       // суммарная длина резов по деталям, мм (без обпила листа)
    double usage() const { return usedArea / (sheetLength * sheetWidth); }
};

struct NestingResult {
    QVector<SheetLayout> sheets;
    QStringList warnings;       // детали, которые не помещаются, нет материала и т.п.
    int sheetsOf(const QString& materialId) const;
};

NestingResult nestProject(const Project& pr, const Library& lib);

} // namespace fc
