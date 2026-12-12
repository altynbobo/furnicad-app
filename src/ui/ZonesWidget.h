#pragma once
// Ниши модуля-скелета: палитра блоков (перетащите в нишу в 3D или нажмите «Вставить»)
// и дерево ниш выбранного модуля. Размер части ниши — «*» (поровну), число или формула.

#include "core/Skeleton.h"

#include <QWidget>

class QTreeWidget;
class QTreeWidgetItem;
class QListWidget;
class QSpinBox;
class QLabel;

class ZonesWidget : public QWidget {
    Q_OBJECT
public:
    explicit ZonesWidget(QWidget* parent = nullptr);
    void setData(const fc::Project* pr, const QUuid& moduleId);
    void selectZone(int zoneId);
    int count() const;
    QUuid moduleId() const { return m_moduleId; }

signals:
    void blockRequested(const QUuid& moduleId, int zoneId, fc::Block b, int count);
    void sizeEdited(const QUuid& moduleId, int zoneId, int index, const QString& expr);
    void hingeSideRequested(const QUuid& moduleId, int zoneId, int side);
    void zoneSelected(const QUuid& moduleId, int zoneId);

private:
    void fillTree(QTreeWidgetItem* parent, const fc::Zone& z, int parentId, int index, const fc::Module& m);
    int currentZone() const;

    const fc::Project* m_pr = nullptr;
    QUuid m_moduleId;
    bool m_loading = false;
    QListWidget* m_palette;
    QSpinBox* m_count;
    QTreeWidget* m_tree;
    QLabel* m_hint;
};
