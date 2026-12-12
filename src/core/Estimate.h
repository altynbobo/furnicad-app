#pragma once
// Смета: материалы (по листам из раскроя), кромка, присадка, фурнитура, услуги, наценка.

#include "core/Nesting.h"

namespace fc {

struct EstimateLine {
    QString section;    // «Плитные материалы», «Кромка», «Присадка», «Фурнитура», «Услуги»
    QString name;
    QString unit;
    double qty = 0;
    double price = 0;
    double sum() const { return qty * price; }
};

struct EstimateResult {
    QVector<EstimateLine> lines;
    double subtotal = 0;
    double markup = 0;
    double total = 0;
    QStringList warnings;
};

// nest может быть nullptr — тогда листы считаются по площади (с округлением вверх).
EstimateResult computeEstimate(const Project& pr, const Library& lib, const NestingResult* nest);

// Экспорт
QString estimateToCsv(const EstimateResult& r, const Library& lib);   // разделитель «;», для Excel
QString estimateToHtml(const EstimateResult& r, const Project& pr, const Library& lib);

} // namespace fc
