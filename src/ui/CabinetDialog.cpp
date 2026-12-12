#include "ui/CabinetDialog.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLineEdit>
#include <QSpinBox>
#include <QVBoxLayout>

using namespace fc;

static QDoubleSpinBox* mm(double v, double min, double max)
{
    auto* s = new QDoubleSpinBox;
    s->setRange(min, max);
    s->setDecimals(1);
    s->setValue(v);
    s->setSuffix(" мм");
    return s;
}

template <class T>
static QComboBox* combo(const QVector<T>& items, const QString& current, bool allowNone)
{
    auto* c = new QComboBox;
    if (allowNone) c->addItem("— нет —", QString());
    for (const auto& x : items) c->addItem(x.name, x.id);
    const int i = c->findData(current);
    if (i >= 0) c->setCurrentIndex(i);
    return c;
}

CabinetDialog::CabinetDialog(const Library& lib, const CabinetParams& p, QWidget* parent) : QDialog(parent)
{
    setWindowTitle("Добавить корпус");
    auto* lay = new QVBoxLayout(this);

    auto* g1 = new QGroupBox("Габариты");
    auto* f1 = new QFormLayout(g1);
    m_name = new QLineEdit(p.name);
    m_w = mm(p.width, 100, 3000);
    m_h = mm(p.height, 100, 3000);
    m_d = mm(p.depth, 100, 1200);
    m_legs = mm(p.legHeight, 0, 300);
    f1->addRow("Название модуля", m_name);
    f1->addRow("Ширина", m_w);
    f1->addRow("Высота корпуса", m_h);
    f1->addRow("Глубина корпуса", m_d);
    f1->addRow("Высота опор (0 — нет)", m_legs);
    lay->addWidget(g1);

    auto* g2 = new QGroupBox("Наполнение");
    auto* f2 = new QFormLayout(g2);
    m_shelves = new QSpinBox;
    m_shelves->setRange(0, 10);
    m_shelves->setValue(p.shelves);
    m_doors = new QSpinBox;
    m_doors->setRange(0, 4);
    m_doors->setValue(p.doors);
    m_hasBack = new QCheckBox("Задняя стенка (накладная)");
    m_hasBack->setChecked(p.back);
    f2->addRow("Полок", m_shelves);
    f2->addRow("Дверей", m_doors);
    f2->addRow(m_hasBack);
    lay->addWidget(g2);

    auto* g3 = new QGroupBox("Материалы");
    auto* f3 = new QFormLayout(g3);
    m_carcass = combo(lib.materials, p.carcassMat, false);
    m_back = combo(lib.materials, p.backMat, false);
    m_facade = combo(lib.materials, p.facadeMat, false);
    m_carcassEdge = combo(lib.edges, p.carcassEdge, true);
    m_facadeEdge = combo(lib.edges, p.facadeEdge, true);
    f3->addRow("Корпус", m_carcass);
    f3->addRow("Кромка корпуса (фронт)", m_carcassEdge);
    f3->addRow("Задняя стенка", m_back);
    f3->addRow("Фасады", m_facade);
    f3->addRow("Кромка фасадов", m_facadeEdge);
    lay->addWidget(g3);

    auto* g4 = new QGroupBox("Положение (левый нижний задний угол)");
    auto* h4 = new QHBoxLayout(g4);
    m_x = mm(p.origin.x(), -100000, 100000);
    m_y = mm(p.origin.y(), -100000, 100000);
    m_z = mm(p.origin.z(), -100000, 100000);
    h4->addWidget(m_x);
    h4->addWidget(m_y);
    h4->addWidget(m_z);
    lay->addWidget(g4);

    auto* bb = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    lay->addWidget(bb);
    connect(bb, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(bb, &QDialogButtonBox::rejected, this, &QDialog::reject);
}

CabinetParams CabinetDialog::params() const
{
    CabinetParams p;
    p.name = m_name->text().trimmed().isEmpty() ? QString("Корпус") : m_name->text().trimmed();
    p.width = m_w->value();
    p.height = m_h->value();
    p.depth = m_d->value();
    p.legHeight = m_legs->value();
    p.shelves = m_shelves->value();
    p.doors = m_doors->value();
    p.back = m_hasBack->isChecked();
    p.carcassMat = m_carcass->currentData().toString();
    p.backMat = m_back->currentData().toString();
    p.facadeMat = m_facade->currentData().toString();
    p.carcassEdge = m_carcassEdge->currentData().toString();
    p.facadeEdge = m_facadeEdge->currentData().toString();
    p.origin = QVector3D(float(m_x->value()), float(m_y->value()), float(m_z->value()));
    return p;
}
