#pragma once
// 3D-вид сцены на OpenGL 3.3: панели с текстурами, цвет кромки на торцах, присадка, выбор мышью.
// Управление: ЛКМ — вращать/выбрать, ПКМ или СКМ — сдвигать, колесо — масштаб,
// стрелки/PgUp/PgDn — двигать выбранную деталь (Shift — шаг 1 мм), Delete — удалить.

#include "core/Project.h"
#include "core/Mesh.h"

#include <QHash>
#include <QMatrix4x4>
#include <QOpenGLBuffer>
#include <QOpenGLFunctions>
#include <QOpenGLShaderProgram>
#include <QOpenGLVertexArrayObject>
#include <QOpenGLWidget>
#include <QSet>

class QOpenGLTexture;

class View3D : public QOpenGLWidget, protected QOpenGLFunctions {
    Q_OBJECT
public:
    explicit View3D(QWidget* parent = nullptr);
    ~View3D() override;

    void setData(const fc::Project* pr, const fc::Library* lib);
    void setSelection(const QSet<QUuid>& ids);
    void refresh();                 // пересобрать геометрию после изменения модели
    void reloadTextures();          // после правки библиотеки

    void setXray(bool on);
    void setShowHoles(bool on);
    void setShowGrid(bool on);
    void setShowHardware(bool on);
    void setHighlightZone(const QUuid& moduleId, int zoneId); // 0 — снять подсветку
    void clearMeshCache();          // после правки моделей фурнитуры в библиотеке

public slots:
    void viewFront();
    void viewTop();
    void viewSide();
    void viewIso();
    void fitAll();

signals:
    void panelClicked(const QUuid& id, bool additive); // id пустой — клик в пустоту
    void moveRequested(const QVector3D& delta);
    void deleteRequested();
    void blockDropped(const QUuid& moduleId, int zoneId, int block); // блок из палитры брошен в нишу

protected:
    void initializeGL() override;
    void resizeGL(int w, int h) override;
    void paintGL() override;
    void mousePressEvent(QMouseEvent* e) override;
    void mouseMoveEvent(QMouseEvent* e) override;
    void mouseReleaseEvent(QMouseEvent* e) override;
    void wheelEvent(QWheelEvent* e) override;
    void keyPressEvent(QKeyEvent* e) override;
    void dragEnterEvent(QDragEnterEvent* e) override;
    void dragMoveEvent(QDragMoveEvent* e) override;
    void dragLeaveEvent(QDragLeaveEvent* e) override;
    void dropEvent(QDropEvent* e) override;

private:
    struct Vtx { float x, y, z, nx, ny, nz, u, v; };
    struct FaceDraw {
        int first, count;
        QColor color;
        QString texture;    // путь, пусто — без текстуры
        int panelIndex;
    };

    void rebuild();
    QMatrix4x4 viewProj() const;
    QVector3D eye() const;
    QUuid pick(const QPoint& pos) const;
    const fc::ZoneBox* pickZone(const QPoint& pos) const;
    void rayAt(const QPoint& pos, QVector3D* origin, QVector3D* dir) const;
    const fc::Mesh& meshFor(const QString& hwId);
    QOpenGLTexture* texture(const QString& path);
    void sceneBounds(QVector3D* mn, QVector3D* mx) const;

    const fc::Project* m_pr = nullptr;
    const fc::Library* m_lib = nullptr;
    QSet<QUuid> m_sel;

    QOpenGLShaderProgram m_prog;
    QOpenGLVertexArrayObject m_vao;
    QOpenGLBuffer m_vbo{QOpenGLBuffer::VertexBuffer};
    QVector<Vtx> m_vertices;
    QVector<FaceDraw> m_faces;
    int m_linesFirst = 0, m_linesCount = 0;     // контуры деталей
    QVector<int> m_lineOwner;                   // индекс панели для каждого отрезка
    int m_holesFirst = 0, m_holesCount = 0;     // диски отверстий (треугольники)
    int m_gridFirst = 0, m_gridCount = 0;
    int m_hwFirst = 0, m_hwCount = 0;          // фурнитура (треугольники)
    int m_hlFirst = 0, m_hlCount = 0, m_hlTris = 0; // подсветка ниши
    QHash<QString, fc::Mesh> m_meshes;         // модели по id фурнитуры
    QUuid m_hlModule;
    int m_hlZone = 0;
    bool m_dirty = true;
    QHash<QString, QOpenGLTexture*> m_textures;

    // Камера
    QVector3D m_target{300, 400, 300};
    float m_dist = 3000, m_yaw = 35, m_pitch = 25;
    QPoint m_pressPos, m_lastPos;
    Qt::MouseButton m_button = Qt::NoButton;
    bool m_dragged = false;

    bool m_xray = false, m_holes = true, m_grid = true, m_showHw = true;
};
