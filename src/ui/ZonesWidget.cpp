#include "ui/ZonesWidget.h"

#include <QDrag>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QListWidget>
#include <QMimeData>
#include <QMouseEvent>
#include <QPushButton>
#include <QSpinBox>
#include <QTreeWidget>
#include <QVBoxLayout>

using namespace fc;

namespace {

// Палитра: элементы перетаскиваются с MIME-типом блока
class Palette : public QListWidget {
public:
    using QListWidget::QListWidget;

protected:
    void startDrag(Qt::DropActions) override
    {
        QListWidgetItem* it = currentItem();
        if (!it) return;
        auto* mime = new QMimeData;
        mime->setData("application/x-furnicad-block", QByteArray::number(it->data(Qt::UserRole).toInt()));
        auto* drag = new QDrag(this);
        drag->setMimeData(mime);
        drag->exec(Qt::CopyAction);
    }
};

enum Role { R_Zone = Qt::UserRole, R_Parent, R_Index };

} // namespace

ZonesWidget::ZonesWidget(QWidget* parent) : QWidget(parent)
{
    auto* lay = new QVBoxLayout(this);
    lay->setContentsMargins(4, 4, 4, 4);

    auto* top = new QHBoxLayout;
    top->addWidget(new QLabel("Блоки:"));
    top->addStretch();
    top->addWidget(new QLabel("Кол-во"));
    m_count = new QSpinBox;
    m_count->setRange(1, 20);
    m_count->setValue(1);
    m_count->setToolTip("Сколько перегородок / полок / ящиков вставить");
    top->addWidget(m_count);
    lay->addLayout(top);

    m_palette = new Palette;
    m_palette->setViewMode(QListView::IconMode);
    m_palette->setFlow(QListView::LeftToRight);
    m_palette->setWrapping(true);
    m_palette->setResizeMode(QListView::Adjust);
    m_palette->setMovement(QListView::Static);
    m_palette->setDragEnabled(true);
    m_palette->setDragDropMode(QAbstractItemView::DragOnly);
    m_palette->setSpacing(3);
    m_palette->setMaximumHeight(96);
    m_palette->setToolTip("Перетащите блок в нишу в 3D-окне\nили выберите нишу в списке ниже и дважды щёлкните блок");
    const Block blocks[] = {Block::Partition, Block::FixedShelf, Block::Shelves, Block::Door,
                            Block::DoubleDoor, Block::Drawers, Block::ClearFront, Block::Clear};
    for (Block b : blocks) {
        auto* it = new QListWidgetItem(blockName(b));
        it->setData(Qt::UserRole, int(b));
        it->setSizeHint(QSize(150, 26));
        it->setTextAlignment(Qt::AlignCenter);
        m_palette->addItem(it);
    }
    lay->addWidget(m_palette);

    m_tree = new QTreeWidget;
    m_tree->setHeaderLabels({"Ниша", "Размер части"});
    m_tree->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    m_tree->setColumnWidth(1, 90);
    m_tree->setToolTip("Размер части: «*» — поровну из остатка, число (мм) или формула, например W/3");
    lay->addWidget(m_tree, 1);

    auto* btns = new QHBoxLayout;
    auto* apply = new QPushButton("Вставить блок");
    auto* hingeL = new QPushButton("Петли слева");
    auto* hingeR = new QPushButton("Петли справа");
    btns->addWidget(apply);
    btns->addWidget(hingeL);
    btns->addWidget(hingeR);
    lay->addLayout(btns);

    m_hint = new QLabel;
    m_hint->setWordWrap(true);
    m_hint->setStyleSheet("color:#555;");
    lay->addWidget(m_hint);

    auto applyCurrent = [this] {
        const QListWidgetItem* b = m_palette->currentItem();
        const int z = currentZone();
        if (!b || !z || m_moduleId.isNull()) return;
        emit blockRequested(m_moduleId, z, Block(b->data(Qt::UserRole).toInt()), count());
    };
    connect(apply, &QPushButton::clicked, this, applyCurrent);
    connect(m_palette, &QListWidget::itemDoubleClicked, this, applyCurrent);
    connect(hingeL, &QPushButton::clicked, this, [this] { if (currentZone()) emit hingeSideRequested(m_moduleId, currentZone(), 0); });
    connect(hingeR, &QPushButton::clicked, this, [this] { if (currentZone()) emit hingeSideRequested(m_moduleId, currentZone(), 1); });
    connect(m_tree, &QTreeWidget::currentItemChanged, this, [this] {
        if (!m_loading) emit zoneSelected(m_moduleId, currentZone());
    });
    connect(m_tree, &QTreeWidget::itemChanged, this, [this](QTreeWidgetItem* it, int col) {
        if (m_loading || col != 1) return;
        const int parentId = it->data(0, R_Parent).toInt();
        if (!parentId) return;
        emit sizeEdited(m_moduleId, parentId, it->data(0, R_Index).toInt(), it->text(1));
    });
}

int ZonesWidget::count() const { return m_count->value(); }

int ZonesWidget::currentZone() const
{
    const QTreeWidgetItem* it = m_tree->currentItem();
    return it ? it->data(0, R_Zone).toInt() : 0;
}

void ZonesWidget::fillTree(QTreeWidgetItem* parent, const Zone& z, int parentId, int index, const Module& m)
{
    auto* it = parent ? new QTreeWidgetItem(parent) : new QTreeWidgetItem(m_tree);
    it->setText(0, zoneSummary(m, z, *m_pr));
    it->setToolTip(0, it->text(0));
    it->setData(0, R_Zone, z.id);
    it->setData(0, R_Parent, parentId);
    it->setData(0, R_Index, index);
    if (parentId) {
        const Zone root = zonesOf(m);
        const Zone* p = root.find(parentId);
        it->setText(1, p && index < p->sizes.size() ? p->sizes[index] : QString("*"));
        it->setFlags(it->flags() | Qt::ItemIsEditable);
    }
    it->setExpanded(true);
    for (int i = 0; i < z.children.size(); ++i) fillTree(it, z.children[i], z.id, i, m);
}

void ZonesWidget::setData(const Project* pr, const QUuid& moduleId)
{
    m_loading = true;
    const int keep = (moduleId == m_moduleId) ? currentZone() : 0;
    m_pr = pr;
    m_moduleId = moduleId;
    m_tree->clear();
    const Module* m = pr ? pr->module(moduleId) : nullptr;
    if (m && m->kind == "box") {
        fillTree(nullptr, zonesOf(*m), 0, 0, *m);
        m_hint->setText(QString("Модуль «%1». Перетащите блок в нишу в 3D или выберите нишу здесь и дважды "
                                "щёлкните блок.").arg(m->name));
        m_tree->setEnabled(true);
    } else {
        m_hint->setText(m ? "У этого модуля нет ниш (старый корпус или свои детали). Создайте корпус через "
                            "«Добавить корпус» — у него будут ниши."
                          : "Выберите деталь корпуса — здесь появятся его ниши. Блоки можно сразу перетаскивать "
                            "в 3D на любой корпус.");
        m_tree->setEnabled(false);
    }
    m_loading = false;
    if (keep) selectZone(keep);
}

void ZonesWidget::selectZone(int zoneId)
{
    QTreeWidgetItemIterator it(m_tree);
    while (*it) {
        if ((*it)->data(0, R_Zone).toInt() == zoneId) {
            m_loading = true;
            m_tree->setCurrentItem(*it);
            m_loading = false;
            return;
        }
        ++it;
    }
}
