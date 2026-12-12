#pragma once
// Вычислитель формул для параметров и размеров деталей.
//
// Поддерживается: числа (точка или запятая), + - * / ^ %, скобки, унарный минус,
// сравнения < > <= >= == != (дают 1 или 0), логика && || !,
// функции: min(a,b,...), max(...), abs, round(x[,шаг]), floor(x[,шаг]), ceil(x[,шаг]),
//          sqrt, sin/cos/tan (в градусах), if(условие, да, нет), clamp(x,a,b).
// Имена переменных: буквы (латиница и кириллица), цифры, «_», начинаются с буквы.
// Пример: (W - 2*t - Gap*(Doors-1)) / Doors

#include <QHash>
#include <QString>
#include <QStringList>
#include <functional>

namespace fc {

// Возвращает значение переменной; ok=false, если такой переменной нет.
using VarLookup = std::function<double(const QString& name, bool* ok)>;

struct ExprResult {
    double value = 0;
    bool ok = true;
    QString error;
};

ExprResult evalExpr(const QString& expr, const VarLookup& vars);

// Имена переменных, встречающихся в выражении (без функций)
QStringList exprVariables(const QString& expr);

// Выражение — просто число? (тогда его можно хранить без формулы)
bool isPlainNumber(const QString& expr, double* value = nullptr);

// Корректное имя параметра
bool isValidParamName(const QString& name);

// Короткая запись числа для поля формулы: 568, 397.5
QString numToExpr(double v);

} // namespace fc
