#include "ui/LibraryDialog.h"
#include "ui/PriceImportDialog.h"

#include <QColorDialog>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFileDialog>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLineEdit>
#include <QPushButton>
#include <QTabWidget>
#include <QTableWidget>
#include <QVBoxLayout>

using namespace fc;

namespace {

enum MatCol { M_Name, M_Thick, M_Len, M_Wid, M_Trim, M_Price, M_Color, M_Tex, M_Grain };
enum EdgeCol { E_Name, E_Thick, E_Wid, E_Price, E_Allow, E_Color };
enum DrillCol { D_Name, D_Diam, D_Depth, D_Price };
enum HwCol { H_Name, H_Unit, H_Price, H_Article, H_Model, H_Scale };

QTableWidgetItem* textItem(const QString& s, const QString& id = {})
{
    auto* it = new QTableWidgetItem(s);
    if (!id.isEmpty()) it->setData(Qt::UserRole, id);
    return it;
}

QTableWidgetItem* numItem(double v)
{
    auto* it = new QTableWidgetItem;
    it->setData(Qt::EditRole, v);
    return it;
}

QTableWidgetItem* colorItem(const QColor& c)
{
    auto* it = new QTableWidgetItem(c.name());
    it->setBackground(c);
    it->setForeground(c.lightness() < 128 ? Qt::white : Qt::black);
    it->setFlags(it->flags() & ~Qt::ItemIsEditable);
    return it;
}

QTableWidgetItem* checkItem(bool on)
{
    auto* it = new QTableWidgetItem;
    it->setFlags((it->flags() | Qt::ItemIsUserCheckable) & ~Qt::ItemIsEditable);
    it->setCheckState(on ? Qt::Checked : Qt::Unchecked);
    return it;
}

QString str(QTableWidget* t, int r, int c) { return t->item(r, c) ? t->item(r, c)->text().trimmed() : QString(); }
double num(QTableWidget* t, int r, int c)
{
    return t->item(r, c) ? t->item(r, c)->data(Qt::EditRole).toString().replace(',', '.').toDouble() : 0.0;
}
QString idOf(QTableWidget* t, int r, const QString& prefix)
{
    const QString id = t->item(r, 0) ? t->item(r, 0)->data(Qt::UserRole).toString() : QString();
    return id.isEmpty() ? makeId(prefix) : id;
}

QDoubleSpinBox* spin(double v, double max, const QString& suffix)
{
    auto* s = new QDoubleSpinBox;
    s->setRange(0, max);
    s->setDecimals(2);
    s->setValue(v);
    s->setSuffix(suffix);
    return s;
}

} // namespace

LibraryDialog::LibraryDialog(const Library& lib, QWidget* parent) : QDialog(parent), m_src(lib)
{
    setWindowTitle("Библиотека материалов");
    resize(980, 560);
    auto* lay = new QVBoxLayout(this);
    auto* tabs = new QTabWidget;
    lay->addWidget(tabs);

    m_mat = makeTable({"Название", "Толщина, мм", "Длина листа", "Ширина листа", "Обпил, мм", "Цена за лист",
                       "Цвет", "Текстура (файл)", "Направл. текстуры"});
    m_edge = makeTable({"Название", "Толщина, мм", "Ширина, мм", "Цена за м", "Припуск на фуговку, мм", "Цвет"});
    m_drill = makeTable({"Название", "Диаметр, мм", "Глубина, мм", "Цена за отв."});
    m_hw = makeTable({"Название", "Ед.", "Цена", "Артикул", "3D-модель (OBJ/STL)", "Масштаб"});

    auto addTab = [&](QTableWidget* t, const QString& title, const QString& hint) {
        auto* w = new QWidget;
        auto* v = new QVBoxLayout(w);
        v->addWidget(t);
        auto* h = new QHBoxLayout;
        auto* add = new QPushButton("Добавить");
        auto* del = new QPushButton("Удалить строку");
        h->addWidget(add);
        h->addWidget(del);
        if (t == m_hw) {
            auto* model = new QPushButton("3D-модель…");
            auto* noModel = new QPushButton("Убрать модель");
            auto* price = new QPushButton("Импорт прайса (Excel/CSV)…");
            h->addWidget(model);
            h->addWidget(noModel);
            h->addWidget(price);
            connect(model, &QPushButton::clicked, this, [this] {
                const int r = m_hw->currentRow();
                if (r < 0) return;
                const QString f = QFileDialog::getOpenFileName(this, "3D-модель фурнитуры", QString(),
                                                               "3D-модели (*.obj *.stl)");
                if (!f.isEmpty()) setHwModel(r, f);
            });
            connect(noModel, &QPushButton::clicked, this, [this] {
                const int r = m_hw->currentRow();
                if (r >= 0) setHwModel(r, QString());
            });
            connect(price, &QPushButton::clicked, this, [this] {
                PriceImportDialog dlg(library(), this);
                if (dlg.exec() == QDialog::Accepted) fillHardware(dlg.library().hardware);
            });
        }
        if (t == m_mat) {
            auto* clr = new QPushButton("Убрать текстуру");
            h->addWidget(clr);
            connect(clr, &QPushButton::clicked, this, [t] {
                const int r = t->currentRow();
                if (r >= 0) t->setItem(r, M_Tex, textItem(""));
            });
        }
        h->addStretch();
        v->addLayout(h);
        if (!hint.isEmpty()) {
            auto* l = new QLineEdit(hint);
            l->setReadOnly(true);
            l->setFrame(false);
            v->addWidget(l);
        }
        tabs->addTab(w, title);
        connect(del, &QPushButton::clicked, this, [t] {
            const int r = t->currentRow();
            if (r >= 0) t->removeRow(r);
        });
        connect(add, &QPushButton::clicked, this, [this, t] {
            const int r = t->rowCount();
            t->insertRow(r);
            if (t == m_mat) {
                SheetMaterial m;
                t->setItem(r, M_Name, textItem("Новый материал"));
                t->setItem(r, M_Thick, numItem(m.thickness));
                t->setItem(r, M_Len, numItem(m.sheetLength));
                t->setItem(r, M_Wid, numItem(m.sheetWidth));
                t->setItem(r, M_Trim, numItem(m.trim));
                t->setItem(r, M_Price, numItem(0));
                t->setItem(r, M_Color, colorItem(m.color));
                t->setItem(r, M_Tex, textItem(""));
                t->setItem(r, M_Grain, checkItem(true));
            } else if (t == m_edge) {
                EdgeBand e;
                t->setItem(r, E_Name, textItem("Новая кромка"));
                t->setItem(r, E_Thick, numItem(e.thickness));
                t->setItem(r, E_Wid, numItem(e.width));
                t->setItem(r, E_Price, numItem(0));
                t->setItem(r, E_Allow, numItem(0));
                t->setItem(r, E_Color, colorItem(e.color));
            } else if (t == m_drill) {
                t->setItem(r, D_Name, textItem("Новое отверстие"));
                t->setItem(r, D_Diam, numItem(5));
                t->setItem(r, D_Depth, numItem(12));
                t->setItem(r, D_Price, numItem(0));
            } else {
                t->setItem(r, H_Name, textItem("Новая позиция"));
                t->setItem(r, H_Unit, textItem("шт"));
                t->setItem(r, H_Price, numItem(0));
                t->setItem(r, H_Article, textItem(""));
                setHwModel(r, QString());
                t->setItem(r, H_Scale, numItem(1));
            }
            t->setCurrentCell(r, 0);
            t->editItem(t->item(r, 0));
        });
    };
    addTab(m_mat, "Плиты", "Двойной щелчок по «Цвет» — выбрать цвет, по «Текстура» — выбрать изображение (1 картинка = 1 м детали).");
    addTab(m_edge, "Кромка", "Размер в раскрой = чистовой − толщина кромки + припуск на фуговку (с каждой кромкуемой стороны).");
    addTab(m_drill, "Присадка", "");
    addTab(m_hw, "Фурнитура и сопутствующие",
           "3D-модель: мм, начало — точка крепления, Z — от поверхности. Модель в метрах — масштаб 1000. "
           "Встроенные: builtin:hinge, builtin:handle, builtin:leg, builtin:slide.");
    connect(m_hw, &QTableWidget::cellDoubleClicked, this, [this](int r, int c) {
        if (c != H_Model) return;
        const QString f = QFileDialog::getOpenFileName(this, "3D-модель фурнитуры", QString(), "3D-модели (*.obj *.stl)");
        if (!f.isEmpty()) setHwModel(r, f);
    });

    // Выбор цвета/текстуры
    auto pickColor = [this](QTableWidget* t, int col) {
        connect(t, &QTableWidget::cellDoubleClicked, this, [this, t, col](int r, int c) {
            if (c != col) return;
            const QColor cur(t->item(r, c) ? t->item(r, c)->text() : "#ffffff");
            const QColor nc = QColorDialog::getColor(cur, this, "Цвет");
            if (nc.isValid()) t->setItem(r, c, colorItem(nc));
        });
    };
    pickColor(m_mat, M_Color);
    pickColor(m_edge, E_Color);
    connect(m_mat, &QTableWidget::cellDoubleClicked, this, [this](int r, int c) {
        if (c != M_Tex) return;
        const QString f = QFileDialog::getOpenFileName(this, "Текстура", str(m_mat, r, M_Tex),
                                                       "Изображения (*.jpg *.jpeg *.png *.bmp)");
        if (!f.isEmpty()) {
            auto* it = textItem(f);
            it->setFlags(it->flags() & ~Qt::ItemIsEditable);
            m_mat->setItem(r, M_Tex, it);
        }
    });

    // Настройки
    auto* sw = new QWidget;
    auto* f = new QFormLayout(sw);
    m_currency = new QLineEdit(lib.settings.currency);
    m_kerf = spin(lib.settings.kerf, 20, " мм");
    m_overhang = spin(lib.settings.edgeOverhang, 200, " мм");
    m_cutPrice = spin(lib.settings.cutPricePerMeter, 1e6, "");
    m_edgingPrice = spin(lib.settings.edgingPricePerMeter, 1e6, "");
    m_markup = spin(lib.settings.markupPercent, 1000, " %");
    f->addRow("Валюта", m_currency);
    f->addRow("Пропил (толщина пилы)", m_kerf);
    f->addRow("Запас кромки на сторону", m_overhang);
    f->addRow("Распил, цена за метр", m_cutPrice);
    f->addRow("Кромкование, цена за метр", m_edgingPrice);
    f->addRow("Наценка", m_markup);
    tabs->addTab(sw, "Настройки");

    auto* bb = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    lay->addWidget(bb);
    connect(bb, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(bb, &QDialogButtonBox::rejected, this, &QDialog::reject);

    fill();
}

QTableWidget* LibraryDialog::makeTable(const QStringList& headers)
{
    auto* t = new QTableWidget(0, headers.size());
    t->setHorizontalHeaderLabels(headers);
    t->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);
    t->horizontalHeader()->setSectionResizeMode(QHeaderView::Interactive);
    t->horizontalHeader()->setStretchLastSection(true);
    t->setColumnWidth(0, 220);
    for (int i = 1; i < headers.size(); ++i) t->setColumnWidth(i, 95);
    t->verticalHeader()->hide();
    t->setSelectionBehavior(QAbstractItemView::SelectRows);
    t->setSelectionMode(QAbstractItemView::SingleSelection);
    return t;
}

void LibraryDialog::fill()
{
    for (const auto& m : m_src.materials) {
        const int r = m_mat->rowCount();
        m_mat->insertRow(r);
        m_mat->setItem(r, M_Name, textItem(m.name, m.id));
        m_mat->setItem(r, M_Thick, numItem(m.thickness));
        m_mat->setItem(r, M_Len, numItem(m.sheetLength));
        m_mat->setItem(r, M_Wid, numItem(m.sheetWidth));
        m_mat->setItem(r, M_Trim, numItem(m.trim));
        m_mat->setItem(r, M_Price, numItem(m.pricePerSheet));
        m_mat->setItem(r, M_Color, colorItem(m.color));
        auto* tex = textItem(m.texture);
        tex->setFlags(tex->flags() & ~Qt::ItemIsEditable);
        m_mat->setItem(r, M_Tex, tex);
        m_mat->setItem(r, M_Grain, checkItem(m.hasGrain));
    }
    for (const auto& e : m_src.edges) {
        const int r = m_edge->rowCount();
        m_edge->insertRow(r);
        m_edge->setItem(r, E_Name, textItem(e.name, e.id));
        m_edge->setItem(r, E_Thick, numItem(e.thickness));
        m_edge->setItem(r, E_Wid, numItem(e.width));
        m_edge->setItem(r, E_Price, numItem(e.pricePerMeter));
        m_edge->setItem(r, E_Allow, numItem(e.allowance));
        m_edge->setItem(r, E_Color, colorItem(e.color));
    }
    for (const auto& d : m_src.drills) {
        const int r = m_drill->rowCount();
        m_drill->insertRow(r);
        m_drill->setItem(r, D_Name, textItem(d.name, d.id));
        m_drill->setItem(r, D_Diam, numItem(d.diameter));
        m_drill->setItem(r, D_Depth, numItem(d.depth));
        m_drill->setItem(r, D_Price, numItem(d.pricePerHole));
    }
    fillHardware(m_src.hardware);
}

void LibraryDialog::fillHardware(const QVector<HardwareItem>& items)
{
    m_hw->setRowCount(0);
    for (const auto& h : items) {
        const int r = m_hw->rowCount();
        m_hw->insertRow(r);
        m_hw->setItem(r, H_Name, textItem(h.name, h.id));
        m_hw->setItem(r, H_Unit, textItem(h.unit));
        m_hw->setItem(r, H_Price, numItem(h.price));
        m_hw->setItem(r, H_Article, textItem(h.article));
        setHwModel(r, h.model);
        m_hw->setItem(r, H_Scale, numItem(h.modelScale));
    }
}

void LibraryDialog::setHwModel(int row, const QString& model)
{
    auto* it = textItem(model);
    it->setFlags(it->flags() & ~Qt::ItemIsEditable);
    it->setToolTip(model.isEmpty() ? QString("Двойной щелчок — выбрать OBJ/STL") : model);
    m_hw->setItem(row, H_Model, it);
}

Library LibraryDialog::library() const
{
    Library L;
    for (int r = 0; r < m_mat->rowCount(); ++r) {
        SheetMaterial m;
        m.id = idOf(m_mat, r, "mat");
        m.name = str(m_mat, r, M_Name);
        m.thickness = num(m_mat, r, M_Thick);
        m.sheetLength = num(m_mat, r, M_Len);
        m.sheetWidth = num(m_mat, r, M_Wid);
        m.trim = num(m_mat, r, M_Trim);
        m.pricePerSheet = num(m_mat, r, M_Price);
        m.color = QColor(str(m_mat, r, M_Color));
        m.texture = str(m_mat, r, M_Tex);
        m.hasGrain = m_mat->item(r, M_Grain) && m_mat->item(r, M_Grain)->checkState() == Qt::Checked;
        L.materials.append(m);
    }
    for (int r = 0; r < m_edge->rowCount(); ++r) {
        EdgeBand e;
        e.id = idOf(m_edge, r, "edge");
        e.name = str(m_edge, r, E_Name);
        e.thickness = num(m_edge, r, E_Thick);
        e.width = num(m_edge, r, E_Wid);
        e.pricePerMeter = num(m_edge, r, E_Price);
        e.allowance = num(m_edge, r, E_Allow);
        e.color = QColor(str(m_edge, r, E_Color));
        L.edges.append(e);
    }
    for (int r = 0; r < m_drill->rowCount(); ++r) {
        DrillType d;
        d.id = idOf(m_drill, r, "drill");
        d.name = str(m_drill, r, D_Name);
        d.diameter = num(m_drill, r, D_Diam);
        d.depth = num(m_drill, r, D_Depth);
        d.pricePerHole = num(m_drill, r, D_Price);
        L.drills.append(d);
    }
    for (int r = 0; r < m_hw->rowCount(); ++r) {
        HardwareItem h;
        h.id = idOf(m_hw, r, "hw");
        h.name = str(m_hw, r, H_Name);
        h.unit = str(m_hw, r, H_Unit);
        h.price = num(m_hw, r, H_Price);
        h.article = str(m_hw, r, H_Article);
        h.model = str(m_hw, r, H_Model);
        h.modelScale = num(m_hw, r, H_Scale) > 0 ? num(m_hw, r, H_Scale) : 1;
        L.hardware.append(h);
    }
    L.settings.currency = m_currency->text().trimmed();
    L.settings.kerf = m_kerf->value();
    L.settings.edgeOverhang = m_overhang->value();
    L.settings.cutPricePerMeter = m_cutPrice->value();
    L.settings.edgingPricePerMeter = m_edgingPrice->value();
    L.settings.markupPercent = m_markup->value();
    return L;
}
