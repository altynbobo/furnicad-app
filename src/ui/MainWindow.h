#pragma once
#include "core/CabinetBuilder.h"
#include "core/Estimate.h"

#include <QMainWindow>
#include <QSet>

class QTabWidget;
class QTreeWidget;
class QTableWidget;
class QAction;
class View3D;
class PanelEditor;
class EstimateWidget;
class CuttingWidget;
class ParamsWidget;
class ZonesWidget;

class MainWindow : public QMainWindow {
    Q_OBJECT
public:
    explicit MainWindow(QWidget* parent = nullptr);
    void loadExample();                 // пример: три кухонных модуля

protected:
    void closeEvent(QCloseEvent* e) override;

private:
    // Действия
    void newProject();
    void openProject();
    bool saveProject();
    bool saveProjectAs();
    void addPanel(fc::Orient o);
    void addCabinet();
    void duplicateSelected();
    void deleteSelected();
    void assignMaterial();
    void editLibrary();
    void importLibrary();
    void importPrice();
    void exportLibrary();
    void undo();
    void redo();

    // Состояние
    void snapshot();                    // сохранить состояние перед изменением (для отмены)
    void modelChanged(bool rebuildTree = true); // пересчитать формулы и обновить всё
    void refreshParams();
    QUuid currentModule() const;
    void setSelection(const QSet<QUuid>& ids, bool fromTree = false);
    void rebuildTree();
    void rebuildHardwareTable();
    void hardwareTableEdited();
    void recalc();
    void updateTitle();
    bool maybeSave();
    QString libraryPath() const;
    void saveLibrary();
    QVector3D freeSpot() const;         // точка справа от модели для нового объекта

    fc::Project m_pr;
    fc::Library m_lib;
    QString m_path;
    bool m_modified = false;
    QSet<QUuid> m_sel;
    QVector<QByteArray> m_undo, m_redo;
    fc::NestingResult m_nest;
    bool m_calcStale = true;
    bool m_updating = false;
    fc::CabinetParams m_lastCabinet;

    QTabWidget* m_tabs;
    QTreeWidget* m_tree;
    QTableWidget* m_hwTable;
    View3D* m_view;
    PanelEditor* m_editor;
    ParamsWidget* m_params;
    ZonesWidget* m_zones;
    QTabWidget* m_leftTabs;
    EstimateWidget* m_estimate;
    CuttingWidget* m_cutting;
    QAction* m_undoAct;
    QAction* m_redoAct;
};
