#include "ui/View3D.h"

#include <QFileInfo>
#include <QDragEnterEvent>
#include <QKeyEvent>
#include <QMimeData>
#include <QMouseEvent>
#include <QOpenGLTexture>
#include <QWheelEvent>
#include <QtMath>
#include <cmath>
#include <limits>

using namespace fc;

static const char* kVertexShader = R"(
#version 330 core
layout(location = 0) in vec3 aPos;
layout(location = 1) in vec3 aNrm;
layout(location = 2) in vec2 aUV;
uniform mat4 uMVP;
out vec3 vN;
out vec2 vUV;
void main() {
    vN = aNrm;
    vUV = aUV;
    gl_Position = uMVP * vec4(aPos, 1.0);
}
)";

static const char* kFragmentShader = R"(
#version 330 core
in vec3 vN;
in vec2 vUV;
uniform vec4 uColor;
uniform bool uTex;
uniform bool uLit;
uniform bool uTwoSided;
uniform sampler2D uSampler;
uniform vec3 uLight;
out vec4 frag;
void main() {
    vec4 c = uColor;
    if (uTex) c.rgb *= texture(uSampler, vUV).rgb;
    if (uLit) {
        vec3 n = normalize(vN);
        float d = uTwoSided ? abs(dot(n, uLight)) : max(dot(n, uLight), 0.0);
        float back = uTwoSided ? 0.0 : max(dot(n, -uLight), 0.0) * 0.2;
        c.rgb *= 0.5 + 0.5 * d + back;
    }
    frag = c;
}
)";

View3D::View3D(QWidget* parent) : QOpenGLWidget(parent)
{
    setFocusPolicy(Qt::StrongFocus);
    setMinimumSize(300, 200);
    setAcceptDrops(true);
}

View3D::~View3D()
{
    makeCurrent();
    qDeleteAll(m_textures);
    m_vbo.destroy();
    m_vao.destroy();
    doneCurrent();
}

void View3D::setData(const Project* pr, const Library* lib)
{
    m_pr = pr;
    m_lib = lib;
    refresh();
}

void View3D::setSelection(const QSet<QUuid>& ids)
{
    m_sel = ids;
    update();
}

void View3D::refresh()
{
    m_dirty = true;
    update();
}

void View3D::reloadTextures()
{
    makeCurrent();
    qDeleteAll(m_textures);
    m_textures.clear();
    doneCurrent();
    refresh();
}

void View3D::setXray(bool on) { m_xray = on; update(); }
void View3D::setShowHoles(bool on) { m_holes = on; update(); }
void View3D::setShowGrid(bool on) { m_grid = on; update(); }
void View3D::setShowHardware(bool on) { m_showHw = on; update(); }

void View3D::setHighlightZone(const QUuid& moduleId, int zoneId)
{
    if (m_hlModule == moduleId && m_hlZone == zoneId) return;
    m_hlModule = moduleId;
    m_hlZone = zoneId;
    refresh();
}

void View3D::clearMeshCache()
{
    m_meshes.clear();
    refresh();
}

const Mesh& View3D::meshFor(const QString& hwId)
{
    auto it = m_meshes.find(hwId);
    if (it != m_meshes.end()) return it.value();
    Mesh m;
    if (m_lib)
        if (const auto* h = m_lib->hw(hwId)) m = meshForModel(h->model, h->modelScale);
    return m_meshes.insert(hwId, m).value();
}

void View3D::initializeGL()
{
    initializeOpenGLFunctions();
    m_prog.addShaderFromSourceCode(QOpenGLShader::Vertex, kVertexShader);
    m_prog.addShaderFromSourceCode(QOpenGLShader::Fragment, kFragmentShader);
    if (!m_prog.link()) qWarning("Ошибка шейдера: %s", qPrintable(m_prog.log()));
    m_vao.create();
    m_vbo.create();
    m_vbo.setUsagePattern(QOpenGLBuffer::DynamicDraw);
    glEnable(GL_DEPTH_TEST);
    glEnable(GL_MULTISAMPLE);
    glClearColor(0.93f, 0.94f, 0.95f, 1.0f);
}

void View3D::resizeGL(int, int) {}

// --- Построение геометрии

void View3D::rebuild()
{
    m_vertices.clear();
    m_faces.clear();
    m_lineOwner.clear();
    if (!m_pr || !m_lib) {
        m_linesFirst = m_linesCount = m_holesFirst = m_holesCount = m_gridFirst = m_gridCount = 0;
        return;
    }

    auto push = [&](const QVector3D& p, const QVector3D& n, float u, float v) {
        m_vertices.append({p.x(), p.y(), p.z(), n.x(), n.y(), n.z(), u, v});
    };

    // Грани панелей
    for (int pi = 0; pi < m_pr->panels.size(); ++pi) {
        const Panel& p = m_pr->panels[pi];
        const Axes a = axesOf(p.orient);
        const float L = float(p.length), W = float(p.width), T = float(thicknessOf(p, *m_lib));
        const auto* mat = m_lib->material(p.materialId);
        const QColor matColor = mat ? mat->color : QColor(180, 180, 180);
        const QString tex = (mat && !mat->texture.isEmpty() && QFileInfo::exists(mat->texture)) ? mat->texture : QString();

        auto world = [&](float l, float w, float t) {
            QVector3D v = p.pos;
            v[a.l] += l;
            v[a.w] += w;
            v[a.t] += t;
            return v;
        };
        auto axis = [](int i, float s) { QVector3D v; v[i] = s; return v; };

        // Каждая грань — два треугольника; uv в метрах (1 изображение текстуры = 1 м)
        auto quad = [&](QVector3D c0, QVector3D c1, QVector3D c2, QVector3D c3, QVector3D n,
                        QVector2D t0, QVector2D t1, QVector2D t2, QVector2D t3, QColor col, QString texture) {
            const int first = m_vertices.size();
            push(c0, n, t0.x(), t0.y()); push(c1, n, t1.x(), t1.y()); push(c2, n, t2.x(), t2.y());
            push(c0, n, t0.x(), t0.y()); push(c2, n, t2.x(), t2.y()); push(c3, n, t3.x(), t3.y());
            m_faces.append({first, 6, col, texture, pi});
        };
        const float k = 0.001f;
        // Пласти
        for (int side = 0; side < 2; ++side) {
            const float t = side == 0 ? T : 0;
            quad(world(0, 0, t), world(L, 0, t), world(L, W, t), world(0, W, t), axis(a.t, side == 0 ? 1 : -1),
                 {0, 0}, {L * k, 0}, {L * k, W * k}, {0, W * k}, matColor, tex);
        }
        // Торцы: цвет кромки, если она есть
        auto edgeColor = [&](int s) {
            const auto* e = m_lib->edge(p.edges[s]);
            return e ? e->color : matColor.darker(115);
        };
        auto edgeTex = [&](int s) { return m_lib->edge(p.edges[s]) ? QString() : tex; };
        quad(world(0, 0, 0), world(L, 0, 0), world(L, 0, T), world(0, 0, T), axis(a.w, -1),
             {0, 0}, {L * k, 0}, {L * k, T * k}, {0, T * k}, edgeColor(0), edgeTex(0));
        quad(world(0, W, 0), world(L, W, 0), world(L, W, T), world(0, W, T), axis(a.w, 1),
             {0, 0}, {L * k, 0}, {L * k, T * k}, {0, T * k}, edgeColor(1), edgeTex(1));
        quad(world(0, 0, 0), world(0, W, 0), world(0, W, T), world(0, 0, T), axis(a.l, -1),
             {0, 0}, {W * k, 0}, {W * k, T * k}, {0, T * k}, edgeColor(2), edgeTex(2));
        quad(world(L, 0, 0), world(L, W, 0), world(L, W, T), world(L, 0, T), axis(a.l, 1),
             {0, 0}, {W * k, 0}, {W * k, T * k}, {0, T * k}, edgeColor(3), edgeTex(3));
    }

    // Контуры (12 рёбер габарита)
    m_linesFirst = m_vertices.size();
    for (int pi = 0; pi < m_pr->panels.size(); ++pi) {
        const Panel& p = m_pr->panels[pi];
        const QVector3D mn = p.pos, mx = p.pos + sizeOf(p, *m_lib);
        auto c = [&](int i) { return QVector3D(i & 1 ? mx.x() : mn.x(), i & 2 ? mx.y() : mn.y(), i & 4 ? mx.z() : mn.z()); };
        static const int e[12][2] = {{0, 1}, {2, 3}, {4, 5}, {6, 7}, {0, 2}, {1, 3},
                                     {4, 6}, {5, 7}, {0, 4}, {1, 5}, {2, 6}, {3, 7}};
        for (const auto& ed : e) {
            push(c(ed[0]), {}, 0, 0);
            push(c(ed[1]), {}, 0, 0);
            m_lineOwner.append(pi);
        }
    }
    m_linesCount = m_vertices.size() - m_linesFirst;

    // Отверстия: диск на поверхности, чуть наружу
    m_holesFirst = m_vertices.size();
    for (const Panel& p : m_pr->panels)
        for (const Drill& d : p.drills) {
            const auto* dt = m_lib->drill(d.typeId);
            const float r = dt ? float(dt->diameter / 2) : 2.5f;
            QVector3D c, in;
            drillWorld(p, d, *m_lib, &c, &in);
            c -= in * 0.4f;
            // базис в плоскости диска
            QVector3D u = std::abs(in.x()) > 0.5f ? QVector3D(0, 1, 0) : QVector3D(1, 0, 0);
            QVector3D v = QVector3D::crossProduct(in, u);
            const int seg = 20;
            for (int i = 0; i < seg; ++i) {
                const float a0 = 2 * float(M_PI) * i / seg, a1 = 2 * float(M_PI) * (i + 1) / seg;
                push(c, -in, 0, 0);
                push(c + r * (std::cos(a0) * u + std::sin(a0) * v), -in, 0, 0);
                push(c + r * (std::cos(a1) * u + std::sin(a1) * v), -in, 0, 0);
            }
        }
    m_holesCount = m_vertices.size() - m_holesFirst;

    // Фурнитура: модели в положениях, которые рассчитал генератор
    m_hwFirst = m_vertices.size();
    for (const HardwarePlacement& hp : m_pr->placements) {
        const Mesh& mesh = meshFor(hp.hwId);
        for (int i = 0; i + 2 < mesh.tri.size(); i += 3) {
            QVector3D w[3];
            for (int k = 0; k < 3; ++k) {
                const QVector3D& v = mesh.tri[i + k];
                w[k] = hp.pos + hp.axisX * v.x() + hp.axisY * v.y() + hp.axisZ * v.z();
            }
            const QVector3D n = QVector3D::crossProduct(w[1] - w[0], w[2] - w[0]).normalized();
            for (int k = 0; k < 3; ++k) push(w[k], n, 0, 0);
        }
    }
    m_hwCount = m_vertices.size() - m_hwFirst;

    // Подсветка ниши: прозрачный короб + контур
    m_hlFirst = m_vertices.size();
    m_hlTris = 0;
    if (m_hlZone)
        for (const ZoneBox& zb : m_pr->zoneBoxes)
            if (zb.moduleId == m_hlModule && zb.zoneId == m_hlZone) {
                const QVector3D a = zb.min, b = zb.max;
                auto c = [&](int i) { return QVector3D(i & 1 ? b.x() : a.x(), i & 2 ? b.y() : a.y(), i & 4 ? b.z() : a.z()); };
                static const int f[6][4] = {{0, 2, 3, 1}, {4, 5, 7, 6}, {0, 1, 5, 4}, {2, 6, 7, 3}, {0, 4, 6, 2}, {1, 3, 7, 5}};
                for (const auto& q : f) {
                    push(c(q[0]), {}, 0, 0); push(c(q[1]), {}, 0, 0); push(c(q[2]), {}, 0, 0);
                    push(c(q[0]), {}, 0, 0); push(c(q[2]), {}, 0, 0); push(c(q[3]), {}, 0, 0);
                }
                m_hlTris = 36;
                static const int e[12][2] = {{0, 1}, {2, 3}, {4, 5}, {6, 7}, {0, 2}, {1, 3},
                                             {4, 6}, {5, 7}, {0, 4}, {1, 5}, {2, 6}, {3, 7}};
                for (const auto& ed : e) { push(c(ed[0]), {}, 0, 0); push(c(ed[1]), {}, 0, 0); }
                break;
            }
    m_hlCount = m_vertices.size() - m_hlFirst;

    // Сетка пола 100 мм вокруг модели
    m_gridFirst = m_vertices.size();
    {
        QVector3D mn, mx;
        sceneBounds(&mn, &mx);
        const float step = 100;
        const float x0 = std::floor((mn.x() - 1000) / step) * step, x1 = std::ceil((mx.x() + 1000) / step) * step;
        const float z0 = std::floor((mn.z() - 1000) / step) * step, z1 = std::ceil((mx.z() + 1000) / step) * step;
        for (float x = x0; x <= x1; x += step) { push({x, 0, z0}, {}, 0, 0); push({x, 0, z1}, {}, 0, 0); }
        for (float z = z0; z <= z1; z += step) { push({x0, 0, z}, {}, 0, 0); push({x1, 0, z}, {}, 0, 0); }
    }
    m_gridCount = m_vertices.size() - m_gridFirst;

    m_vao.bind();
    m_vbo.bind();
    m_vbo.allocate(m_vertices.constData(), int(m_vertices.size() * sizeof(Vtx)));
    glEnableVertexAttribArray(0);
    glEnableVertexAttribArray(1);
    glEnableVertexAttribArray(2);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(Vtx), reinterpret_cast<void*>(0));
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(Vtx), reinterpret_cast<void*>(3 * sizeof(float)));
    glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, sizeof(Vtx), reinterpret_cast<void*>(6 * sizeof(float)));
    m_vao.release();
}

QOpenGLTexture* View3D::texture(const QString& path)
{
    if (path.isEmpty()) return nullptr;
    auto it = m_textures.find(path);
    if (it != m_textures.end()) return it.value();
    QImage img(path);
    QOpenGLTexture* t = nullptr;
    if (!img.isNull()) {
        t = new QOpenGLTexture(img.convertToFormat(QImage::Format_RGBA8888));
        t->setMinMagFilters(QOpenGLTexture::LinearMipMapLinear, QOpenGLTexture::Linear);
        t->setWrapMode(QOpenGLTexture::Repeat);
    }
    m_textures.insert(path, t);
    return t;
}

void View3D::sceneBounds(QVector3D* mn, QVector3D* mx) const
{
    const float inf = std::numeric_limits<float>::max();
    QVector3D a(inf, inf, inf), b(-inf, -inf, -inf);
    if (m_pr && m_lib)
        for (const Panel& p : m_pr->panels) {
            const QVector3D q = p.pos + sizeOf(p, *m_lib);
            for (int i = 0; i < 3; ++i) {
                a[i] = std::min(a[i], std::min(p.pos[i], q[i]));
                b[i] = std::max(b[i], std::max(p.pos[i], q[i]));
            }
        }
    if (a.x() > b.x()) { a = {0, 0, 0}; b = {600, 720, 560}; }
    *mn = a;
    *mx = b;
}

// --- Камера

QVector3D View3D::eye() const
{
    const float y = qDegreesToRadians(m_yaw), p = qDegreesToRadians(m_pitch);
    return m_target + m_dist * QVector3D(std::cos(p) * std::sin(y), std::sin(p), std::cos(p) * std::cos(y));
}

QMatrix4x4 View3D::viewProj() const
{
    QMatrix4x4 proj, view;
    const float aspect = height() > 0 ? float(width()) / float(height()) : 1.0f;
    proj.perspective(35.0f, aspect, m_dist * 0.01f, m_dist * 50.0f);
    const QVector3D up = std::abs(m_pitch) > 89.0f ? QVector3D(0, 0, m_pitch > 0 ? -1.0f : 1.0f) : QVector3D(0, 1, 0);
    view.lookAt(eye(), m_target, up);
    return proj * view;
}

void View3D::viewFront() { m_yaw = 0; m_pitch = 0; fitAll(); }
void View3D::viewTop() { m_yaw = 0; m_pitch = 89.9f; fitAll(); }
void View3D::viewSide() { m_yaw = 90; m_pitch = 0; fitAll(); }
void View3D::viewIso() { m_yaw = 35; m_pitch = 25; fitAll(); }

void View3D::fitAll()
{
    QVector3D mn, mx;
    sceneBounds(&mn, &mx);
    m_target = (mn + mx) / 2;
    const float radius = std::max((mx - mn).length() / 2, 100.0f);
    m_dist = radius / std::sin(qDegreesToRadians(35.0f / 2)) * 1.05f;
    update();
}

// --- Отрисовка

void View3D::paintGL()
{
    if (m_dirty) {
        rebuild();
        m_dirty = false;
    }
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    if (!m_prog.isLinked() || m_vertices.isEmpty()) return;

    const QMatrix4x4 mvp = viewProj();
    m_prog.bind();
    m_prog.setUniformValue("uMVP", mvp);
    m_prog.setUniformValue("uSampler", 0);
    m_prog.setUniformValue("uLight", (eye() - m_target).normalized() * 0.6f + QVector3D(0.3f, 0.7f, 0.2f).normalized() * 0.4f);
    m_vao.bind();

    // Сетка
    if (m_grid && m_gridCount) {
        m_prog.setUniformValue("uLit", false);
        m_prog.setUniformValue("uTex", false);
        m_prog.setUniformValue("uColor", QVector4D(0.80f, 0.82f, 0.85f, 1));
        glDrawArrays(GL_LINES, m_gridFirst, m_gridCount);
    }

    // Грани
    m_prog.setUniformValue("uLit", true);
    const float alpha = m_xray ? 0.28f : 1.0f;
    if (m_xray) {
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        glDepthMask(GL_FALSE);
    }
    glEnable(GL_POLYGON_OFFSET_FILL);
    glPolygonOffset(1.0f, 1.0f);
    for (const FaceDraw& f : m_faces) {
        QColor c = f.color;
        const bool sel = m_sel.contains(m_pr->panels[f.panelIndex].id);
        if (sel) c = QColor::fromRgbF(c.redF() * 0.55f + 0.45f, c.greenF() * 0.55f + 0.30f, c.blueF() * 0.55f);
        m_prog.setUniformValue("uColor", QVector4D(c.redF(), c.greenF(), c.blueF(), sel && m_xray ? 0.6f : alpha));
        QOpenGLTexture* t = texture(f.texture);
        m_prog.setUniformValue("uTex", t != nullptr);
        if (t) t->bind(0);
        glDrawArrays(GL_TRIANGLES, f.first, f.count);
        if (t) t->release(0);
    }
    glDisable(GL_POLYGON_OFFSET_FILL);
    if (m_xray) {
        glDepthMask(GL_TRUE);
        glDisable(GL_BLEND);
    }

    // Контуры
    m_prog.setUniformValue("uLit", false);
    m_prog.setUniformValue("uTex", false);
    m_prog.setUniformValue("uColor", QVector4D(0.15f, 0.15f, 0.17f, 1));
    glDrawArrays(GL_LINES, m_linesFirst, m_linesCount);
    if (!m_sel.isEmpty()) {
        glDisable(GL_DEPTH_TEST);
        m_prog.setUniformValue("uColor", QVector4D(1.0f, 0.45f, 0.0f, 1));
        for (int i = 0; i < m_lineOwner.size(); ++i)
            if (m_sel.contains(m_pr->panels[m_lineOwner[i]].id))
                glDrawArrays(GL_LINES, m_linesFirst + i * 2, 2);
        glEnable(GL_DEPTH_TEST);
    }

    // Присадка
    if (m_holes && m_holesCount) {
        if (m_xray) glDisable(GL_DEPTH_TEST);
        m_prog.setUniformValue("uColor", QVector4D(0.12f, 0.12f, 0.14f, 1));
        glDrawArrays(GL_TRIANGLES, m_holesFirst, m_holesCount);
        if (m_xray) glEnable(GL_DEPTH_TEST);
    }

    // Фурнитура
    if (m_showHw && m_hwCount) {
        m_prog.setUniformValue("uLit", true);
        m_prog.setUniformValue("uTwoSided", true);
        m_prog.setUniformValue("uColor", QVector4D(0.66f, 0.68f, 0.72f, 1));
        glDrawArrays(GL_TRIANGLES, m_hwFirst, m_hwCount);
        m_prog.setUniformValue("uTwoSided", false);
        m_prog.setUniformValue("uLit", false);
    }

    // Подсветка ниши
    if (m_hlCount) {
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        glDepthMask(GL_FALSE);
        m_prog.setUniformValue("uColor", QVector4D(0.15f, 0.55f, 1.0f, 0.22f));
        glDrawArrays(GL_TRIANGLES, m_hlFirst, m_hlTris);
        glDisable(GL_DEPTH_TEST);
        m_prog.setUniformValue("uColor", QVector4D(0.05f, 0.4f, 0.95f, 1));
        glDrawArrays(GL_LINES, m_hlFirst + m_hlTris, m_hlCount - m_hlTris);
        glEnable(GL_DEPTH_TEST);
        glDepthMask(GL_TRUE);
        glDisable(GL_BLEND);
    }

    m_vao.release();
    m_prog.release();
}

// --- Выбор детали лучом

void View3D::rayAt(const QPoint& pos, QVector3D* origin, QVector3D* dir) const
{
    bool ok = false;
    const QMatrix4x4 inv = viewProj().inverted(&ok);
    const float x = 2.0f * pos.x() / std::max(1, width()) - 1.0f;
    const float y = 1.0f - 2.0f * pos.y() / std::max(1, height());
    const QVector3D a = inv.map(QVector3D(x, y, -1));
    const QVector3D b = inv.map(QVector3D(x, y, 1));
    *origin = a;
    *dir = (b - a).normalized();
}

// Луч и прямоугольный габарит: расстояние до входа или -1
static float rayBox(const QVector3D& a, const QVector3D& dir, const QVector3D& mn, const QVector3D& mx)
{
    float t0 = -std::numeric_limits<float>::max(), t1 = std::numeric_limits<float>::max();
    for (int i = 0; i < 3; ++i) {
        if (std::abs(dir[i]) < 1e-9f) {
            if (a[i] < mn[i] || a[i] > mx[i]) return -1;
            continue;
        }
        float ta = (mn[i] - a[i]) / dir[i], tb = (mx[i] - a[i]) / dir[i];
        if (ta > tb) std::swap(ta, tb);
        t0 = std::max(t0, ta);
        t1 = std::min(t1, tb);
        if (t0 > t1) return -1;
    }
    return t1 > 0 ? std::max(t0, 0.0f) : -1;
}

const ZoneBox* View3D::pickZone(const QPoint& pos) const
{
    if (!m_pr) return nullptr;
    QVector3D a, dir;
    rayAt(pos, &a, &dir);
    const ZoneBox* best = nullptr;
    float bestT = std::numeric_limits<float>::max();
    for (const ZoneBox& zb : m_pr->zoneBoxes) {
        const float t = rayBox(a, dir, zb.min, zb.max);
        if (t < 0) continue;
        // ближайшая; при равном расстоянии (общая передняя грань) — самая вложенная
        if (t < bestT - 1.0f || (std::abs(t - bestT) <= 1.0f && best && zb.depth > best->depth)) {
            bestT = std::min(bestT, t);
            best = &zb;
        }
    }
    return best;
}

QUuid View3D::pick(const QPoint& pos) const
{
    if (!m_pr || !m_lib) return {};
    QVector3D a, dir;
    rayAt(pos, &a, &dir);

    QUuid best;
    float bestT = std::numeric_limits<float>::max();
    for (const Panel& p : m_pr->panels) {
        const QVector3D mn = p.pos, mx = p.pos + sizeOf(p, *m_lib);
        float t0 = -std::numeric_limits<float>::max(), t1 = std::numeric_limits<float>::max();
        bool hit = true;
        for (int i = 0; i < 3 && hit; ++i) {
            if (std::abs(dir[i]) < 1e-9f) {
                if (a[i] < mn[i] || a[i] > mx[i]) hit = false;
                continue;
            }
            float ta = (mn[i] - a[i]) / dir[i], tb = (mx[i] - a[i]) / dir[i];
            if (ta > tb) std::swap(ta, tb);
            t0 = std::max(t0, ta);
            t1 = std::min(t1, tb);
            if (t0 > t1) hit = false;
        }
        if (hit && t1 > 0 && t0 < bestT) {
            bestT = t0;
            best = p.id;
        }
    }
    return best;
}

// --- Мышь и клавиатура

void View3D::mousePressEvent(QMouseEvent* e)
{
    m_pressPos = m_lastPos = e->pos();
    m_button = e->button();
    m_dragged = false;
}

void View3D::mouseMoveEvent(QMouseEvent* e)
{
    const QPoint d = e->pos() - m_lastPos;
    m_lastPos = e->pos();
    if ((e->pos() - m_pressPos).manhattanLength() > 3) m_dragged = true;
    if (!m_dragged) return;

    if (e->buttons() & Qt::LeftButton) {
        m_yaw -= d.x() * 0.4f;
        m_pitch = std::clamp(m_pitch + d.y() * 0.4f, -89.9f, 89.9f);
        update();
    } else if (e->buttons() & (Qt::RightButton | Qt::MiddleButton)) {
        const QVector3D fwd = (m_target - eye()).normalized();
        QVector3D right = QVector3D::crossProduct(fwd, QVector3D(0, 1, 0));
        if (right.lengthSquared() < 1e-6f) right = QVector3D(1, 0, 0);
        right.normalize();
        const QVector3D up = QVector3D::crossProduct(right, fwd).normalized();
        const float k = m_dist * 0.0012f;
        m_target += (-d.x() * right + d.y() * up) * k;
        update();
    }
}

void View3D::mouseReleaseEvent(QMouseEvent* e)
{
    if (!m_dragged && m_button == Qt::LeftButton)
        emit panelClicked(pick(e->pos()), e->modifiers() & Qt::ControlModifier);
    m_button = Qt::NoButton;
}

void View3D::wheelEvent(QWheelEvent* e)
{
    const float steps = e->angleDelta().y() / 120.0f;
    m_dist = std::clamp(m_dist * std::pow(0.88f, steps), 50.0f, 200000.0f);
    update();
}

void View3D::keyPressEvent(QKeyEvent* e)
{
    const float step = (e->modifiers() & Qt::ShiftModifier) ? 1.0f : 10.0f;
    // Направления относительно камеры по горизонтали
    const QVector3D fwd = (m_target - eye());
    QVector3D f(fwd.x(), 0, fwd.z());
    QVector3D r;
    if (f.lengthSquared() < 1e-6f) { f = {0, 0, -1}; }
    f.normalize();
    // Привязка к ближайшей оси
    if (std::abs(f.x()) > std::abs(f.z())) f = {f.x() > 0 ? 1.0f : -1.0f, 0, 0};
    else f = {0, 0, f.z() > 0 ? 1.0f : -1.0f};
    r = QVector3D::crossProduct(f, QVector3D(0, 1, 0));

    switch (e->key()) {
    case Qt::Key_Left: emit moveRequested(-r * step); break;
    case Qt::Key_Right: emit moveRequested(r * step); break;
    case Qt::Key_Up: emit moveRequested(f * step); break;
    case Qt::Key_Down: emit moveRequested(-f * step); break;
    case Qt::Key_PageUp: emit moveRequested(QVector3D(0, step, 0)); break;
    case Qt::Key_PageDown: emit moveRequested(QVector3D(0, -step, 0)); break;
    case Qt::Key_Delete: emit deleteRequested(); break;
    case Qt::Key_F: fitAll(); break;
    default: QOpenGLWidget::keyPressEvent(e);
    }
}

// --- Перетаскивание блоков из палитры в нишу

static const char* kBlockMime = "application/x-furnicad-block";

void View3D::dragEnterEvent(QDragEnterEvent* e)
{
    if (e->mimeData()->hasFormat(kBlockMime)) e->acceptProposedAction();
}

void View3D::dragMoveEvent(QDragMoveEvent* e)
{
    if (!e->mimeData()->hasFormat(kBlockMime)) return;
    const ZoneBox* zb = pickZone(e->position().toPoint());
    if (zb) {
        setHighlightZone(zb->moduleId, zb->zoneId);
        e->acceptProposedAction();
    } else {
        setHighlightZone({}, 0);
        e->ignore();
    }
}

void View3D::dragLeaveEvent(QDragLeaveEvent*)
{
    setHighlightZone({}, 0);
}

void View3D::dropEvent(QDropEvent* e)
{
    const ZoneBox* zb = pickZone(e->position().toPoint());
    if (!zb || !e->mimeData()->hasFormat(kBlockMime)) return;
    const int block = e->mimeData()->data(kBlockMime).toInt();
    const QUuid mid = zb->moduleId;
    const int zid = zb->zoneId;
    e->acceptProposedAction();
    emit blockDropped(mid, zid, block);
}

