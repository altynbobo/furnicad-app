#include "ui/PanelEditor.h"

#include <QCheckBox>
#include <QComboBox>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QScrollArea>
#include <QTableWidget>
#include <QVBoxLayout>

using namespace fc;

static const char* kExprTip =
    "Число или формула: W - 2*t, (W - 3)/2, H/2 + 10\n"
    "t — толщина этой детали; W, H, D… — параметры модуля и проекта.";

PanelEditor::ExprField PanelEditor::makeExprField(QWidget** container)
{
    auto* w = new QWidget;
    auto* h = new QHBoxLayout(w);
    h->setContentsMargins(0, 0, 0, 0);
    ExprField f;
    f.edit = new QLineEdit;
    f.edit->setToolTip(QString::fromUtf8(kExprTip));
    f.value = new QLabel;
    f.value->setMinimumWidth(64);
    f.value->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    f.value->setStyleSheet("color:#555;");
    h->addWidget(f.edit, 1);
    h->addWidget(f.value);
    connect(f.edit, &QLineEdit::editingFinished, this, &PanelEditor::commit);
    *container = w;
    return f;
}

PanelEditor::PanelEditor(QWidget* parent) : QWidget(parent)
{
    auto* outer = new QVBoxLayout(this);
    outer->setContentsMargins(0, 0, 0, 0);
    auto* scroll = new QScrollArea;
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    outer->addWidget(scroll);

    m_body = new QWidget;
    scroll->setWidget(m_body);
    auto* lay = new QVBoxLayout(m_body);

    m_info = new QLabel("Выберите деталь в 3D или в списке");
    m_info->setWordWrap(true);
    m_info->setTextFormat(Qt::RichText);
    lay->addWidget(m_info);

    auto* gMain = new QGroupBox("Деталь");
    auto* f = new QFormLayout(gMain);
    m_name = new QLineEdit;
    m_module = new QComboBox;
    m_orient = new QComboBox;
    for (int i = 0; i < 4; ++i) m_orient->addItem(orientName(Orient(i)), i);
    QWidget *wl, *ww;
    m_length = makeExprField(&wl);
    m_width = makeExprField(&ww);
    f->addRow("Название", m_name);
    f->addRow("Модуль", m_module);
    f->addRow("Ориентация", m_orient);
    f->addRow("Длина (по текстуре)", wl);
    f->addRow("Ширина", ww);
    lay->addWidget(gMain);

    auto* gPos = new QGroupBox("Положение от начала модуля");
    auto* fp = new QFormLayout(gPos);
    const char* axisNames[] = {"X", "Y", "Z"};
    for (int i = 0; i < 3; ++i) {
        QWidget* w;
        m_pos[i] = makeExprField(&w);
        fp->addRow(axisNames[i], w);
    }
    lay->addWidget(gPos);

    auto* gMat = new QGroupBox("Материал и кромка");
    auto* fm = new QFormLayout(gMat);
    m_material = new QComboBox;
    fm->addRow("Материал", m_material);
    const char* sideNames[] = {"Длинная 1", "Длинная 2", "Короткая 1", "Короткая 2"};
    for (int i = 0; i < 4; ++i) {
        m_edges[i] = new QComboBox;
        fm->addRow(QString("Кромка: %1").arg(sideNames[i]), m_edges[i]);
    }
    m_grain = new QCheckBox("Учитывать текстуру при раскрое");
    fm->addRow(m_grain);
    lay->addWidget(gMat);

    auto* gDr = new QGroupBox("Присадка");
    auto* vd = new QVBoxLayout(gDr);
    m_drills = new QTableWidget(0, 4);
    m_drills->setHorizontalHeaderLabels({"Тип", "Грань", "u", "v"});
    m_drills->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);
    m_drills->setColumnWidth(1, 112);
    m_drills->setColumnWidth(2, 62);
    m_drills->setColumnWidth(3, 62);
    m_drills->verticalHeader()->hide();
    m_drills->setMinimumHeight(140);
    m_drills->setToolTip("u — вдоль длины (для коротких торцов — вдоль ширины);\n"
                         "v — вдоль ширины на пласти или по толщине на торце.\n"
                         "Можно писать формулы: D - 50, t/2.");
    vd->addWidget(m_drills);
    auto* hb = new QHBoxLayout;
    auto* addB = new QPushButton("Добавить отверстие");
    auto* delB = new QPushButton("Удалить");
    hb->addWidget(addB);
    hb->addWidget(delB);
    vd->addLayout(hb);
    lay->addWidget(gDr);
    lay->addStretch();

    connect(m_name, &QLineEdit::editingFinished, this, &PanelEditor::commit);
    connect(m_module, &QComboBox::currentIndexChanged, this, &PanelEditor::commit);
    connect(m_orient, &QComboBox::currentIndexChanged, this, &PanelEditor::commit);
    connect(m_material, &QComboBox::currentIndexChanged, this, &PanelEditor::commit);
    for (auto* e : m_edges) connect(e, &QComboBox::currentIndexChanged, this, &PanelEditor::commit);
    connect(m_grain, &QCheckBox::toggled, this, &PanelEditor::commit);
    connect(m_drills, &QTableWidget::cellChanged, this, &PanelEditor::commit);
    connect(addB, &QPushButton::clicked, this, [this] {
        if (!m_has || !m_lib) return;
        Drill d;
        d.typeId = m_lib->drills.isEmpty() ? QString() : m_lib->drills.first().id;
        d.u = d.v = 50;
        d.uExpr = d.vExpr = "50";
        m_loading = true;
        addDrillRow(d);
        m_loading = false;
        commit();
    });
    connect(delB, &QPushButton::clicked, this, [this] {
        const int r = m_drills->currentRow();
        if (r < 0) return;
        m_drills->removeRow(r);
        commit();
    });

    m_body->setEnabled(false);
}

void PanelEditor::setLibrary(const Library* lib)
{
    m_lib = lib;
    m_loading = true;
    m_material->clear();
    m_material->addItem("— нет —", QString());
    for (const auto& m : lib->materials) m_material->addItem(m.name, m.id);
    for (auto* e : m_edges) {
        e->clear();
        e->addItem("— без кромки —", QString());
        for (const auto& x : lib->edges) e->addItem(x.name, x.id);
    }
    m_loading = false;
    load();
}

void PanelEditor::setProject(const Project* pr)
{
    m_pr = pr;
}

void PanelEditor::fillModules()
{
    m_module->clear();
    m_module->addItem("— без модуля —", QString());
    if (m_pr)
        for (const auto& m : m_pr->modules) m_module->addItem(m.name, m.id.toString());
}

void PanelEditor::setPanel(const Panel* p)
{
    m_has = p != nullptr;
    if (p) m_panel = *p;
    load();
}

static void selectData(QComboBox* c, const QVariant& v)
{
    int i = c->findData(v);
    if (i < 0 && v.typeId() == QMetaType::QString && !v.toString().isEmpty()) {
        c->addItem(QString("?? %1").arg(v.toString()), v); // нет в библиотеке
        i = c->count() - 1;
    }
    c->setCurrentIndex(std::max(i, 0));
}

QComboBox* PanelEditor::makeDrillTypeCombo(const QString& current)
{
    auto* c = new QComboBox;
    if (m_lib)
        for (const auto& d : m_lib->drills) c->addItem(d.name, d.id);
    selectData(c, current);
    connect(c, &QComboBox::currentIndexChanged, this, &PanelEditor::commit);
    return c;
}

QComboBox* PanelEditor::makeFaceCombo(int face)
{
    auto* c = new QComboBox;
    for (int i = 0; i < 6; ++i) c->addItem(faceName(i), i);
    c->setCurrentIndex(face);
    connect(c, &QComboBox::currentIndexChanged, this, &PanelEditor::commit);
    return c;
}

void PanelEditor::addDrillRow(const Drill& d)
{
    const int r = m_drills->rowCount();
    m_drills->insertRow(r);
    m_drills->setCellWidget(r, 0, makeDrillTypeCombo(d.typeId));
    m_drills->setCellWidget(r, 1, makeFaceCombo(d.face));
    auto* u = new QTableWidgetItem(d.uExpr.isEmpty() ? numToExpr(d.u) : d.uExpr);
    auto* v = new QTableWidgetItem(d.vExpr.isEmpty() ? numToExpr(d.v) : d.vExpr);
    u->setToolTip(QString("= %1 мм").arg(numToExpr(d.u)));
    v->setToolTip(QString("= %1 мм").arg(numToExpr(d.v)));
    m_drills->setItem(r, 2, u);
    m_drills->setItem(r, 3, v);
}

void PanelEditor::load()
{
    m_loading = true;
    m_body->setEnabled(m_has);
    if (!m_has) {
        m_info->setText("Выберите деталь в 3D или в списке");
        m_name->clear();
        m_drills->setRowCount(0);
        for (ExprField* f : {&m_length, &m_width, &m_pos[0], &m_pos[1], &m_pos[2]}) {
            f->edit->clear();
            f->value->clear();
        }
        m_loading = false;
        return;
    }
    const Panel& p = m_panel;
    m_name->setText(p.name);
    fillModules();
    selectData(m_module, p.moduleId.isNull() ? QString() : p.moduleId.toString());
    m_orient->setCurrentIndex(int(p.orient));
    m_length.edit->setText(p.lengthExpr);
    m_width.edit->setText(p.widthExpr);
    for (int i = 0; i < 3; ++i) m_pos[i].edit->setText(p.posExpr[i]);
    for (ExprField* f : {&m_length, &m_width, &m_pos[0], &m_pos[1], &m_pos[2]}) f->edit->setCursorPosition(0);
    selectData(m_material, p.materialId);
    for (int i = 0; i < 4; ++i) selectData(m_edges[i], p.edges[i]);
    m_grain->setChecked(p.grain);
    m_drills->setRowCount(0);
    for (const auto& d : p.drills) addDrillRow(d);
    updateValues(p);
    m_loading = false;
}

void PanelEditor::updateValues(const Panel& p)
{
    if (!m_has || p.id != m_panel.id) return;
    // Формулы в m_panel оставляем как в полях, обновляем только числа
    m_panel.length = p.length;
    m_panel.width = p.width;
    m_panel.pos = p.pos;
    m_panel.error = p.error;
    const Module* m = m_pr ? m_pr->module(p.moduleId) : nullptr;
    const QVector3D origin = m ? m->origin : QVector3D();
    auto show = [](ExprField& f, double v) {
        double plain = 0;
        f.value->setText(isPlainNumber(f.edit->text(), &plain) ? QString() : "= " + numToExpr(v));
    };
    show(m_length, p.length);
    show(m_width, p.width);
    for (int i = 0; i < 3; ++i) show(m_pos[i], p.pos[i] - origin[i]);
    const bool wasLoading = m_loading;
    m_loading = true;
    for (int r = 0; r < m_panel.drills.size() && r < p.drills.size(); ++r) {
        m_panel.drills[r].u = p.drills[r].u;
        m_panel.drills[r].v = p.drills[r].v;
    }
    for (int r = 0; r < m_drills->rowCount() && r < p.drills.size(); ++r) {
        if (auto* it = m_drills->item(r, 2)) it->setToolTip(QString("= %1 мм").arg(numToExpr(p.drills[r].u)));
        if (auto* it = m_drills->item(r, 3)) it->setToolTip(QString("= %1 мм").arg(numToExpr(p.drills[r].v)));
    }
    m_loading = wasLoading;
    updateInfo();
}

void PanelEditor::updateInfo()
{
    if (!m_lib || !m_has) return;
    const Panel& p = m_panel;
    const CutSize cs = cutSizeOf(p, *m_lib);
    QString t = QString("<b>%1</b><br>Чистовой: %2 × %3 × %4 мм<br>В раскрой: %5 × %6 мм<br>Отверстий: %7")
                    .arg(p.name.toHtmlEscaped())
                    .arg(numToExpr(p.length), numToExpr(p.width), numToExpr(thicknessOf(p, *m_lib)))
                    .arg(numToExpr(cs.length), numToExpr(cs.width))
                    .arg(p.drills.size());
    if (!p.error.isEmpty()) t += QString("<br><span style='color:#c02000'>⚠ %1</span>").arg(p.error.toHtmlEscaped());
    m_info->setText(t);
}

void PanelEditor::commit()
{
    if (m_loading || !m_has) return;
    Panel p = m_panel;
    p.name = m_name->text().trimmed().isEmpty() ? p.name : m_name->text().trimmed();
    p.moduleId = QUuid(m_module->currentData().toString());
    p.orient = Orient(m_orient->currentData().toInt());
    auto expr = [](const ExprField& f, const QString& old) {
        const QString s = f.edit->text().trimmed();
        return s.isEmpty() ? old : s;
    };
    p.lengthExpr = expr(m_length, p.lengthExpr);
    p.widthExpr = expr(m_width, p.widthExpr);
    for (int i = 0; i < 3; ++i) p.posExpr[i] = expr(m_pos[i], p.posExpr[i]);
    p.materialId = m_material->currentData().toString();
    for (int i = 0; i < 4; ++i) p.edges[i] = m_edges[i]->currentData().toString();
    p.grain = m_grain->isChecked();
    p.drills.clear();
    for (int r = 0; r < m_drills->rowCount(); ++r) {
        Drill d;
        if (auto* c = qobject_cast<QComboBox*>(m_drills->cellWidget(r, 0))) d.typeId = c->currentData().toString();
        if (auto* c = qobject_cast<QComboBox*>(m_drills->cellWidget(r, 1))) d.face = c->currentData().toInt();
        if (auto* it = m_drills->item(r, 2)) d.uExpr = it->text().trimmed().isEmpty() ? "0" : it->text().trimmed();
        if (auto* it = m_drills->item(r, 3)) d.vExpr = it->text().trimmed().isEmpty() ? "0" : it->text().trimmed();
        if (r < m_panel.drills.size()) { d.u = m_panel.drills[r].u; d.v = m_panel.drills[r].v; }
        p.drills.append(d);
    }
    m_panel = p;
    emit panelEdited(p);
}
