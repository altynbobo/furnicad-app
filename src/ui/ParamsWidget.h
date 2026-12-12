#pragma once
// Параметры модуля и проекта (как «Параметры пользователя» в Fusion 360):
// имя, формула, вычисленное значение, описание. Детали ссылаются на них в формулах.

#include "core/Project.h"

#include <QWidget>

class QTableWidget;
class QLineEdit;
class QDoubleSpinBox;
class QTabWidget;
class QLabel;

class ParamsWidget : public QWidget {
    Q_OBJECT
public:
    explicit ParamsWidget(QWidget* parent = nullptr);
    void setData(const fc::Project* pr, const QUuid& moduleId);
    QUuid moduleId() const { return m_moduleId; }

signals:
    void moduleParamsEdited(const QUuid& moduleId, const QVector<fc::Param>& params);
    void projectParamsEdited(const QVector<fc::Param>& params);
    void moduleOriginEdited(const QUuid& moduleId, const QVector3D& origin);
    void moduleRenamed(const QUuid& moduleId, const QString& name);

private:
    QTableWidget* makeTable();
    void fillTable(QTableWidget* t, const QVector<fc::Param>& ps);
    QVector<fc::Param> readTable(QTableWidget* t) const;

    const fc::Project* m_pr = nullptr;
    QUuid m_moduleId;
    bool m_loading = false;

    QTabWidget* m_tabs;
    QWidget* m_modulePage;
    QLabel* m_noModule;
    QLineEdit* m_name;
    QDoubleSpinBox* m_origin[3];
    QTableWidget* m_moduleTable;
    QTableWidget* m_projectTable;
};
