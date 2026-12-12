#pragma once
// 3D-модели фурнитуры: загрузка OBJ и STL (текстовый и двоичный), встроенные простые модели.
// Соглашение для моделей фурнитуры: единицы — мм (иначе задайте масштаб), начало координат —
// точка крепления, Z — наружу от поверхности, на которую ставится фурнитура.

#include <QString>
#include <QVector3D>
#include <QVector>

namespace fc {

struct Mesh {
    QVector<QVector3D> tri;     // по 3 вершины на треугольник
    QVector3D bmin, bmax;
    bool isEmpty() const { return tri.isEmpty(); }
    void updateBounds();
};

Mesh loadObj(const QString& path, QString* error = nullptr);
Mesh loadStl(const QString& path, QString* error = nullptr);
Mesh loadMesh(const QString& path, QString* error = nullptr); // по расширению

// Встроенные модели: "handle", "hinge", "leg", "slide"
Mesh builtinMesh(const QString& name);

// Модель фурнитуры по полю HardwareItem::model («builtin:handle» или путь к файлу), с масштабом
Mesh meshForModel(const QString& model, double scale, QString* error = nullptr);

} // namespace fc
