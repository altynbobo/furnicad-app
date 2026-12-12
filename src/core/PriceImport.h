#pragma once
// Импорт прайса фурнитуры из Excel (.xlsx) и CSV в библиотеку.
// xlsx читается без сторонних библиотек: свой распаковщик zip/deflate + разбор XML первого листа.
// CSV: разделитель «;», «,» или табуляция определяется сам, кодировка — UTF-8 или Windows-1251.

#include "core/Library.h"

#include <QStringList>
#include <QVector>

namespace fc {

using Table = QVector<QStringList>;

Table readXlsx(const QString& path, QString* error = nullptr);  // первый лист
Table readCsv(const QString& path, QString* error = nullptr);
Table readTable(const QString& path, QString* error = nullptr); // по расширению

// Распаковка deflate (RFC 1951) — используется для xlsx; открыта для тестов
QByteArray inflateRaw(const QByteArray& data, bool* ok = nullptr);

struct PriceMapping {
    int headerRow = -1;          // строка заголовков; данные — после неё
    int colArticle = -1;
    int colName = -1;
    int colUnit = -1;
    int colPrice = -1;
};

// Угадать строку заголовков и колонки по словам «артикул», «наименование», «ед.», «цена»
PriceMapping guessPriceMapping(const Table& t);

// Число из ячейки прайса: «1 234,50 сом» → 1234.5
bool parsePrice(const QString& s, double* value);

struct PriceMergeResult {
    int updated = 0;
    int added = 0;
    int skipped = 0;
};

// Слить прайс в фурнитуру библиотеки: совпадение по артикулу, иначе по наименованию.
// addNew — добавлять отсутствующие позиции; multiplier — пересчёт цены (курс, наценка).
PriceMergeResult mergePrice(Library& lib, const Table& t, const PriceMapping& map, bool addNew,
                            double multiplier = 1.0);

} // namespace fc
