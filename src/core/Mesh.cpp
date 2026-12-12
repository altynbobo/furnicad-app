#include "core/Mesh.h"

#include <QFile>
#include <QFileInfo>
#include <QTextStream>
#include <QtMath>
#include <cmath>
#include <cstring>
#include <limits>

namespace fc {

void Mesh::updateBounds()
{
    const float inf = std::numeric_limits<float>::max();
    bmin = QVector3D(inf, inf, inf);
    bmax = QVector3D(-inf, -inf, -inf);
    for (const auto& v : tri)
        for (int i = 0; i < 3; ++i) {
            bmin[i] = std::min(bmin[i], v[i]);
            bmax[i] = std::max(bmax[i], v[i]);
        }
    if (tri.isEmpty()) bmin = bmax = QVector3D();
}

Mesh loadObj(const QString& path, QString* error)
{
    Mesh m;
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) {
        if (error) *error = f.errorString();
        return m;
    }
    QVector<QVector3D> v;
    QTextStream in(&f);
    while (!in.atEnd()) {
        const QString line = in.readLine().trimmed();
        if (line.startsWith("v ")) {
            const auto p = line.mid(2).split(' ', Qt::SkipEmptyParts);
            if (p.size() >= 3) v.append(QVector3D(p[0].toFloat(), p[1].toFloat(), p[2].toFloat()));
        } else if (line.startsWith("f ")) {
            const auto p = line.mid(2).split(' ', Qt::SkipEmptyParts);
            QVector<int> idx;
            for (const auto& s : p) {
                int i = s.section('/', 0, 0).toInt();
                if (i < 0) i = v.size() + i + 1; // отрицательные индексы — от конца
                idx.append(i - 1);
            }
            for (int k = 1; k + 1 < idx.size(); ++k) { // веер треугольников
                const int a = idx[0], b = idx[k], c = idx[k + 1];
                if (a < 0 || b < 0 || c < 0 || a >= v.size() || b >= v.size() || c >= v.size()) continue;
                m.tri << v[a] << v[b] << v[c];
            }
        }
    }
    if (m.tri.isEmpty() && error) *error = "в файле нет треугольников";
    m.updateBounds();
    return m;
}

Mesh loadStl(const QString& path, QString* error)
{
    Mesh m;
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) {
        if (error) *error = f.errorString();
        return m;
    }
    const QByteArray data = f.readAll();
    // Двоичный STL: 80 байт заголовка + uint32 число треугольников + по 50 байт
    if (data.size() >= 84) {
        quint32 n = 0;
        std::memcpy(&n, data.constData() + 80, 4);
        if (qint64(84) + qint64(n) * 50 == data.size()) {
            const char* p = data.constData() + 84;
            for (quint32 i = 0; i < n; ++i, p += 50) {
                float vals[12];
                std::memcpy(vals, p, 48);
                m.tri << QVector3D(vals[3], vals[4], vals[5]) << QVector3D(vals[6], vals[7], vals[8])
                      << QVector3D(vals[9], vals[10], vals[11]);
            }
            m.updateBounds();
            return m;
        }
    }
    // Текстовый STL
    QTextStream in(data);
    while (!in.atEnd()) {
        const QString line = in.readLine().trimmed();
        if (line.startsWith("vertex", Qt::CaseInsensitive)) {
            const auto p = line.mid(6).split(' ', Qt::SkipEmptyParts);
            if (p.size() >= 3) m.tri << QVector3D(p[0].toFloat(), p[1].toFloat(), p[2].toFloat());
        }
    }
    m.tri.resize(m.tri.size() / 3 * 3);
    if (m.tri.isEmpty() && error) *error = "в файле нет треугольников";
    m.updateBounds();
    return m;
}

Mesh loadMesh(const QString& path, QString* error)
{
    const QString ext = QFileInfo(path).suffix().toLower();
    if (ext == "obj") return loadObj(path, error);
    if (ext == "stl") return loadStl(path, error);
    if (error) *error = "поддерживаются OBJ и STL";
    return {};
}

// --- Встроенные модели

static void addBox(Mesh& m, QVector3D a, QVector3D b)
{
    auto c = [&](int i) { return QVector3D(i & 1 ? b.x() : a.x(), i & 2 ? b.y() : a.y(), i & 4 ? b.z() : a.z()); };
    static const int f[6][4] = {{0, 2, 3, 1}, {4, 5, 7, 6}, {0, 1, 5, 4}, {2, 6, 7, 3}, {0, 4, 6, 2}, {1, 3, 7, 5}};
    for (const auto& q : f) m.tri << c(q[0]) << c(q[1]) << c(q[2]) << c(q[0]) << c(q[2]) << c(q[3]);
}

// Цилиндр вдоль оси axis (0=X,1=Y,2=Z) от a до b, центр (cu, cv) в двух других осях
static void addCylinder(Mesh& m, int axis, float a, float b, float r, float cu, float cv, int seg = 20)
{
    const int u = (axis + 1) % 3, v = (axis + 2) % 3;
    auto P = [&](float along, float ang) {
        QVector3D p;
        p[axis] = along;
        p[u] = cu + r * std::cos(ang);
        p[v] = cv + r * std::sin(ang);
        return p;
    };
    QVector3D ca, cb;
    ca[axis] = a; ca[u] = cu; ca[v] = cv;
    cb[axis] = b; cb[u] = cu; cb[v] = cv;
    for (int i = 0; i < seg; ++i) {
        const float t0 = 2 * float(M_PI) * i / seg, t1 = 2 * float(M_PI) * (i + 1) / seg;
        m.tri << P(a, t0) << P(b, t0) << P(b, t1) << P(a, t0) << P(b, t1) << P(a, t1);
        m.tri << ca << P(a, t1) << P(a, t0);
        m.tri << cb << P(b, t0) << P(b, t1);
    }
}

Mesh builtinMesh(const QString& name)
{
    Mesh m;
    if (name == "handle") {
        // Скоба 128 мм: ножки Ø10 высотой 30, перекладина 150×12×10
        addCylinder(m, 2, 0, 30, 5, -64, 0);
        addCylinder(m, 2, 0, 30, 5, 64, 0);
        addBox(m, {-75, -6, 28}, {75, 6, 38});
    } else if (name == "hinge") {
        // Чашка Ø35 глубиной 11 (в дверь, +Z), плечо внутрь корпуса (−Z) к стороне петель (−X)
        addCylinder(m, 2, 0, 11, 17.5f, 0, 0);
        addBox(m, {-30, -12, -40}, {6, 12, 0});
        addBox(m, {-34, -25, -46}, {-30, 25, -6}); // монтажная планка на боковине
    } else if (name == "leg") {
        // Опора: стойка Ø30 высотой 92 и пята Ø50, крепление сверху (Y = 0), высота 100 → масштаб по Y
        addCylinder(m, 1, -92, 0, 15, 0, 0);
        addCylinder(m, 1, -100, -92, 25, 0, 0);
    } else if (name == "slide") {
        // Направляющая: 12.7 × 35, длина 1 по Z (масштабируется на длину)
        addBox(m, {0, 0, 0}, {12.7f, 35, 1});
    }
    m.updateBounds();
    return m;
}

Mesh meshForModel(const QString& model, double scale, QString* error)
{
    if (model.isEmpty()) return {};
    Mesh m = model.startsWith("builtin:") ? builtinMesh(model.mid(8)) : loadMesh(model, error);
    if (scale != 1 && scale > 0)
        for (auto& v : m.tri) v *= float(scale);
    m.updateBounds();
    return m;
}

} // namespace fc
