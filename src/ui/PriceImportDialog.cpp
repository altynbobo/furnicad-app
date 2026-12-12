#include "ui/PriceImportDialog.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QMessageBox>
#include <QPushButton>
#include <QSpinBox>
#include <QTableWidget>
#include <QVBoxLayout>

using namespace fc;

static QString colLetter(int c)
{
    QString s;
    for (++c; c > 0; c = (c - 1) / 26) s.prepend(QChar('A' + (c - 1) % 26));
    return s;
}

PriceImportDialog::PriceImportDialog(const Library& lib, QWidget* parent) : QDialog(parent), m_lib(lib)
{
    setWindowTitle("Импорт прайса фурнитуры");
    resize(1000, 640);
    auto* lay = new QVBoxLayout(this);

    auto* top = new QHBoxLayout;
    auto* pick = new QPushButton("Выбрать файл…");
    m_file = new QLabel("Файл не выбран (Excel .xlsx или .csv)");
    top->addWidget(pick);
    top->addWidget(m_file, 1);
    lay->addLayout(top);

    m_preview = new QTableWidget;
    m_preview->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_preview->horizontalHeader()->setDefaultSectionSize(140);
    lay->addWidget(m_preview, 1);

    auto* form = new QFormLayout;
    m_header = new QSpinBox;
    m_header->setRange(0, 1000);
    m_header->setSpecialValueText("нет заголовка");
    m_article = new QComboBox;
    m_name = new QComboBox;
    m_unit = new QComboBox;
    m_price = new QComboBox;
    m_addNew = new QCheckBox("Добавлять позиции, которых нет в библиотеке");
    m_addNew->setChecked(true);
    m_mult = new QDoubleSpinBox;
    m_mult->setRange(0.0001, 100000);
    m_mult->setDecimals(4);
    m_mult->setValue(1);
    m_mult->setToolTip("Цена из прайса умножается на это число: курс валюты, наценка (1.2 = +20%)");
    form->addRow("Строка заголовков", m_header);
    form->addRow("Артикул", m_article);
    form->addRow("Наименование", m_name);
    form->addRow("Единица", m_unit);
    form->addRow("Цена", m_price);
    form->addRow("Множитель цены", m_mult);
    form->addRow(m_addNew);
    lay->addLayout(form);

    m_status = new QLabel("Совпадение ищется по артикулу, затем по наименованию. Цены совпавших позиций обновляются.");
    m_status->setWordWrap(true);
    lay->addWidget(m_status);

    auto* bb = new QDialogButtonBox;
    auto* ok = bb->addButton("Импортировать", QDialogButtonBox::AcceptRole);
    ok->setAutoDefault(false);
    ok->setDefault(false);
    ok->setEnabled(false);
    m_ok = ok;
    bb->addButton(QDialogButtonBox::Cancel);
    lay->addWidget(bb);

    connect(pick, &QPushButton::clicked, this, [this] {
        const QString f = QFileDialog::getOpenFileName(this, "Прайс", QString(), "Прайс (*.xlsx *.xlsm *.csv *.txt)");
        if (!f.isEmpty()) openFile(f);
    });
    connect(m_header, &QSpinBox::valueChanged, this, &PriceImportDialog::updatePreview);
    for (auto* c : {m_article, m_name, m_unit, m_price})
        connect(c, &QComboBox::currentIndexChanged, this, &PriceImportDialog::updatePreview);
    connect(ok, &QPushButton::clicked, this, &PriceImportDialog::apply);
    connect(bb, &QDialogButtonBox::rejected, this, &QDialog::reject);
}

bool PriceImportDialog::openFile(const QString& path)
{
    QString err;
    const Table t = readTable(path, &err);
    if (t.isEmpty()) {
        QMessageBox::warning(this, "Импорт", "Не удалось прочитать файл:\n" + (err.isEmpty() ? "пусто" : err));
        return false;
    }
    m_table = t;
    m_ok->setEnabled(true);
    m_file->setText(QString("%1 — строк: %2").arg(QFileInfo(path).fileName()).arg(t.size()));
    fillColumns();
    const PriceMapping g = guessPriceMapping(t);
    m_header->blockSignals(true);
    m_header->setValue(g.headerRow + 1);
    m_header->blockSignals(false);
    auto sel = [](QComboBox* c, int col) { c->setCurrentIndex(std::max(0, c->findData(col))); };
    sel(m_article, g.colArticle);
    sel(m_name, g.colName);
    sel(m_unit, g.colUnit);
    sel(m_price, g.colPrice);
    updatePreview();
    return true;
}

void PriceImportDialog::fillColumns()
{
    int cols = 0;
    for (const auto& r : m_table) cols = std::max(cols, int(r.size()));
    for (auto* c : {m_article, m_name, m_unit, m_price}) {
        c->blockSignals(true);
        c->clear();
        c->addItem("— нет —", -1);
        for (int i = 0; i < cols; ++i) c->addItem(QString("Колонка %1").arg(colLetter(i)), i);
        c->blockSignals(false);
    }
}

PriceMapping PriceImportDialog::mapping() const
{
    PriceMapping m;
    m.headerRow = m_header->value() - 1;
    auto col = [](const QComboBox* c) { return c->currentData().isValid() ? c->currentData().toInt() : -1; };
    m.colArticle = col(m_article);
    m.colName = col(m_name);
    m.colUnit = col(m_unit);
    m.colPrice = col(m_price);
    return m;
}

void PriceImportDialog::updatePreview()
{
    const PriceMapping m = mapping();
    int cols = 0;
    for (const auto& r : m_table) cols = std::max(cols, int(r.size()));
    const int rows = std::min<int>(m_table.size(), 80);
    m_preview->clear();
    m_preview->setRowCount(rows);
    m_preview->setColumnCount(cols);
    QStringList hdr;
    for (int i = 0; i < cols; ++i) {
        QString h = colLetter(i);
        if (i == m.colArticle) h += " · Артикул";
        if (i == m.colName) h += " · Наименование";
        if (i == m.colUnit) h += " · Ед.";
        if (i == m.colPrice) h += " · Цена";
        hdr << h;
    }
    m_preview->setHorizontalHeaderLabels(hdr);
    for (int r = 0; r < rows; ++r) {
        for (int c = 0; c < m_table[r].size(); ++c) {
            auto* it = new QTableWidgetItem(m_table[r][c]);
            if (r == m.headerRow) {
                QFont f = it->font();
                f.setBold(true);
                it->setFont(f);
                it->setBackground(QColor(225, 235, 250));
            } else if (r < m.headerRow) {
                it->setForeground(QColor(150, 150, 150));
            }
            m_preview->setItem(r, c, it);
        }
    }
}

void PriceImportDialog::apply()
{
    const PriceMapping m = mapping();
    if (m.colPrice < 0 || (m.colName < 0 && m.colArticle < 0)) {
        QMessageBox::warning(this, "Импорт", "Укажите колонку цены и колонку наименования или артикула.");
        return;
    }
    const PriceMergeResult r = mergePrice(m_lib, m_table, m, m_addNew->isChecked(), m_mult->value());
    QMessageBox::information(this, "Импорт прайса",
                             QString("Обновлено цен: %1\nДобавлено позиций: %2\nПропущено строк: %3")
                                 .arg(r.updated).arg(r.added).arg(r.skipped));
    accept();
}
