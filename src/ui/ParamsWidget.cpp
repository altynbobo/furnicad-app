#include "ui/ParamsWidget.h"

#include <QDoubleSpinBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QTabWidget>
#include <QTableWidget>
#include <QVBoxLayout>

using namespace fc;

enum Col { C_Name, C_Expr, C_Value, C_Comment };

ParamsWidget::ParamsWidget(QWidget* parent) : QWidget(parent)
{
    auto* lay = new QVBoxLayout(this);
    lay->setContentsMargins(0, 0, 0, 0);
    m_tabs = new QTabWidget;
    lay->addWidget(m_tabs);

    // --- Модуль
    auto* page = new QWidget;
    auto* v = new QVBoxLayout(page);
    v->setContentsMargins(4, 4, 4, 4);
    m_noModule = new QLabel("Выберите деталь модуля, чтобы увидеть его параметры.\n"
                            "Корпуса, созданные через «Добавить корпус», — параметрические.");
    m_noModule->setWordWrap(true);
    v->addWidget(m_noModule);
    m_modulePage = new QWidget;
    auto* mv = new QVBoxLayout(m_modulePage);
    mv->setContentsMargins(0, 0, 0, 0);
    auto* row = new QHBoxLayout;
    row->addWidget(new QLabel("Модуль"));
    m_name = new QLineEdit;
    row->addWidget(m_name, 1);
    mv->addLayout(row);
    auto* orow = new QHBoxLayout;
    orow->addWidget(new QLabel("Начало"));
    const char* ax[] = {"X ", "Y ", "Z "};
    for (int i = 0; i < 3; ++i) {
        m_origin[i] = new QDoubleSpinBox;
        m_origin[i]->setRange(-100000, 100000);
        m_origin[i]->setDecimals(1);
        m_origin[i]->setPrefix(ax[i]);
        m_origin[i]->setKeyboardTracking(false);
        orow->addWidget(m_origin[i]);
    }
    mv->addLayout(orow);
    m_moduleTable = makeTable();
    mv->addWidget(m_moduleTable);
    auto* mb = new QHBoxLayout;
    auto* mAdd = new QPushButton("Добавить параметр");
    auto* mDel = new QPushButton("Удалить");
    mb->addWidget(mAdd);
    mb->addWidget(mDel);
    mv->addLayout(mb);
    v->addWidget(m_modulePage);
    m_tabs->addTab(page, "Параметры модуля");

    // --- Проект
    auto* ppage = new QWidget;
    auto* pv = new QVBoxLayout(ppage);
    pv->setContentsMargins(4, 4, 4, 4);
    auto* hint = new QLabel("Видны во всех модулях. Пример: ВысотаЦоколя = 100, в модуле Legs = ВысотаЦоколя");
    hint->setWordWrap(true);
    pv->addWidget(hint);
    m_projectTable = makeTable();
    pv->addWidget(m_projectTable);
    auto* pb = new QHBoxLayout;
    auto* pAdd = new QPushButton("Добавить параметр");
    auto* pDel = new QPushButton("Удалить");
    pb->addWidget(pAdd);
    pb->addWidget(pDel);
    pv->addLayout(pb);
    m_tabs->addTab(ppage, "Параметры проекта");

    // --- Сигналы
    connect(m_moduleTable, &QTableWidget::cellChanged, this, [this](int, int c) {
        if (m_loading || c == C_Value) return;
        emit moduleParamsEdited(m_moduleId, readTable(m_moduleTable));
    });
    connect(m_projectTable, &QTableWidget::cellChanged, this, [this](int, int c) {
        if (m_loading || c == C_Value) return;
        emit projectParamsEdited(readTable(m_projectTable));
    });
    auto addRow = [this](QTableWidget* t, bool module) {
        QVector<Param> ps = readTable(t);
        QString name = "P1";
        for (int i = 1;; ++i) {
            name = QString("P%1").arg(i);
            bool used = false;
            for (const auto& p : ps) used |= p.name == name;
            if (!used) break;
        }
        ps.append({name, "0", "", 0, ""});
        if (module) emit moduleParamsEdited(m_moduleId, ps);
        else emit projectParamsEdited(ps);
    };
    auto delRow = [this](QTableWidget* t, bool module) {
        const int r = t->currentRow();
        if (r < 0) return;
        QVector<Param> ps = readTable(t);
        ps.removeAt(r);
        if (module) emit moduleParamsEdited(m_moduleId, ps);
        else emit projectParamsEdited(ps);
    };
    connect(mAdd, &QPushButton::clicked, this, [=] { addRow(m_moduleTable, true); });
    connect(mDel, &QPushButton::clicked, this, [=] { delRow(m_moduleTable, true); });
    connect(pAdd, &QPushButton::clicked, this, [=] { addRow(m_projectTable, false); });
    connect(pDel, &QPushButton::clicked, this, [=] { delRow(m_projectTable, false); });
    connect(m_name, &QLineEdit::editingFinished, this, [this] {
        if (m_loading || m_name->text().trimmed().isEmpty()) return;
        emit moduleRenamed(m_moduleId, m_name->text().trimmed());
    });
    for (auto* s : m_origin)
        connect(s, &QDoubleSpinBox::valueChanged, this, [this] {
            if (m_loading) return;
            emit moduleOriginEdited(m_moduleId, QVector3D(float(m_origin[0]->value()), float(m_origin[1]->value()),
                                                          float(m_origin[2]->value())));
        });

    m_modulePage->hide();
}

QTableWidget* ParamsWidget::makeTable()
{
    auto* t = new QTableWidget(0, 4);
    t->setHorizontalHeaderLabels({"Имя", "Формула", "Значение", "Описание"});
    t->horizontalHeader()->setStretchLastSection(true);
    t->setColumnWidth(C_Name, 70);
    t->setColumnWidth(C_Expr, 120);
    t->setColumnWidth(C_Value, 70);
    t->verticalHeader()->hide();
    t->setSelectionBehavior(QAbstractItemView::SelectRows);
    t->setSelectionMode(QAbstractItemView::SingleSelection);
    t->setToolTip("Формула: числа, + - * / ^, скобки, min(), max(), round(x, шаг), if(условие, да, нет).\n"
                  "Внутри функций аргументы разделяются запятой, дробная часть — точкой.");
    return t;
}

void ParamsWidget::fillTable(QTableWidget* t, const QVector<Param>& ps)
{
    const int cur = t->currentRow();
    t->setRowCount(ps.size());
    for (int r = 0; r < ps.size(); ++r) {
        const Param& p = ps[r];
        t->setItem(r, C_Name, new QTableWidgetItem(p.name));
        t->setItem(r, C_Expr, new QTableWidgetItem(p.expr));
        auto* val = new QTableWidgetItem(p.error.isEmpty() ? numToExpr(p.value) : QString("ошибка"));
        val->setFlags(val->flags() & ~Qt::ItemIsEditable);
        val->setTextAlignment(Qt::AlignRight | Qt::AlignVCenter);
        if (!p.error.isEmpty()) {
            val->setBackground(QColor(255, 210, 200));
            val->setToolTip(p.error);
        } else {
            val->setForeground(QColor(60, 60, 60));
        }
        t->setItem(r, C_Value, val);
        t->setItem(r, C_Comment, new QTableWidgetItem(p.comment));
    }
    if (cur >= 0 && cur < ps.size()) t->setCurrentCell(cur, 0);
}

QVector<Param> ParamsWidget::readTable(QTableWidget* t) const
{
    QVector<Param> ps;
    for (int r = 0; r < t->rowCount(); ++r) {
        Param p;
        p.name = t->item(r, C_Name) ? t->item(r, C_Name)->text().trimmed() : QString();
        p.expr = t->item(r, C_Expr) ? t->item(r, C_Expr)->text().trimmed() : QString();
        p.comment = t->item(r, C_Comment) ? t->item(r, C_Comment)->text() : QString();
        if (p.expr.isEmpty()) p.expr = "0";
        ps.append(p);
    }
    return ps;
}

void ParamsWidget::setData(const Project* pr, const QUuid& moduleId)
{
    m_loading = true;
    m_pr = pr;
    m_moduleId = moduleId;
    const Module* m = pr ? pr->module(moduleId) : nullptr;
    m_modulePage->setVisible(m != nullptr);
    m_noModule->setVisible(m == nullptr);
    if (m) {
        if (!m_name->hasFocus()) m_name->setText(m->name);
        for (int i = 0; i < 3; ++i)
            if (!m_origin[i]->hasFocus()) m_origin[i]->setValue(m->origin[i]);
        fillTable(m_moduleTable, m->params);
        m_tabs->setTabText(0, "Параметры: " + m->name);
    } else {
        m_moduleTable->setRowCount(0);
        m_tabs->setTabText(0, "Параметры модуля");
    }
    if (pr) fillTable(m_projectTable, pr->params);
    m_loading = false;
}
