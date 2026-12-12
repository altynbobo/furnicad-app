#pragma once
// Модель проекта: детали (панели) с кромкой и присадкой + фурнитура.
//
// Система координат (мм): X — вправо, Y — вверх, Z — к зрителю (фасад смотрит в +Z).
// У панели есть локальные оси: L (длина, вдоль текстуры), W (ширина), T (толщина).
// Ориентация задаёт, на какие мировые оси они ложатся:
//   Front  (фронтальная, задняя стенка/фасад): L=X, W=Y, T=Z
//   Horiz  (горизонтальная, дно/крыша/полка):  L=X, W=Z, T=Y
//   Side   (вертикальная боковина):             L=Y, W=Z, T=X
//   FrontV (фронтальная, текстура вертикально):  L=Y, W=X, T=Z  — фасады, двери
// pos — минимальный угол габарита детали в мировых координатах.

#include "core/Library.h"
#include "core/Expr.h"

#include <QJsonObject>
#include <QString>
#include <QUuid>
#include <QVector3D>
#include <QVector>
#include <array>

namespace fc {

enum class Orient { Front = 0, Horiz = 1, Side = 2, FrontV = 3 };

// Стороны детали для кромки:
//   0 — длинная сторона при W=0, 1 — длинная сторона при W=max,
//   2 — короткая сторона при L=0, 3 — короткая сторона при L=max.
// Грани для присадки: 0 — пласть А (T=max), 1 — пласть Б (T=0), 2..5 — торцы по сторонам 0..3.
enum Face { FaceA = 0, FaceB = 1, Edge0 = 2, Edge1 = 3, Edge2 = 4, Edge3 = 5 };

struct Drill {
    QString typeId;
    int face = FaceA;
    // Локальные координаты на грани, мм:
    //   пласть: u — вдоль L, v — вдоль W;
    //   торцы 0/1: u — вдоль L, v — вдоль T;  торцы 2/3: u — вдоль W, v — вдоль T.
    double u = 0, v = 0;        // вычисленные значения
    QString uExpr, vExpr;       // формулы (могут быть просто числами)
};

// Параметр: имя, формула, комментарий. value/error — результат вычисления.
struct Param {
    QString name;
    QString expr;
    QString comment;
    double value = 0;
    QString error;
};

// Модуль (корпус) — набор деталей с общими параметрами и началом координат.
// Формулы положения деталей модуля считаются от origin.
struct Module {
    QUuid id = QUuid::createUuid();
    QString name = "Модуль";
    QString kind;               // "cabinet" — построен генератором корпуса; пусто — свой
    QVector<Param> params;
    QVector3D origin;
    QJsonObject genData;        // данные генератора (материалы, кромка)
    QString structure;          // «подпись» структуры генератора: полки/двери/петли
    const Param* param(const QString& n) const;
    double value(const QString& n, double def = 0) const;
};

struct Panel {
    QUuid id = QUuid::createUuid();
    QString name = "Деталь";
    QString group;              // имя модуля (для отображения; синхронизируется с модулем)
    QUuid moduleId;             // модуль, пусто — деталь сама по себе
    Orient orient = Orient::Front;
    double length = 600;        // чистовой размер вдоль текстуры, мм
    double width = 400;         // чистовой размер поперёк, мм
    QVector3D pos;              // мм
    QString materialId;
    std::array<QString, 4> edges; // id кромки по сторонам 0..3, пусто — без кромки
    bool grain = true;          // учитывать направление текстуры при раскрое
    QVector<Drill> drills;

    // Формулы размеров и положения (положение — от начала модуля). Числа — тоже формулы.
    QString lengthExpr, widthExpr;
    std::array<QString, 3> posExpr;
    QString error;              // ошибка вычисления формул (не сохраняется)
    QString genKey;             // ключ детали, созданной генератором (чтобы сохранять id при перестройке)
};

// Ниша модуля в 3D — для подсветки и перетаскивания блоков (не сохраняется)
struct ZoneBox {
    QUuid moduleId;
    int zoneId = 0;
    QVector3D min, max;
    int depth = 0;              // глубина вложенности: при попадании выбирается самая глубокая
};

// Положение экземпляра фурнитуры в 3D (рассчитывается генератором, не сохраняется).
// Модель фурнитуры: мм, начало — точка крепления; оси X, Y, Z модели переходят в axisX/axisY/axisZ.
struct HardwarePlacement {
    QString hwId;
    QVector3D pos;
    QVector3D axisX{1, 0, 0}, axisY{0, 1, 0}, axisZ{0, 0, 1};
    QUuid moduleId;
};

struct HardwareUse {
    QString hwId;
    double qty = 1;
    QString group;
    QUuid moduleId;
    QString qtyExpr;            // формула количества, пусто — qty как есть
};

// Оси панели в мировых индексах (0=X, 1=Y, 2=Z)
struct Axes { int l, w, t; };
Axes axesOf(Orient o);

class Project {
public:
    QString name = "Новый проект";
    QVector<Param> params;      // параметры проекта (видны во всех модулях)
    QVector<Module> modules;
    QVector<Panel> panels;
    QVector<HardwareUse> hardware;
    QVector<HardwarePlacement> placements; // не сохраняется — пересоздаётся генераторами
    QVector<ZoneBox> zoneBoxes;            // не сохраняется

    Panel* find(const QUuid& id);
    Module* module(const QUuid& id);
    const Module* module(const QUuid& id) const;

    // Пересчитать все формулы: параметры проекта → параметры модулей → детали, отверстия, фурнитура.
    // Возвращает список ошибок. Структуру корпусов не меняет (см. regenerateProject).
    QStringList evaluate(const Library& lib);

    // Поиск значения имени для детали: t (толщина детали) → параметры модуля → параметры проекта
    VarLookup lookupFor(const Panel* p, const Module* m, const Library& lib) const;

    // Заполнить пустые формулы текущими числами (старые файлы, новые детали)
    void fillMissingExprs();
    const Panel* find(const QUuid& id) const;
    int indexOf(const QUuid& id) const;

    QJsonObject toJson() const;
    static Project fromJson(const QJsonObject& o);
    bool load(const QString& path, QString* error = nullptr);
    bool save(const QString& path, QString* error = nullptr) const;
};

// --- Геометрия и производные размеры (зависят от библиотеки)

double thicknessOf(const Panel& p, const Library& lib);   // из материала, по умолчанию 16
QVector3D sizeOf(const Panel& p, const Library& lib);     // габарит в мировых осях

// Размер детали в раскрой: чистовой минус толщина кромки плюс припуск на фуговку.
struct CutSize { double length, width; };
CutSize cutSizeOf(const Panel& p, const Library& lib);

// Длина стороны детали (для кромки)
double sideLength(const Panel& p, int side);

// Мировая точка центра отверстия и направление сверления (внутрь детали)
void drillWorld(const Panel& p, const Drill& d, const Library& lib, QVector3D* point, QVector3D* inward);

QString orientName(Orient o);

// Вычислить параметры по порядку зависимостей; ошибки и циклы пишутся в Param::error
void evalParams(QVector<Param>& ps, const VarLookup& parent);

// Добавить сдвиг к формуле: «W - t» + 10 → «W - t + 10»; «W - t + 10» + 5 → «W - t + 15»
QString addOffset(const QString& expr, double d);
QString faceName(int face);

} // namespace fc
