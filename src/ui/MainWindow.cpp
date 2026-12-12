#include "ui/MainWindow.h"

#include "ui/CabinetDialog.h"
#include "ui/CuttingWidget.h"
#include "ui/EstimateWidget.h"
#include "ui/LibraryDialog.h"
#include "ui/PanelEditor.h"
#include "ui/ParamsWidget.h"
#include "ui/PriceImportDialog.h"
#include "ui/ZonesWidget.h"
#include "core/Skeleton.h"
#include "ui/View3D.h"

#include <QApplication>
#include <QCloseEvent>
#include <QComboBox>
#include <QDir>
#include <QDoubleSpinBox>
#include <QFileDialog>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QInputDialog>
#include <QJsonDocument>
#include <QLabel>
#include <QMenuBar>
#include <QMessageBox>
#include <QPushButton>
#include <QSplitter>
#include <QStandardPaths>
#include <QStatusBar>
#include <QTabWidget>
#include <QTableWidget>
#include <QToolBar>
#include <QTimer>
#include <QTreeWidget>
#include <QVBoxLayout>

using namespace fc;

MainWindow::MainWindow(QWidget* parent) : QMainWindow(parent)
{
    // Библиотека цеха
    QString err;
    if (!QFileInfo::exists(libraryPath()) || !m_lib.load(libraryPath(), &err)) {
        m_lib = Library::defaults();
        saveLibrary();
    } else {
        // новые стандартные позиции (направляющие, крепления) — в библиотеку старых версий
        const int before = m_lib.hardware.size() + m_lib.drills.size();
        m_lib.mergeMissingDefaults();
        if (m_lib.hardware.size() + m_lib.drills.size() != before) saveLibrary();
    }

    m_lastCabinet.carcassMat = "ldsp16_white";
    m_lastCabinet.backMat = "hdf3_white";
    m_lastCabinet.facadeMat = "ldsp16_oak";
    m_lastCabinet.carcassEdge = "pvc04_white";
    m_lastCabinet.facadeEdge = "pvc2_oak";

    // --- Вкладка «Модель»
    m_tree = new QTreeWidget;
    m_tree->setHeaderLabels({"Деталь", "Размер"});
    m_tree->setSelectionMode(QAbstractItemView::ExtendedSelection);
    m_tree->header()->setSectionResizeMode(0, QHeaderView::Stretch);

    m_hwTable = new QTableWidget(0, 3);
    m_hwTable->setHorizontalHeaderLabels({"Фурнитура", "Кол-во", "Модуль"});
    m_hwTable->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);
    m_hwTable->setColumnWidth(1, 60);
    m_hwTable->setColumnWidth(2, 100);
    m_hwTable->horizontalHeader()->setStretchLastSection(false);
    m_hwTable->verticalHeader()->hide();
    m_hwTable->setToolTip("Количество можно задать формулой от параметров модуля, например 4*Shelves");
    auto* hwBox = new QWidget;
    auto* hwLay = new QVBoxLayout(hwBox);
    hwLay->setContentsMargins(4, 4, 4, 4);
    hwLay->addWidget(m_hwTable);
    auto* hwBtns = new QHBoxLayout;
    auto* hwAdd = new QPushButton("Добавить");
    auto* hwDel = new QPushButton("Удалить");
    hwBtns->addWidget(hwAdd);
    hwBtns->addWidget(hwDel);
    hwLay->addLayout(hwBtns);

    m_params = new ParamsWidget;
    m_zones = new ZonesWidget;
    auto* leftTabs = new QTabWidget;
    leftTabs->addTab(m_zones, "Ниши");
    leftTabs->addTab(m_params, "Параметры");
    leftTabs->addTab(hwBox, "Фурнитура");
    m_leftTabs = leftTabs;

    auto* left = new QSplitter(Qt::Vertical);
    left->addWidget(m_tree);
    left->addWidget(leftTabs);
    left->setSizes({420, 360});

    m_view = new View3D;
    m_view->setData(&m_pr, &m_lib);
    m_editor = new PanelEditor;
    m_editor->setLibrary(&m_lib);
    m_editor->setProject(&m_pr);
    m_editor->setMinimumWidth(360);

    auto* modelSplit = new QSplitter;
    modelSplit->addWidget(left);
    modelSplit->addWidget(m_view);
    modelSplit->addWidget(m_editor);
    modelSplit->setStretchFactor(1, 1);
    modelSplit->setSizes({360, 780, 380});

    m_estimate = new EstimateWidget;
    m_cutting = new CuttingWidget;

    m_tabs = new QTabWidget;
    m_tabs->addTab(modelSplit, "Модель");
    m_tabs->addTab(m_estimate, "Смета");
    m_tabs->addTab(m_cutting, "Раскрой");
    setCentralWidget(m_tabs);

    // --- Меню и панель инструментов
    auto* mFile = menuBar()->addMenu("&Файл");
    mFile->addAction("Новый", QKeySequence::New, this, &MainWindow::newProject);
    mFile->addAction("Открыть…", QKeySequence::Open, this, &MainWindow::openProject);
    mFile->addAction("Сохранить", QKeySequence::Save, this, [this] { saveProject(); });
    mFile->addAction("Сохранить как…", QKeySequence::SaveAs, this, [this] { saveProjectAs(); });
    mFile->addSeparator();
    mFile->addAction("Открыть пример", this, &MainWindow::loadExample);
    mFile->addSeparator();
    mFile->addAction("Экспорт сметы в CSV…", this, [this] { recalc(); m_estimate->exportCsv(); });
    mFile->addAction("Экспорт сметы в PDF…", this, [this] { recalc(); m_estimate->exportPdf(); });
    mFile->addAction("Экспорт карт раскроя в PDF…", this, [this] { recalc(); m_cutting->exportPdf(); });
    mFile->addSeparator();
    mFile->addAction("Выход", QKeySequence::Quit, this, &QWidget::close);

    auto* mEdit = menuBar()->addMenu("&Правка");
    m_undoAct = mEdit->addAction("Отменить", QKeySequence::Undo, this, &MainWindow::undo);
    m_redoAct = mEdit->addAction("Повторить", QKeySequence::Redo, this, &MainWindow::redo);
    mEdit->addSeparator();
    auto* aCab = mEdit->addAction("Добавить корпус…", QKeySequence("Ctrl+K"), this, &MainWindow::addCabinet);
    auto* mAdd = mEdit->addMenu("Добавить деталь");
    mAdd->addAction("Горизонтальную (полка, дно)", this, [this] { addPanel(Orient::Horiz); });
    mAdd->addAction("Вертикальную (боковина)", this, [this] { addPanel(Orient::Side); });
    mAdd->addAction("Фронтальную (задняя стенка)", this, [this] { addPanel(Orient::Front); });
    mAdd->addAction("Фасад (текстура вертикально)", this, [this] { addPanel(Orient::FrontV); });
    auto* aDup = mEdit->addAction("Дублировать", QKeySequence("Ctrl+D"), this, &MainWindow::duplicateSelected);
    auto* aDel = mEdit->addAction("Удалить", QKeySequence::Delete, this, &MainWindow::deleteSelected);
    mEdit->addAction("Назначить материал выбранным…", QKeySequence("Ctrl+M"), this, &MainWindow::assignMaterial);
    mEdit->addAction("Выделить всё", QKeySequence::SelectAll, this, [this] {
        QSet<QUuid> all;
        for (const auto& p : m_pr.panels) all.insert(p.id);
        setSelection(all);
    });

    auto* mView = menuBar()->addMenu("&Вид");
    auto* aIso = mView->addAction("Изометрия", QKeySequence("Ctrl+0"), m_view, &View3D::viewIso);
    auto* aFront = mView->addAction("Спереди", QKeySequence("Ctrl+1"), m_view, &View3D::viewFront);
    auto* aTop = mView->addAction("Сверху", QKeySequence("Ctrl+2"), m_view, &View3D::viewTop);
    auto* aSide = mView->addAction("Сбоку", QKeySequence("Ctrl+3"), m_view, &View3D::viewSide);
    auto* aFit = mView->addAction("Показать всё (F)", m_view, &View3D::fitAll);
    mView->addSeparator();
    auto* aXray = mView->addAction("Рентген");
    aXray->setCheckable(true);
    aXray->setShortcut(QKeySequence("Ctrl+R"));
    connect(aXray, &QAction::toggled, m_view, &View3D::setXray);
    auto* aHoles = mView->addAction("Присадка");
    aHoles->setCheckable(true);
    aHoles->setChecked(true);
    connect(aHoles, &QAction::toggled, m_view, &View3D::setShowHoles);
    auto* aHw = mView->addAction("Фурнитура в 3D");
    aHw->setCheckable(true);
    aHw->setChecked(true);
    connect(aHw, &QAction::toggled, m_view, &View3D::setShowHardware);
    auto* aGrid = mView->addAction("Сетка пола");
    aGrid->setCheckable(true);
    aGrid->setChecked(true);
    connect(aGrid, &QAction::toggled, m_view, &View3D::setShowGrid);

    auto* mLib = menuBar()->addMenu("&Библиотека");
    auto* aLib = mLib->addAction("Редактировать библиотеку…", QKeySequence("Ctrl+L"), this, &MainWindow::editLibrary);
    mLib->addAction("Импорт прайса фурнитуры (Excel/CSV)…", this, &MainWindow::importPrice);
    mLib->addSeparator();
    mLib->addAction("Импорт библиотеки…", this, &MainWindow::importLibrary);
    mLib->addAction("Экспорт библиотеки…", this, &MainWindow::exportLibrary);
    mLib->addAction("Открыть папку библиотеки", this, [this] {
        QMessageBox::information(this, "Библиотека", "Файл библиотеки:\n" + QDir::toNativeSeparators(libraryPath()));
    });

    auto* tb = addToolBar("Основное");
    tb->setObjectName("main");
    tb->addAction(aCab);
    tb->addAction(aDup);
    tb->addAction(aDel);
    tb->addSeparator();
    tb->addAction(m_undoAct);
    tb->addAction(m_redoAct);
    tb->addSeparator();
    tb->addAction(aIso);
    tb->addAction(aFront);
    tb->addAction(aTop);
    tb->addAction(aSide);
    tb->addAction(aFit);
    tb->addAction(aXray);
    tb->addSeparator();
    tb->addAction(aLib);

    // --- Сигналы
    connect(m_view, &View3D::panelClicked, this, [this](const QUuid& id, bool additive) {
        QSet<QUuid> s = additive ? m_sel : QSet<QUuid>();
        if (!id.isNull()) {
            if (additive && s.contains(id)) s.remove(id);
            else s.insert(id);
        }
        setSelection(s);
    });
    connect(m_view, &View3D::deleteRequested, this, &MainWindow::deleteSelected);
    connect(m_view, &View3D::moveRequested, this, [this](const QVector3D& d) {
        if (m_sel.isEmpty()) return;
        snapshot();
        // Модуль выбран целиком — двигаем его начало, формулы деталей не трогаем
        QSet<QUuid> movedModules;
        for (auto& m : m_pr.modules) {
            bool all = true, any = false;
            for (const auto& p : m_pr.panels)
                if (p.moduleId == m.id) { any = true; all &= m_sel.contains(p.id); }
            if (any && all) { m.origin += d; movedModules.insert(m.id); }
        }
        // Отдельные детали — добавляем сдвиг к формуле положения
        for (auto& p : m_pr.panels)
            if (m_sel.contains(p.id) && !movedModules.contains(p.moduleId))
                for (int i = 0; i < 3; ++i)
                    if (d[i] != 0) p.posExpr[i] = addOffset(p.posExpr[i], d[i]);
        modelChanged(false);
        if (const Panel* p = m_pr.find(m_editor->panelId())) m_editor->setPanel(p);
    });
    connect(m_tree, &QTreeWidget::itemSelectionChanged, this, [this] {
        if (m_updating) return;
        QSet<QUuid> s;
        for (auto* it : m_tree->selectedItems()) {
            const QUuid id(it->data(0, Qt::UserRole).toString());
            if (!id.isNull()) s.insert(id);
            else // выбрана группа — выбрать все её детали
                for (int i = 0; i < it->childCount(); ++i) s.insert(QUuid(it->child(i)->data(0, Qt::UserRole).toString()));
        }
        setSelection(s, true);
    });
    connect(m_editor, &PanelEditor::panelEdited, this, [this](const Panel& p) {
        Panel* cur = m_pr.find(p.id);
        if (!cur) return;
        snapshot();
        Panel np = p;
        if (np.moduleId != cur->moduleId) {
            // Перенос в другой модуль: положение пересчитываем от нового начала (формулы становятся числами)
            const Module* nm = m_pr.module(np.moduleId);
            const QVector3D origin = nm ? nm->origin : QVector3D();
            for (int i = 0; i < 3; ++i) np.posExpr[i] = numToExpr(cur->pos[i] - origin[i]);
        }
        *cur = np;
        modelChanged(true);
    });
    // --- Ниши
    auto applyBlockTo = [this](const QUuid& mid, int zid, Block b, int count) {
        Module* m = m_pr.module(mid);
        if (!m) return;
        snapshot();
        const QString err = applyBlock(*m, zid, b, count);
        if (!err.isEmpty()) {
            m_undo.removeLast();
            statusBar()->showMessage("⚠ " + err, 6000);
            return;
        }
        m_zones->setData(&m_pr, mid);
        modelChanged(true);
        rebuildHardwareTable();
        m_zones->selectZone(zid);
        m_view->setHighlightZone(mid, zid);
    };
    connect(m_zones, &ZonesWidget::blockRequested, this, applyBlockTo);
    connect(m_view, &View3D::blockDropped, this, [this, applyBlockTo](const QUuid& mid, int zid, int block) {
        m_leftTabs->setCurrentWidget(m_zones);
        applyBlockTo(mid, zid, Block(block), m_zones->count());
    });
    connect(m_zones, &ZonesWidget::sizeEdited, this, [this](const QUuid& mid, int zid, int index, const QString& e) {
        Module* m = m_pr.module(mid);
        if (!m) return;
        snapshot();
        setZoneSize(*m, zid, index, e);
        modelChanged(true);
    });
    connect(m_zones, &ZonesWidget::hingeSideRequested, this, [this](const QUuid& mid, int zid, int side) {
        Module* m = m_pr.module(mid);
        if (!m) return;
        snapshot();
        const QString err = setHingeSide(*m, zid, side);
        if (!err.isEmpty()) {
            m_undo.removeLast();
            statusBar()->showMessage("⚠ " + err, 6000);
            return;
        }
        modelChanged(true);
    });
    connect(m_zones, &ZonesWidget::zoneSelected, this, [this](const QUuid& mid, int zid) {
        m_view->setHighlightZone(mid, zid);
    });

    connect(m_params, &ParamsWidget::moduleParamsEdited, this, [this](const QUuid& id, const QVector<Param>& ps) {
        Module* m = m_pr.module(id);
        if (!m) return;
        snapshot();
        m->params = ps;
        modelChanged(true);
        rebuildHardwareTable();
    });
    connect(m_params, &ParamsWidget::projectParamsEdited, this, [this](const QVector<Param>& ps) {
        snapshot();
        m_pr.params = ps;
        modelChanged(true);
        rebuildHardwareTable();
    });
    connect(m_params, &ParamsWidget::moduleOriginEdited, this, [this](const QUuid& id, const QVector3D& o) {
        Module* m = m_pr.module(id);
        if (!m || m->origin == o) return;
        snapshot();
        m->origin = o;
        modelChanged(false);
    });
    connect(m_params, &ParamsWidget::moduleRenamed, this, [this](const QUuid& id, const QString& name) {
        Module* m = m_pr.module(id);
        if (!m || m->name == name) return;
        snapshot();
        m->name = name;
        modelChanged(true);
        rebuildHardwareTable();
    });
    connect(hwAdd, &QPushButton::clicked, this, [this] {
        if (m_lib.hardware.isEmpty()) return;
        snapshot();
        HardwareUse h;
        h.hwId = m_lib.hardware.first().id;
        h.moduleId = currentModule();
        m_pr.hardware.append(h);
        rebuildHardwareTable();
        modelChanged(false);
    });
    connect(hwDel, &QPushButton::clicked, this, [this] {
        const int r = m_hwTable->currentRow();
        if (r < 0 || r >= m_pr.hardware.size()) return;
        snapshot();
        m_pr.hardware.removeAt(r);
        rebuildHardwareTable();
        modelChanged(false);
    });
    connect(m_hwTable, &QTableWidget::cellChanged, this, &MainWindow::hardwareTableEdited);
    connect(m_tabs, &QTabWidget::currentChanged, this, [this](int i) { if (i > 0) recalc(); });
    connect(m_estimate, &EstimateWidget::recalcRequested, this, [this] { m_calcStale = true; recalc(); });
    connect(m_cutting, &CuttingWidget::recalcRequested, this, [this] { m_calcStale = true; recalc(); });

    statusBar()->showMessage("ЛКМ — вращать/выбрать (Ctrl — добавить к выбору), ПКМ — сдвигать вид, "
                             "колесо — масштаб, стрелки/PgUp/PgDn — двигать деталь (Shift — по 1 мм)");
    resize(1500, 900);
    rebuildTree();
    rebuildHardwareTable();
    updateTitle();
    m_view->viewIso();
}

// --- Отмена/повтор

void MainWindow::snapshot()
{
    m_undo.append(QJsonDocument(m_pr.toJson()).toJson(QJsonDocument::Compact));
    if (m_undo.size() > 200) m_undo.removeFirst();
    m_redo.clear();
}

void MainWindow::undo()
{
    if (m_undo.isEmpty()) return;
    m_redo.append(QJsonDocument(m_pr.toJson()).toJson(QJsonDocument::Compact));
    m_pr = Project::fromJson(QJsonDocument::fromJson(m_undo.takeLast()).object());
    modelChanged(true);
    rebuildHardwareTable();
    m_editor->setPanel(nullptr);
    setSelection(m_sel);
}

void MainWindow::redo()
{
    if (m_redo.isEmpty()) return;
    m_undo.append(QJsonDocument(m_pr.toJson()).toJson(QJsonDocument::Compact));
    m_pr = Project::fromJson(QJsonDocument::fromJson(m_redo.takeLast()).object());
    modelChanged(true);
    rebuildHardwareTable();
    m_editor->setPanel(nullptr);
    setSelection(m_sel);
}

void MainWindow::modelChanged(bool rebuildTreeToo)
{
    // Пересчёт формул; при изменении числа полок/дверей корпус перестраивается
    const QStringList errors = regenerateProject(m_pr, m_lib);
    m_modified = true;
    m_calcStale = true;
    m_view->refresh();
    if (rebuildTreeToo) rebuildTree();
    // Выделение могло ссылаться на удалённые детали
    QSet<QUuid> alive;
    for (const auto& id : m_sel)
        if (m_pr.find(id)) alive.insert(id);
    if (alive != m_sel) setSelection(alive);
    if (const Panel* p = m_pr.find(m_editor->panelId())) m_editor->updateValues(*p);
    QTimer::singleShot(0, this, &MainWindow::refreshParams);
    if (!errors.isEmpty())
        statusBar()->showMessage("⚠ " + errors.first() + (errors.size() > 1 ? QString("  (+ещё %1)").arg(errors.size() - 1) : QString()));
    m_undoAct->setEnabled(!m_undo.isEmpty());
    m_redoAct->setEnabled(!m_redo.isEmpty());
    updateTitle();
    if (m_tabs->currentIndex() > 0) recalc();
}

void MainWindow::setSelection(const QSet<QUuid>& ids, bool fromTree)
{
    // Оставляем только существующие детали
    QSet<QUuid> s;
    for (const auto& id : ids)
        if (m_pr.find(id)) s.insert(id);
    m_sel = s;
    m_view->setSelection(s);

    if (!fromTree) {
        m_updating = true;
        m_tree->clearSelection();
        QTreeWidgetItemIterator it(m_tree);
        while (*it) {
            if (s.contains(QUuid((*it)->data(0, Qt::UserRole).toString()))) {
                (*it)->setSelected(true);
                m_tree->scrollToItem(*it);
            }
            ++it;
        }
        m_updating = false;
    }

    // В редакторе — первая выбранная деталь (по порядку в проекте)
    const Panel* first = nullptr;
    for (const auto& p : m_pr.panels)
        if (s.contains(p.id)) { first = &p; break; }
    if (!first || first->id != m_editor->panelId()) m_editor->setPanel(first);
    refreshParams();
    statusBar()->showMessage(s.size() > 1 ? QString("Выбрано деталей: %1").arg(s.size()) : QString());
}

void MainWindow::rebuildTree()
{
    m_updating = true;
    m_tree->clear();
    QHash<QString, QTreeWidgetItem*> groups;
    // Порядок модулей — как в проекте, детали без модуля — в конце
    for (const auto& m : m_pr.modules) {
        auto* item = new QTreeWidgetItem(m_tree, {m.name});
        QFont f = item->font(0);
        f.setBold(true);
        item->setFont(0, f);
        item->setExpanded(true);
        groups.insert(m.name, item);
    }
    for (const auto& p : m_pr.panels) {
        QTreeWidgetItem* parent = nullptr;
        const QString g = p.group.isEmpty() ? QString("Без модуля") : p.group;
        if (!groups.contains(g)) {
            parent = new QTreeWidgetItem(m_tree, {g});
            QFont f = parent->font(0);
            f.setBold(true);
            parent->setFont(0, f);
            parent->setExpanded(true);
            groups.insert(g, parent);
        }
        parent = groups.value(g);
        auto* it = new QTreeWidgetItem(parent, {p.name, QString("%1×%2").arg(numToExpr(std::round(p.length * 10) / 10), numToExpr(std::round(p.width * 10) / 10))});
        it->setData(0, Qt::UserRole, p.id.toString());
        if (!m_lib.material(p.materialId)) it->setForeground(0, Qt::red);
        if (!p.error.isEmpty()) {
            it->setForeground(0, Qt::red);
            it->setToolTip(0, p.error);
        }
        it->setSelected(m_sel.contains(p.id));
    }
    m_updating = false;
}

void MainWindow::rebuildHardwareTable()
{
    m_updating = true;
    m_hwTable->setRowCount(m_pr.hardware.size());
    for (int r = 0; r < m_pr.hardware.size(); ++r) {
        const auto& h = m_pr.hardware[r];
        auto* c = new QComboBox;
        for (const auto& x : m_lib.hardware) c->addItem(x.name, x.id);
        int i = c->findData(h.hwId);
        if (i < 0) { c->addItem("?? " + h.hwId, h.hwId); i = c->count() - 1; }
        c->setCurrentIndex(i);
        connect(c, &QComboBox::currentIndexChanged, this, &MainWindow::hardwareTableEdited);
        m_hwTable->setCellWidget(r, 0, c);
        auto* q = new QTableWidgetItem(h.qtyExpr.isEmpty() ? numToExpr(h.qty) : h.qtyExpr);
        q->setToolTip(QString("= %1").arg(numToExpr(h.qty)));
        m_hwTable->setItem(r, 1, q);
        auto* g = new QTableWidgetItem(h.group);
        g->setFlags(g->flags() & ~Qt::ItemIsEditable);
        m_hwTable->setItem(r, 2, g);
    }
    m_updating = false;
}

void MainWindow::hardwareTableEdited()
{
    if (m_updating) return;
    snapshot();
    for (int r = 0; r < m_hwTable->rowCount() && r < m_pr.hardware.size(); ++r) {
        auto& h = m_pr.hardware[r];
        if (auto* c = qobject_cast<QComboBox*>(m_hwTable->cellWidget(r, 0))) h.hwId = c->currentData().toString();
        if (auto* q = m_hwTable->item(r, 1)) h.qtyExpr = q->text().trimmed().isEmpty() ? "0" : q->text().trimmed();
    }
    modelChanged(false);
    QTimer::singleShot(0, this, &MainWindow::rebuildHardwareTable);
}

void MainWindow::recalc()
{
    if (!m_calcStale) return;
    m_nest = nestProject(m_pr, m_lib);
    m_cutting->setData(m_nest, &m_pr, &m_lib);
    m_estimate->setData(computeEstimate(m_pr, m_lib, &m_nest), &m_pr, &m_lib);
    m_calcStale = false;
}

void MainWindow::updateTitle()
{
    const QString name = m_path.isEmpty() ? m_pr.name : QFileInfo(m_path).fileName();
    setWindowTitle(QString("%1%2 — FurniCAD").arg(name, m_modified ? "*" : ""));
    m_undoAct->setEnabled(!m_undo.isEmpty());
    m_redoAct->setEnabled(!m_redo.isEmpty());
}

// --- Файлы

bool MainWindow::maybeSave()
{
    if (!m_modified) return true;
    const auto r = QMessageBox::question(this, "FurniCAD", "Сохранить изменения в проекте?",
                                         QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel);
    if (r == QMessageBox::Cancel) return false;
    if (r == QMessageBox::Save) return saveProject();
    return true;
}

void MainWindow::closeEvent(QCloseEvent* e)
{
    if (maybeSave()) e->accept();
    else e->ignore();
}

void MainWindow::newProject()
{
    if (!maybeSave()) return;
    m_pr = Project();
    m_path.clear();
    m_undo.clear();
    m_redo.clear();
    m_sel.clear();
    modelChanged(true);
    rebuildHardwareTable();
    setSelection({});
    m_modified = false;
    updateTitle();
    m_view->viewIso();
}

void MainWindow::openProject()
{
    if (!maybeSave()) return;
    const QString path = QFileDialog::getOpenFileName(this, "Открыть проект", QString(), "Проект FurniCAD (*.fcad)");
    if (path.isEmpty()) return;
    Project pr;
    QString err;
    if (!pr.load(path, &err)) {
        QMessageBox::warning(this, "Ошибка", "Не удалось открыть файл:\n" + err);
        return;
    }
    m_pr = pr;
    m_path = path;
    m_undo.clear();
    m_redo.clear();
    m_sel.clear();
    modelChanged(true);
    rebuildHardwareTable();
    setSelection({});
    m_modified = false;
    updateTitle();
    m_view->viewIso();
}

bool MainWindow::saveProject()
{
    if (m_path.isEmpty()) return saveProjectAs();
    QString err;
    if (!m_pr.save(m_path, &err)) {
        QMessageBox::warning(this, "Ошибка", "Не удалось сохранить:\n" + err);
        return false;
    }
    m_modified = false;
    updateTitle();
    statusBar()->showMessage("Сохранено: " + QDir::toNativeSeparators(m_path), 4000);
    return true;
}

bool MainWindow::saveProjectAs()
{
    QString path = QFileDialog::getSaveFileName(this, "Сохранить проект", m_pr.name + ".fcad", "Проект FurniCAD (*.fcad)");
    if (path.isEmpty()) return false;
    if (!path.endsWith(".fcad", Qt::CaseInsensitive)) path += ".fcad";
    m_path = path;
    m_pr.name = QFileInfo(path).completeBaseName();
    return saveProject();
}

void MainWindow::loadExample()
{
    if (!maybeSave()) return;
    m_pr = Project();
    m_pr.name = "Пример: кухня";
    // Параметры проекта: общие для всех модулей
    m_pr.params.append({"ВысотаНиза", "720", "Высота корпусов нижних модулей", 0, ""});
    m_pr.params.append({"Цоколь", "100", "Высота опор", 0, ""});
    m_pr.params.append({"ГлубинаНиза", "560", "Глубина корпусов", 0, ""});
    CabinetParams c = m_lastCabinet;
    c.legHeight = 100;
    struct M { const char* name; double w; int doors, shelves; };
    const M mods[] = {{"Модуль 1 (600)", 600, 1, 1}, {"Модуль 2 (800)", 800, 2, 1}, {"Модуль 3 (400)", 400, 1, 2}};
    double x = 0;
    for (const M& m : mods) {
        c.name = m.name;
        c.width = m.w;
        c.doors = m.doors;
        c.shelves = m.shelves;
        c.origin = QVector3D(float(x), 0, 0);
        const QUuid id = fc::addCabinet(m_pr, c, m_lib);
        // Высота, глубина и цоколь берутся из параметров проекта
        for (auto& p : m_pr.module(id)->params) {
            if (p.name == "H") p.expr = "ВысотаНиза";
            if (p.name == "D") p.expr = "ГлубинаНиза";
            if (p.name == "Legs") p.expr = "Цоколь";
        }
        x += m.w;
    }
    // Ниши: первый модуль — три ящика; второй — перегородка, слева полки и дверь, справа две двери
    if (m_pr.modules.size() == 3) {
        Module& m1 = m_pr.modules[0];
        applyBlock(m1, 1, Block::Clear);
        applyBlock(m1, 1, Block::Drawers, 3);
        Module& m2 = m_pr.modules[1];
        applyBlock(m2, 1, Block::ClearFront);
        applyBlock(m2, 1, Block::Partition, 1);
        const Zone r2 = zonesOf(m2);
        setZoneSize(m2, 1, 0, "350");
        applyBlock(m2, r2.children[0].id, Block::Door);
        applyBlock(m2, r2.children[1].id, Block::FixedShelf, 1);
        const Zone r2b = zonesOf(m2);
        const Zone* right = r2b.find(r2.children[1].id);
        applyBlock(m2, right->children[0].id, Block::Drawers, 1);
        applyBlock(m2, right->children[1].id, Block::DoubleDoor);
        setZoneSize(m2, right->id, 0, "200");
    }
    m_path.clear();
    m_undo.clear();
    m_redo.clear();
    m_sel.clear();
    modelChanged(true);
    rebuildHardwareTable();
    setSelection({});
    m_modified = false;
    updateTitle();
    m_view->viewIso();
}

// --- Правка

QVector3D MainWindow::freeSpot() const
{
    float maxX = 0;
    bool any = false;
    for (const auto& p : m_pr.panels) {
        maxX = std::max(maxX, p.pos.x() + sizeOf(p, m_lib).x());
        any = true;
    }
    return QVector3D(any ? maxX : 0, 0, 0);
}

QUuid MainWindow::currentModule() const
{
    for (const auto& p : m_pr.panels)
        if (m_sel.contains(p.id)) return p.moduleId;
    return {};
}

void MainWindow::refreshParams()
{
    const QUuid cm = currentModule();
    m_params->setData(&m_pr, cm);
    // Ниши: модуль выделения, иначе — последний показанный (например, после перетаскивания блока)
    QUuid zm = cm.isNull() ? m_zones->moduleId() : cm;
    if (!m_pr.module(zm)) zm = QUuid();
    m_zones->setData(&m_pr, zm);
    if (!m_pr.module(zm)) m_view->setHighlightZone({}, 0);
}

void MainWindow::importPrice()
{
    PriceImportDialog dlg(m_lib, this);
    if (dlg.exec() != QDialog::Accepted) return;
    m_lib = dlg.library();
    saveLibrary();
    m_view->clearMeshCache();
    modelChanged(true);
    rebuildHardwareTable();
}

void MainWindow::addPanel(Orient o)
{
    snapshot();
    Panel p;
    p.orient = o;
    p.name = o == Orient::Horiz ? "Полка" : o == Orient::Side ? "Боковина" : o == Orient::FrontV ? "Фасад" : "Панель";
    p.length = o == Orient::Side ? 720 : 600;
    p.width = o == Orient::Horiz || o == Orient::Side ? 560 : 400;
    p.materialId = m_lib.materials.isEmpty() ? QString() : m_lib.materials.first().id;
    p.pos = freeSpot() + QVector3D(m_pr.panels.isEmpty() ? 0 : 50, 0, 0);
    m_pr.panels.append(p);
    m_pr.fillMissingExprs();
    modelChanged(true);
    setSelection({p.id});
}

void MainWindow::addCabinet()
{
    CabinetParams init = m_lastCabinet;
    init.origin = freeSpot();
    CabinetDialog dlg(m_lib, init, this);
    if (dlg.exec() != QDialog::Accepted) return;
    CabinetParams cp = dlg.params();
    // уникальное имя модуля
    QSet<QString> used;
    for (const auto& m : m_pr.modules) used.insert(m.name);
    const QString base = cp.name;
    for (int i = 2; used.contains(cp.name); ++i) cp.name = QString("%1 (%2)").arg(base).arg(i);
    m_lastCabinet = cp;
    m_lastCabinet.name = base;

    snapshot();
    const QUuid id = fc::addCabinet(m_pr, cp, m_lib);
    QSet<QUuid> sel;
    for (const auto& p : m_pr.panels)
        if (p.moduleId == id) sel.insert(p.id);
    modelChanged(true);
    rebuildHardwareTable();
    setSelection(sel);
    m_view->fitAll();
}

void MainWindow::duplicateSelected()
{
    if (m_sel.isEmpty()) return;
    snapshot();
    // Сдвиг копии на ширину выделения по X
    float minX = 1e9f, maxX = -1e9f;
    for (const auto& p : m_pr.panels)
        if (m_sel.contains(p.id)) {
            minX = std::min(minX, p.pos.x());
            maxX = std::max(maxX, p.pos.x() + sizeOf(p, m_lib).x());
        }
    const float dx = std::round(maxX - minX);

    // Модули, выбранные целиком, копируются как модули (с параметрами и фурнитурой)
    QHash<QUuid, QUuid> moduleCopy;
    const int nm = m_pr.modules.size();
    for (int i = 0; i < nm; ++i) {
        const Module src = m_pr.modules[i];
        bool all = true, any = false;
        for (const auto& p : m_pr.panels)
            if (p.moduleId == src.id) { any = true; all &= m_sel.contains(p.id); }
        if (!any || !all) continue;
        Module m = src;
        m.id = QUuid::createUuid();
        QSet<QString> used;
        for (const auto& x : m_pr.modules) used.insert(x.name);
        QString base = src.name;
        for (int k = 2; used.contains(m.name); ++k) m.name = QString("%1 (%2)").arg(base).arg(k);
        m.origin.setX(m.origin.x() + dx);
        m_pr.modules.append(m);
        moduleCopy.insert(src.id, m.id);
        const int nh = m_pr.hardware.size();
        for (int h = 0; h < nh; ++h)
            if (m_pr.hardware[h].moduleId == src.id) {
                HardwareUse hu = m_pr.hardware[h];
                hu.moduleId = m.id;
                m_pr.hardware.append(hu);
            }
    }

    QSet<QUuid> sel;
    const int n = m_pr.panels.size();
    for (int i = 0; i < n; ++i) {
        if (!m_sel.contains(m_pr.panels[i].id)) continue;
        Panel c = m_pr.panels[i];
        c.id = QUuid::createUuid();
        if (moduleCopy.contains(c.moduleId)) c.moduleId = moduleCopy.value(c.moduleId);
        else c.posExpr[0] = addOffset(c.posExpr[0], dx);
        m_pr.panels.append(c);
        sel.insert(c.id);
    }
    modelChanged(true);
    rebuildHardwareTable();
    setSelection(sel);
}

void MainWindow::deleteSelected()
{
    if (m_sel.isEmpty()) return;
    snapshot();
    m_pr.panels.erase(std::remove_if(m_pr.panels.begin(), m_pr.panels.end(),
                                     [this](const Panel& p) { return m_sel.contains(p.id); }),
                      m_pr.panels.end());
    // Модули без деталей удаляются вместе с их фурнитурой
    QSet<QUuid> liveModules;
    for (const auto& p : m_pr.panels) liveModules.insert(p.moduleId);
    QSet<QUuid> deadModules;
    for (const auto& m : m_pr.modules)
        if (!liveModules.contains(m.id)) deadModules.insert(m.id);
    m_pr.modules.erase(std::remove_if(m_pr.modules.begin(), m_pr.modules.end(),
                                      [&](const Module& m) { return deadModules.contains(m.id); }),
                       m_pr.modules.end());
    m_pr.hardware.erase(std::remove_if(m_pr.hardware.begin(), m_pr.hardware.end(),
                                       [&](const HardwareUse& h) { return deadModules.contains(h.moduleId); }),
                        m_pr.hardware.end());
    m_sel.clear();
    modelChanged(true);
    rebuildHardwareTable();
    setSelection({});
}

void MainWindow::assignMaterial()
{
    if (m_sel.isEmpty() || m_lib.materials.isEmpty()) return;
    QStringList names;
    for (const auto& m : m_lib.materials) names << m.name;
    bool ok = false;
    const QString n = QInputDialog::getItem(this, "Материал", QString("Материал для %1 дет.:").arg(m_sel.size()),
                                            names, 0, false, &ok);
    if (!ok) return;
    const QString id = m_lib.materials[names.indexOf(n)].id;
    snapshot();
    for (auto& p : m_pr.panels)
        if (m_sel.contains(p.id)) p.materialId = id;
    modelChanged(true);
    m_editor->setPanel(nullptr);
    setSelection(m_sel);
}

// --- Библиотека

QString MainWindow::libraryPath() const
{
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    QDir().mkpath(dir);
    return QDir(dir).filePath("library.json");
}

void MainWindow::saveLibrary()
{
    QString err;
    if (!m_lib.save(libraryPath(), &err))
        QMessageBox::warning(this, "Библиотека", "Не удалось сохранить библиотеку:\n" + err);
}

void MainWindow::editLibrary()
{
    LibraryDialog dlg(m_lib, this);
    if (dlg.exec() != QDialog::Accepted) return;
    m_lib = dlg.library();
    saveLibrary();
    m_editor->setLibrary(&m_lib);
    m_view->reloadTextures();
    m_view->clearMeshCache();
    modelChanged(true); // толщины материалов могли измениться — пересчитать формулы с t
    rebuildHardwareTable();
    m_editor->setPanel(nullptr);
    setSelection(m_sel);
    if (m_tabs->currentIndex() > 0) recalc();
}

void MainWindow::importLibrary()
{
    const QString path = QFileDialog::getOpenFileName(this, "Импорт библиотеки", QString(), "Библиотека (*.json)");
    if (path.isEmpty()) return;
    Library L;
    QString err;
    if (!L.load(path, &err)) {
        QMessageBox::warning(this, "Ошибка", err);
        return;
    }
    if (QMessageBox::question(this, "Импорт", "Заменить текущую библиотеку цеха импортированной?") != QMessageBox::Yes)
        return;
    m_lib = L;
    saveLibrary();
    m_editor->setLibrary(&m_lib);
    m_view->reloadTextures();
    rebuildHardwareTable();
    m_calcStale = true;
    rebuildTree();
}

void MainWindow::exportLibrary()
{
    const QString path = QFileDialog::getSaveFileName(this, "Экспорт библиотеки", "library.json", "Библиотека (*.json)");
    if (path.isEmpty()) return;
    QString err;
    if (!m_lib.save(path, &err)) QMessageBox::warning(this, "Ошибка", err);
}
