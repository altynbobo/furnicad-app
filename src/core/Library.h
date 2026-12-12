#pragma once
// Библиотека материалов цеха: плиты, кромка, типы присадки, фурнитура, общие настройки.
// Хранится отдельно от проекта (library.json) — у каждого цеха своя.

#include <QString>
#include <QColor>
#include <QVector>
#include <QJsonObject>

namespace fc {

// Листовой материал (ЛДСП, МДФ, ХДФ, ДВП...)
struct SheetMaterial {
    QString id;
    QString name;
    double thickness = 16;      // мм
    double sheetLength = 2750;  // мм, вдоль текстуры
    double sheetWidth = 1830;   // мм
    double trim = 10;           // обпил края листа с каждой стороны, мм
    double pricePerSheet = 0;   // за лист
    QColor color = QColor(210, 190, 160);
    QString texture;            // путь к jpg/png (необязательно)
    bool hasGrain = true;       // есть направление текстуры — детали не поворачиваются при раскрое
};

// Кромочная лента
struct EdgeBand {
    QString id;
    QString name;
    double thickness = 0.4;     // мм — вычитается из размера детали
    double width = 19;          // мм
    double pricePerMeter = 0;
    double allowance = 0;       // припуск на фуговку с кромкуемой стороны, мм
    QColor color = QColor(200, 180, 150);
};

// Тип присадки (отверстия)
struct DrillType {
    QString id;
    QString name;
    double diameter = 5;
    double depth = 12;
    double pricePerHole = 0;    // стоимость сверления одного отверстия
};

// Фурнитура и сопутствующие материалы
struct HardwareItem {
    QString id;
    QString name;
    QString unit = "шт";
    double price = 0;
    QString article;            // артикул поставщика (для обновления цен из прайса)
    QString model;              // 3D-модель: путь к OBJ/STL или «builtin:handle» и т.п.
    double modelScale = 1;      // множитель к единицам файла (м → мм = 1000)
};

struct Settings {
    QString currency = "сом";
    double kerf = 4;                // пропил, мм
    double edgeOverhang = 20;       // запас кромки на каждую сторону, мм
    double cutPricePerMeter = 0;    // услуга распила, за погонный метр реза
    double edgingPricePerMeter = 0; // услуга кромкования, за метр
    double markupPercent = 0;       // наценка на итог, %
};

class Library {
public:
    QVector<SheetMaterial> materials;
    QVector<EdgeBand> edges;
    QVector<DrillType> drills;
    QVector<HardwareItem> hardware;
    Settings settings;

    const SheetMaterial* material(const QString& id) const;
    const EdgeBand* edge(const QString& id) const;
    const DrillType* drill(const QString& id) const;
    const HardwareItem* hw(const QString& id) const;

    QJsonObject toJson() const;
    static Library fromJson(const QJsonObject& o);

    bool load(const QString& path, QString* error = nullptr);
    bool save(const QString& path, QString* error = nullptr) const;

    // Стартовая библиотека, чтобы программа работала «из коробки».
    static Library defaults();

    // Добавить недостающие стандартные позиции (новые типы присадки/фурнитуры в новых версиях)
    void mergeMissingDefaults();
};

// Уникальный короткий id для новых записей библиотеки
QString makeId(const QString& prefix);

} // namespace fc
