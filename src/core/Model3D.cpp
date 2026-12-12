#include "core/Model3D.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QCoreApplication>
#include <QHash>
#include <QImageReader>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMatrix4x4>
#include <QMutex>
#include <QQuaternion>
#include <QRegularExpression>
#include <QUrl>
#include <QVector4D>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <functional>

namespace model3d {

constexpr qint64 kMaxFile = 256LL << 20; // (bigger files aren't read)
constexpr int kTextureSide = 256;        // (the largest any console draws)

struct Model::Data {
    struct Prim {
        std::vector<QVector3D> pos, nrm, col;
        std::vector<float> u, v;
        std::vector<std::array<int, 4>> joints;
        std::vector<std::array<float, 4>> weights;
        std::vector<uint32_t> index; // (three to a triangle)
        int material = -1;
    };
    struct Node {
        QMatrix4x4 matrix;
        bool useMatrix = false;
        QVector3D t{0, 0, 0}, s{1, 1, 1};
        QQuaternion r;
        int parent = -1, mesh = -1, skin = -1;
        QString name;
    };
    struct Channel {
        int node = 0, path = 0; // (path 0 translation, 1 rotation, 2 scale)
        int interp = 0;         // (0 linear, 1 step, 2 cubic spline: its values only)
        std::vector<float> times;
        std::vector<QVector4D> values;
    };
    struct Anim {
        QString name;
        std::vector<Channel> channels;
        double duration = 0;
    };
    struct Skin {
        std::vector<int> joints;
        std::vector<QMatrix4x4> inverseBind;
    };
    struct Material {
        QVector3D color{1, 1, 1};
        int texture = -1;
        bool twoSided = false;
    };
    std::vector<std::vector<Prim>> meshes;
    std::vector<Node> nodes;
    std::vector<int> drawn; // (the nodes with a mesh in the scene)
    std::vector<Anim> anims;
    std::vector<Skin> skins;
    std::vector<Material> materials;
    QVector3D center;
    float size = 1;

    std::vector<Triangle> pose(int anim, double t, const Bend& bend) const;
    std::vector<QMatrix4x4> worlds(int anim, double t, const Bend& bend = {}) const; // (every node's place)
};

namespace {

QVector4D sample(const Model::Data::Channel& c, double t)
{
    const size_t n = c.times.size();
    auto val = [&](size_t k) { return c.values[c.interp == 2 ? 3 * k + 1 : k]; };
    if (t <= c.times[0])
        return val(0);
    if (t >= c.times[n - 1])
        return val(n - 1);
    const size_t k = size_t(std::upper_bound(c.times.begin(), c.times.end(), float(t)) - c.times.begin()) - 1;
    if (c.interp == 1)
        return val(k);
    const float span = c.times[k + 1] - c.times[k];
    const float a = span > 0 ? float((t - c.times[k]) / span) : 0;
    const QVector4D p = val(k), q = val(k + 1);
    if (c.path == 1) {
        const QQuaternion r = QQuaternion::slerp(QQuaternion(p.w(), p.x(), p.y(), p.z()), QQuaternion(q.w(), q.x(), q.y(), q.z()), a);
        return {r.x(), r.y(), r.z(), r.scalar()};
    }
    return p + (q - p) * a;
}

QImage small(QImage image)
{
    if (image.isNull())
        return {};
    if (image.width() > kTextureSide || image.height() > kTextureSide)
        image = image.scaled(kTextureSide, kTextureSide, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    return image.convertToFormat(QImage::Format_ARGB32);
}

QImage readPicture(const QString& file)
{
    QImageReader reader(file);
    reader.setAutoTransform(true);
    if (reader.size().isValid() && (reader.size().width() > kTextureSide || reader.size().height() > kTextureSide))
        reader.setScaledSize(reader.size().scaled(kTextureSide, kTextureSide, Qt::KeepAspectRatio));
    return small(reader.read());
}

QByteArray readFile(const QString& path, QString* error)
{
    QFile f(path);
    if (f.size() > kMaxFile) {
        *error = QStringLiteral("%1 is over %2 MB.").arg(QFileInfo(path).fileName()).arg(kMaxFile >> 20);
        return {};
    }
    if (!f.open(QIODevice::ReadOnly)) {
        *error = QStringLiteral("Can't read %1.").arg(QFileInfo(path).fileName());
        return {};
    }
    return f.readAll();
}

// ---- Wavefront OBJ ----

void readMtl(const QString& path, Model::Data& d, std::vector<QImage>& textures, QHash<QString, int>& byName)
{
    QFile f(path);
    if (f.size() > kMaxFile || !f.open(QIODevice::ReadOnly | QIODevice::Text))
        return; // (no materials: plain grey)
    const QDir dir = QFileInfo(path).dir();
    int current = -1;
    while (!f.atEnd()) {
        const QString line = QString::fromUtf8(f.readLine()).trimmed();
        const QStringList w = line.split(QRegularExpression(QStringLiteral("\\s+")), Qt::SkipEmptyParts);
        if (w.isEmpty())
            continue;
        if (w[0] == QLatin1String("newmtl") && w.size() > 1) {
            current = int(d.materials.size());
            d.materials.push_back({});
            byName.insert(line.mid(6).trimmed(), current);
        } else if (current >= 0 && w[0] == QLatin1String("Kd") && w.size() >= 4) {
            d.materials[size_t(current)].color = {w[1].toFloat(), w[2].toFloat(), w[3].toFloat()};
        } else if (current >= 0 && w[0] == QLatin1String("map_Kd") && w.size() > 1) {
            QString file = line.mid(6).trimmed();
            if (file.startsWith(QLatin1Char('-'))) // (options first: the file is last)
                file = w.last();
            const QImage t = readPicture(dir.filePath(file.replace(QLatin1Char('\\'), QLatin1Char('/'))));
            if (!t.isNull()) {
                d.materials[size_t(current)].texture = int(textures.size());
                textures.push_back(t);
            }
        }
    }
}

std::shared_ptr<Model::Data> loadObj(const QString& path, std::vector<QImage>& textures, QString* error)
{
    const QByteArray bytes = readFile(path, error);
    if (!error->isEmpty())
        return nullptr;
    auto d = std::make_shared<Model::Data>();
    const QDir dir = QFileInfo(path).dir();
    std::vector<QVector3D> v, vc, vn;
    std::vector<std::array<float, 2>> vt;
    QHash<QString, int> materials;
    d->meshes.emplace_back();
    auto& prims = d->meshes[0];
    QHash<int, size_t> primOf; // (material: its part)
    int material = -1;
    int lineNo = 0;
    for (const QByteArray& raw : bytes.split('\n')) {
        ++lineNo;
        const QString line = QString::fromUtf8(raw).trimmed();
        if (line.isEmpty() || line.startsWith(QLatin1Char('#')))
            continue;
        const QStringList w = line.split(QRegularExpression(QStringLiteral("\\s+")), Qt::SkipEmptyParts);
        const QString& k = w[0];
        auto f = [&](int i, float fallback) { return i < w.size() ? w[i].toFloat() : fallback; };
        if (k == QLatin1String("v")) {
            v.emplace_back(f(1, 0), f(2, 0), f(3, 0));
            vc.push_back(w.size() >= 7 ? QVector3D(f(4, 1), f(5, 1), f(6, 1)) : QVector3D(1, 1, 1));
        } else if (k == QLatin1String("vt")) {
            vt.push_back({f(1, 0), 1 - f(2, 0)}); // (OBJ's v runs up)
        } else if (k == QLatin1String("vn")) {
            vn.emplace_back(f(1, 0), f(2, 0), f(3, 0));
        } else if (k == QLatin1String("mtllib")) {
            readMtl(dir.filePath(line.mid(6).trimmed()), *d, textures, materials);
        } else if (k == QLatin1String("usemtl")) {
            material = materials.value(line.mid(6).trimmed(), -1);
        } else if (k == QLatin1String("f") && w.size() >= 4) {
            if (!primOf.contains(material)) {
                primOf.insert(material, prims.size());
                prims.emplace_back();
                prims.back().material = material;
            }
            Model::Data::Prim& p = prims[primOf.value(material)];
            const uint32_t first = uint32_t(p.pos.size());
            for (int i = 1; i < w.size(); ++i) {
                const QStringList idx = w[i].split(QLatin1Char('/'));
                auto at = [&](int j, size_t count) -> long long {
                    if (j >= idx.size() || idx[j].isEmpty())
                        return -1;
                    const long long n = idx[j].toLongLong();
                    const long long r = n > 0 ? n - 1 : (long long)count + n;
                    return r >= 0 && r < (long long)count ? r : -2;
                };
                const long long pi = at(0, v.size()), ti = at(1, vt.size()), ni = at(2, vn.size());
                if (pi < 0 || ti == -2 || ni == -2) {
                    *error = QStringLiteral("%1, line %2: a face's corner isn't in the file.").arg(QFileInfo(path).fileName()).arg(lineNo);
                    return nullptr;
                }
                p.pos.push_back(v[size_t(pi)]);
                p.col.push_back(vc[size_t(pi)]);
                p.nrm.push_back(ni >= 0 ? vn[size_t(ni)] : QVector3D());
                p.u.push_back(ti >= 0 ? vt[size_t(ti)][0] : 0);
                p.v.push_back(ti >= 0 ? vt[size_t(ti)][1] : 0);
            }
            for (uint32_t i = 1; i + 1 < uint32_t(w.size() - 1); ++i) // (a polygon: a fan)
                p.index.insert(p.index.end(), {first, first + i, first + i + 1});
        }
    }
    d->nodes.emplace_back();
    d->nodes[0].mesh = 0;
    d->drawn = {0};
    return d;
}

// ---- glTF 2.0 (.gltf with its files, or one .glb) ----

struct Gltf {
    QJsonObject j;
    std::vector<QByteArray> buffers;
    QDir dir;

    QJsonObject item(const char* list, int i) const { return j.value(QLatin1String(list)).toArray().at(i).toObject(); }
    int size(const char* list) const { return int(j.value(QLatin1String(list)).toArray().size()); }

    // A data: URI or a file next to the .gltf.
    QByteArray fetch(const QString& uri, QString* error) const
    {
        if (uri.startsWith(QLatin1String("data:"))) {
            const qsizetype comma = uri.indexOf(QLatin1Char(','));
            return comma < 0 ? QByteArray() : QByteArray::fromBase64(uri.mid(comma + 1).toLatin1());
        }
        return readFile(dir.filePath(QUrl::fromPercentEncoding(uri.toUtf8())), error);
    }
    // A buffer view's bytes (and its stride, 0: packed).
    bool view(int v, const char** data, qint64* length, int* stride) const
    {
        const QJsonObject bv = item("bufferViews", v);
        const int b = bv.value(QLatin1String("buffer")).toInt(-1);
        if (b < 0 || b >= int(buffers.size()))
            return false;
        const qint64 off = qint64(bv.value(QLatin1String("byteOffset")).toDouble(0)), len = qint64(bv.value(QLatin1String("byteLength")).toDouble(0));
        if (off < 0 || len < 0 || off + len > buffers[size_t(b)].size())
            return false;
        *data = buffers[size_t(b)].constData() + off;
        *length = len;
        *stride = bv.value(QLatin1String("byteStride")).toInt(0);
        return true;
    }
    // An accessor's numbers (count x components; normalized integers made 0-1), or none if it's broken.
    std::vector<double> read(int a, int* components = nullptr) const
    {
        if (a < 0 || a >= size("accessors"))
            return {};
        const QJsonObject acc = item("accessors", a);
        static const QHash<QString, int> kinds{{QStringLiteral("SCALAR"), 1}, {QStringLiteral("VEC2"), 2}, {QStringLiteral("VEC3"), 3},
                                               {QStringLiteral("VEC4"), 4},   {QStringLiteral("MAT4"), 16}};
        const int n = kinds.value(acc.value(QLatin1String("type")).toString(), 0);
        const int type = acc.value(QLatin1String("componentType")).toInt();
        const int bytes = type == 5120 || type == 5121 ? 1 : type == 5122 || type == 5123 ? 2 : type == 5125 || type == 5126 ? 4 : 0;
        const qint64 count = qint64(acc.value(QLatin1String("count")).toDouble(-1));
        if (n == 0 || bytes == 0 || count < 0 || count > (1 << 24))
            return {};
        if (components)
            *components = n;
        std::vector<double> out(size_t(count * n), 0.0);
        if (!acc.contains(QLatin1String("bufferView"))) // (all zeros; ponytail: sparse accessors aren't read)
            return out;
        const char* data;
        qint64 length;
        int stride;
        if (!view(acc.value(QLatin1String("bufferView")).toInt(-1), &data, &length, &stride))
            return {};
        const qint64 off = qint64(acc.value(QLatin1String("byteOffset")).toDouble(0));
        if (stride == 0)
            stride = n * bytes;
        if (count > 0 && (off < 0 || off + (count - 1) * stride + n * bytes > length))
            return {};
        const bool normalized = acc.value(QLatin1String("normalized")).toBool(false);
        for (qint64 i = 0; i < count; ++i)
            for (int c = 0; c < n; ++c) {
                const char* p = data + off + i * stride + c * bytes;
                double x = 0;
                switch (type) {
                case 5120: { qint8 q; std::memcpy(&q, p, 1); x = normalized ? std::max(q / 127.0, -1.0) : q; break; }
                case 5121: { quint8 q; std::memcpy(&q, p, 1); x = normalized ? q / 255.0 : q; break; }
                case 5122: { qint16 q; std::memcpy(&q, p, 2); x = normalized ? std::max(q / 32767.0, -1.0) : q; break; }
                case 5123: { quint16 q; std::memcpy(&q, p, 2); x = normalized ? q / 65535.0 : q; break; }
                case 5125: { quint32 q; std::memcpy(&q, p, 4); x = q; break; }
                default: { float q; std::memcpy(&q, p, 4); x = std::isfinite(q) ? q : 0; break; }
                }
                out[size_t(i * n + c)] = x;
            }
        return out;
    }
};

std::shared_ptr<Model::Data> loadGltf(const QString& path, std::vector<QImage>& textures, QString* error)
{
    const QByteArray bytes = readFile(path, error);
    if (!error->isEmpty())
        return nullptr;
    const QString name = QFileInfo(path).fileName();
    Gltf g;
    g.dir = QFileInfo(path).dir();
    QByteArray json, bin;
    if (bytes.startsWith("glTF")) { // (binary: a header, then a JSON chunk and a BIN chunk)
        qint64 at = 12;
        while (at + 8 <= bytes.size()) {
            quint32 len, type;
            std::memcpy(&len, bytes.constData() + at, 4);
            std::memcpy(&type, bytes.constData() + at + 4, 4);
            if (at + 8 + qint64(len) > bytes.size())
                break;
            if (type == 0x4E4F534A && json.isEmpty())
                json = bytes.mid(at + 8, len);
            else if (type == 0x004E4942 && bin.isEmpty())
                bin = bytes.mid(at + 8, len);
            at += 8 + qint64(len);
        }
    } else
        json = bytes;
    QJsonParseError pe;
    g.j = QJsonDocument::fromJson(json, &pe).object();
    if (pe.error != QJsonParseError::NoError || g.j.isEmpty()) {
        *error = QStringLiteral("%1 isn't a glTF file.").arg(name);
        return nullptr;
    }
    if (!g.j.value(QLatin1String("asset")).toObject().value(QLatin1String("version")).toString().startsWith(QLatin1Char('2'))) {
        *error = QStringLiteral("%1: only glTF 2.0 files can be read.").arg(name);
        return nullptr;
    }
    for (const QJsonValue& b : g.j.value(QLatin1String("buffers")).toArray()) {
        const QString uri = b.toObject().value(QLatin1String("uri")).toString();
        QByteArray data = uri.isEmpty() ? bin : g.fetch(uri, error);
        if (!error->isEmpty())
            return nullptr;
        if (data.size() < qint64(b.toObject().value(QLatin1String("byteLength")).toDouble(0))) {
            *error = QStringLiteral("%1: a buffer is missing or short%2.").arg(name, uri.isEmpty() || uri.startsWith(QLatin1String("data:")) ? QString() : QStringLiteral(" (%1)").arg(uri));
            return nullptr;
        }
        g.buffers.push_back(data);
    }

    auto d = std::make_shared<Model::Data>();
    // Materials: base colour, its texture, both sides. Only the pictures they use are read.
    QHash<int, int> pictureOf; // (image: texture)
    for (const QJsonValue& mv : g.j.value(QLatin1String("materials")).toArray()) {
        const QJsonObject m = mv.toObject(), pbr = m.value(QLatin1String("pbrMetallicRoughness")).toObject();
        Model::Data::Material mat;
        const QJsonArray f = pbr.value(QLatin1String("baseColorFactor")).toArray();
        if (f.size() >= 3)
            mat.color = {float(f[0].toDouble(1)), float(f[1].toDouble(1)), float(f[2].toDouble(1))};
        mat.twoSided = m.value(QLatin1String("doubleSided")).toBool(false);
        if (pbr.contains(QLatin1String("baseColorTexture"))) {
            const int image = g.item("textures", pbr.value(QLatin1String("baseColorTexture")).toObject().value(QLatin1String("index")).toInt(-1))
                                  .value(QLatin1String("source")).toInt(-1);
            if (image >= 0 && image < g.size("images")) {
                if (!pictureOf.contains(image)) {
                    const QJsonObject im = g.item("images", image);
                    QByteArray data;
                    if (im.contains(QLatin1String("uri"))) {
                        QString ignored;
                        data = g.fetch(im.value(QLatin1String("uri")).toString(), &ignored);
                    } else {
                        const char* p;
                        qint64 len;
                        int stride;
                        if (g.view(im.value(QLatin1String("bufferView")).toInt(-1), &p, &len, &stride))
                            data = QByteArray(p, len);
                    }
                    const QImage t = small(QImage::fromData(data));
                    pictureOf.insert(image, t.isNull() ? -1 : int(textures.size()));
                    if (!t.isNull())
                        textures.push_back(t);
                }
                mat.texture = pictureOf.value(image);
            }
        }
        d->materials.push_back(mat);
    }

    // Meshes: each primitive's corners and its triangles.
    for (const QJsonValue& mv : g.j.value(QLatin1String("meshes")).toArray()) {
        d->meshes.emplace_back();
        for (const QJsonValue& pv : mv.toObject().value(QLatin1String("primitives")).toArray()) {
            const QJsonObject po = pv.toObject(), at = po.value(QLatin1String("attributes")).toObject();
            const int mode = po.value(QLatin1String("mode")).toInt(4);
            if (mode < 4 || mode > 6) // (points and lines aren't drawn)
                continue;
            auto attr = [&](const char* key, int* comps = nullptr) { return at.contains(QLatin1String(key)) ? g.read(at.value(QLatin1String(key)).toInt(), comps) : std::vector<double>(); };
            const std::vector<double> pos = attr("POSITION");
            const size_t n = pos.size() / 3;
            if (n == 0)
                continue;
            Model::Data::Prim p;
            p.material = po.value(QLatin1String("material")).toInt(-1);
            const std::vector<double> nrm = attr("NORMAL"), uv = attr("TEXCOORD_0"), jo = attr("JOINTS_0"), we = attr("WEIGHTS_0");
            int cc = 0;
            const std::vector<double> col = attr("COLOR_0", &cc);
            for (size_t i = 0; i < n; ++i) {
                p.pos.emplace_back(float(pos[3 * i]), float(pos[3 * i + 1]), float(pos[3 * i + 2]));
                p.nrm.push_back(nrm.size() == 3 * n ? QVector3D(float(nrm[3 * i]), float(nrm[3 * i + 1]), float(nrm[3 * i + 2])) : QVector3D());
                p.u.push_back(uv.size() == 2 * n ? float(uv[2 * i]) : 0);
                p.v.push_back(uv.size() == 2 * n ? float(uv[2 * i + 1]) : 0);
                p.col.push_back(cc >= 3 && col.size() == size_t(cc) * n ? QVector3D(float(col[cc * i]), float(col[cc * i + 1]), float(col[cc * i + 2])) : QVector3D(1, 1, 1));
                if (jo.size() == 4 * n && we.size() == 4 * n) {
                    p.joints.push_back({int(jo[4 * i]), int(jo[4 * i + 1]), int(jo[4 * i + 2]), int(jo[4 * i + 3])});
                    p.weights.push_back({float(we[4 * i]), float(we[4 * i + 1]), float(we[4 * i + 2]), float(we[4 * i + 3])});
                }
            }
            std::vector<uint32_t> list;
            if (po.contains(QLatin1String("indices"))) {
                for (double x : g.read(po.value(QLatin1String("indices")).toInt()))
                    list.push_back(uint32_t(x));
            } else
                for (size_t i = 0; i < n; ++i)
                    list.push_back(uint32_t(i));
            if (std::any_of(list.begin(), list.end(), [&](uint32_t i) { return i >= n; })) {
                *error = QStringLiteral("%1: a triangle's corner isn't in its mesh.").arg(name);
                return nullptr;
            }
            if (mode == 4)
                p.index.assign(list.begin(), list.end() - list.size() % 3);
            else
                for (size_t i = 2; i < list.size(); ++i) // (a strip turns every other triangle round; a fan shares the first)
                    if (mode == 6)
                        p.index.insert(p.index.end(), {list[0], list[i - 1], list[i]});
                    else if (i % 2 == 0)
                        p.index.insert(p.index.end(), {list[i - 2], list[i - 1], list[i]});
                    else
                        p.index.insert(p.index.end(), {list[i - 1], list[i - 2], list[i]});
            d->meshes.back().push_back(std::move(p));
        }
    }

    // Nodes: each placed by a matrix, or moved, turned and sized (what animations change).
    const int nodeCount = g.size("nodes");
    d->nodes.resize(size_t(nodeCount));
    for (int i = 0; i < nodeCount; ++i) {
        const QJsonObject no = g.item("nodes", i);
        Model::Data::Node& n = d->nodes[size_t(i)];
        n.name = no.value(QLatin1String("name")).toString();
        const QJsonArray m = no.value(QLatin1String("matrix")).toArray(), t = no.value(QLatin1String("translation")).toArray(),
                         r = no.value(QLatin1String("rotation")).toArray(), s = no.value(QLatin1String("scale")).toArray();
        if (m.size() == 16) {
            n.useMatrix = true;
            for (int c = 0; c < 4; ++c)
                for (int row = 0; row < 4; ++row)
                    n.matrix(row, c) = float(m[c * 4 + row].toDouble());
        }
        if (t.size() == 3)
            n.t = {float(t[0].toDouble()), float(t[1].toDouble()), float(t[2].toDouble())};
        if (r.size() == 4)
            n.r = QQuaternion(float(r[3].toDouble(1)), float(r[0].toDouble()), float(r[1].toDouble()), float(r[2].toDouble())).normalized();
        if (s.size() == 3)
            n.s = {float(s[0].toDouble(1)), float(s[1].toDouble(1)), float(s[2].toDouble(1))};
        n.mesh = no.value(QLatin1String("mesh")).toInt(-1);
        if (n.mesh >= int(d->meshes.size()))
            n.mesh = -1;
        n.skin = no.value(QLatin1String("skin")).toInt(-1);
        for (const QJsonValue& c : no.value(QLatin1String("children")).toArray())
            if (c.toInt(-1) >= 0 && c.toInt() < nodeCount && c.toInt() != i)
                d->nodes[size_t(c.toInt())].parent = i;
    }
    // The scene's nodes (the default scene, else the first, else every node without a parent).
    std::vector<int> roots;
    const QJsonArray scenes = g.j.value(QLatin1String("scenes")).toArray();
    if (!scenes.isEmpty()) {
        for (const QJsonValue& r : scenes.at(std::clamp(g.j.value(QLatin1String("scene")).toInt(0), 0, int(scenes.size()) - 1)).toObject().value(QLatin1String("nodes")).toArray())
            if (r.toInt(-1) >= 0 && r.toInt() < nodeCount)
                roots.push_back(r.toInt());
    } else
        for (int i = 0; i < nodeCount; ++i)
            if (d->nodes[size_t(i)].parent < 0)
                roots.push_back(i);
    std::vector<char> inScene(size_t(nodeCount), 0);
    std::function<void(int, int)> walk = [&](int i, int depth) {
        if (inScene[size_t(i)] || depth > 256)
            return;
        inScene[size_t(i)] = 1;
        if (d->nodes[size_t(i)].mesh >= 0)
            d->drawn.push_back(i);
        for (const QJsonValue& c : g.item("nodes", i).value(QLatin1String("children")).toArray())
            if (c.toInt(-1) >= 0 && c.toInt() < nodeCount)
                walk(c.toInt(), depth + 1);
    };
    for (int r : roots)
        walk(r, 0);

    for (const QJsonValue& sv : g.j.value(QLatin1String("skins")).toArray()) {
        const QJsonObject so = sv.toObject();
        Model::Data::Skin skin;
        for (const QJsonValue& jv : so.value(QLatin1String("joints")).toArray())
            skin.joints.push_back(jv.toInt(-1) >= 0 && jv.toInt() < nodeCount ? jv.toInt() : -1);
        const std::vector<double> inv = so.contains(QLatin1String("inverseBindMatrices")) ? g.read(so.value(QLatin1String("inverseBindMatrices")).toInt()) : std::vector<double>();
        for (size_t k = 0; k < skin.joints.size(); ++k) {
            QMatrix4x4 m;
            if (inv.size() >= 16 * (k + 1))
                for (int c = 0; c < 4; ++c)
                    for (int row = 0; row < 4; ++row)
                        m(row, c) = float(inv[16 * k + size_t(c) * 4 + size_t(row)]);
            skin.inverseBind.push_back(m);
        }
        d->skins.push_back(skin);
    }

    for (const QJsonValue& av : g.j.value(QLatin1String("animations")).toArray()) {
        const QJsonObject ao = av.toObject();
        const QJsonArray samplers = ao.value(QLatin1String("samplers")).toArray();
        Model::Data::Anim anim;
        anim.name = ao.value(QLatin1String("name")).toString();
        for (const QJsonValue& cv : ao.value(QLatin1String("channels")).toArray()) {
            const QJsonObject target = cv.toObject().value(QLatin1String("target")).toObject();
            const QString what = target.value(QLatin1String("path")).toString();
            Model::Data::Channel c;
            c.node = target.value(QLatin1String("node")).toInt(-1);
            c.path = what == QLatin1String("translation") ? 0 : what == QLatin1String("rotation") ? 1 : what == QLatin1String("scale") ? 2 : -1;
            if (c.node < 0 || c.node >= nodeCount || c.path < 0) // (ponytail: morph target weights aren't played)
                continue;
            const QJsonObject so = samplers.at(cv.toObject().value(QLatin1String("sampler")).toInt(-1)).toObject();
            const QString how = so.value(QLatin1String("interpolation")).toString(QStringLiteral("LINEAR"));
            c.interp = how == QLatin1String("STEP") ? 1 : how == QLatin1String("CUBICSPLINE") ? 2 : 0;
            int comps = 0;
            const std::vector<double> in = g.read(so.value(QLatin1String("input")).toInt(-1)), out = g.read(so.value(QLatin1String("output")).toInt(-1), &comps);
            const int want = c.path == 1 ? 4 : 3;
            if (in.empty() || comps != want || out.size() < in.size() * want * (c.interp == 2 ? 3 : 1))
                continue;
            for (double t : in)
                c.times.push_back(float(t));
            for (size_t k = 0; k + want <= out.size(); k += size_t(want))
                c.values.emplace_back(float(out[k]), float(out[k + 1]), float(out[k + 2]), want == 4 ? float(out[k + 3]) : 0.0f);
            anim.duration = std::max(anim.duration, double(c.times.back()));
            anim.channels.push_back(std::move(c));
        }
        d->anims.push_back(std::move(anim));
    }
    return d;
}

} // namespace

std::vector<QMatrix4x4> Model::Data::worlds(int anim, double t, const Bend& bend) const
{
    const size_t n = nodes.size();
    std::vector<QVector3D> T(n), S(n);
    std::vector<QQuaternion> R(n);
    std::vector<char> moved(n, 0);
    for (size_t i = 0; i < n; ++i) {
        T[i] = nodes[i].t;
        R[i] = nodes[i].r;
        S[i] = nodes[i].s;
    }
    if (anim >= 0 && anim < int(anims.size()))
        for (const Channel& c : anims[size_t(anim)].channels) {
            const QVector4D v = sample(c, t);
            moved[size_t(c.node)] = 1;
            if (c.path == 0)
                T[size_t(c.node)] = v.toVector3D();
            else if (c.path == 1)
                R[size_t(c.node)] = QQuaternion(v.w(), v.x(), v.y(), v.z()).normalized();
            else
                S[size_t(c.node)] = v.toVector3D();
        }
    std::vector<QQuaternion> turn(n); // (the pose: turned on top of where the animation has it)
    for (const auto& [i, q] : bend)
        if (i >= 0 && size_t(i) < n)
            turn[size_t(i)] = turn[size_t(i)] * q;
    std::vector<QMatrix4x4> world(n);
    std::vector<char> done(n, 0);
    std::function<const QMatrix4x4&(int)> W = [&](int i) -> const QMatrix4x4& {
        if (!done[size_t(i)]) {
            done[size_t(i)] = 1; // (first: a parent loop in a broken file ends here)
            const Node& nd = nodes[size_t(i)];
            QMatrix4x4 local;
            if (nd.useMatrix && !moved[size_t(i)])
                local = nd.matrix;
            else {
                local.translate(T[size_t(i)]);
                local.rotate(R[size_t(i)]);
                local.scale(S[size_t(i)]);
            }
            if (!turn[size_t(i)].isIdentity())
                local.rotate(turn[size_t(i)]);
            world[size_t(i)] = nd.parent >= 0 ? W(nd.parent) * local : local;
        }
        return world[size_t(i)];
    };

    for (size_t i = 0; i < n; ++i)
        W(int(i));
    return world;
}

std::vector<Triangle> Model::Data::pose(int anim, double t, const Bend& bend) const
{
    const std::vector<QMatrix4x4> world = worlds(anim, t, bend);
    auto W = [&](int i) -> const QMatrix4x4& { return world[size_t(i)]; };
    std::vector<Triangle> out;
    for (int i : drawn) {
        const Node& nd = nodes[size_t(i)];
        const QMatrix4x4 M = W(i), N = M.inverted().transposed();
        const bool mirror = M.determinant() < 0;
        const Skin* skin = nd.skin >= 0 && nd.skin < int(skins.size()) ? &skins[size_t(nd.skin)] : nullptr;
        std::vector<QMatrix4x4> joint;
        if (skin)
            for (size_t k = 0; k < skin->joints.size(); ++k)
                joint.push_back(skin->joints[k] >= 0 ? W(skin->joints[k]) * skin->inverseBind[k] : QMatrix4x4());
        // ponytail: only Kenney's Mini Characters' drawn mouth (their head mesh, the dark mouth corner of the colour map,
        // the front of the face, the middle, below the eyes); another model's stays
        const bool head = nd.name == QLatin1String("head-mesh");
        for (const Prim& p : meshes[size_t(nd.mesh)]) {
            const Material* mat = p.material >= 0 && p.material < int(materials.size()) ? &materials[size_t(p.material)] : nullptr;
            const bool skinned = skin && p.joints.size() == p.pos.size();
            std::vector<QVector3D> wp(p.pos.size()), wn(p.pos.size());
            for (size_t k = 0; k < p.pos.size(); ++k) {
                if (skinned) { // (the mesh's own node doesn't move a skinned mesh: its joints do)
                    QMatrix4x4 m(0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0);
                    float total = 0;
                    for (int c = 0; c < 4; ++c) {
                        const int jn = p.joints[k][size_t(c)];
                        const float w = p.weights[k][size_t(c)];
                        if (w > 0 && jn >= 0 && jn < int(joint.size())) {
                            m += joint[size_t(jn)] * w;
                            total += w;
                        }
                    }
                    if (total <= 0)
                        m = M;
                    else if (std::abs(total - 1) > 1e-3f)
                        m *= 1 / total;
                    wp[k] = m.map(p.pos[k]);
                    wn[k] = m.mapVector(p.nrm[k]);
                } else {
                    wp[k] = M.map(p.pos[k]);
                    wn[k] = N.mapVector(p.nrm[k]);
                }
            }
            for (size_t k = 0; k + 2 < p.index.size(); k += 3) {
                Triangle tr;
                for (int c = 0; c < 3; ++c) {
                    const uint32_t x = p.index[k + size_t(c)];
                    tr.c[c] = {wp[x], wn[x], p.u[x], p.v[x], p.col[x] * (mat ? mat->color : QVector3D(1, 1, 1))};
                }
                if (mirror && !skinned) // (a mirrored node turns its triangles round)
                    std::swap(tr.c[1], tr.c[2]);
                tr.texture = mat ? mat->texture : -1;
                tr.twoSided = mat && mat->twoSided;
                if (head && p.u.size() == p.pos.size() && p.nrm.size() == p.pos.size()) {
                    float u = 0, v = 0, x = 0, y = 0, nz = 0;
                    for (int c = 0; c < 3; ++c) {
                        const uint32_t i = p.index[k + size_t(c)];
                        u += p.u[i] / 3;
                        v += p.v[i] / 3;
                        x += p.pos[i].x() / 3;
                        y += p.pos[i].y() / 3;
                        nz += p.nrm[i].z() / 3;
                    }
                    tr.mouth = u >= 0.4375f && u < 0.5f && v >= 0.85f && v < 0.915f && nz > 0.9f && std::abs(x) < 0.06f && y < 0.445f;
                }
                out.push_back(tr);
            }
        }
    }
    return out;
}

std::vector<Triangle> Model::pose(int animation, double seconds, bool fit, const Bend& bend) const
{
    if (!data)
        return {};
    std::vector<Triangle> out = data->pose(animation, seconds, bend);
    if (fit)
        for (Triangle& t : out)
            for (Corner& c : t.c)
                c.p = (c.p - data->center) / data->size;
    return out;
}

QMatrix4x4 Model::nodeMotion(int animation, double seconds, bool fit, const QString& node, const Bend& bend) const
{
    const int i = data ? int(nodes.indexOf(node)) : -1;
    if (i < 0 || node.isEmpty())
        return {};
    QMatrix4x4 m = data->worlds(animation, seconds, bend)[size_t(i)] * data->worlds(-1, 0)[size_t(i)].inverted();
    if (fit) { // (into the unit box: moved there, the motion, moved back)
        QMatrix4x4 f;
        f.scale(1 / data->size);
        f.translate(-data->center);
        m = f * m * f.inverted();
    }
    return m;
}

double Model::duration(int animation) const
{
    return data && animation >= 0 && animation < int(data->anims.size()) ? data->anims[size_t(animation)].duration : 0;
}

std::shared_ptr<const Model> load(const QString& given, QString* error)
{
    QString why;
    // (a relative path not found from here: one next to the program, like the models that come with MVP, models/3d/...)
    QString path = given;
    if (QFileInfo(given).isRelative() && !QFileInfo(given).isFile())
        if (const QString beside = QDir(QCoreApplication::applicationDirPath()).filePath(given); QFileInfo(beside).isFile())
            path = beside;
    const QFileInfo fi(path);
    if (!fi.isFile()) {
        if (error)
            *error = QStringLiteral("No model file at %1.").arg(path);
        return nullptr;
    }
    struct Entry {
        QDateTime modified;
        qint64 size = 0;
        std::shared_ptr<const Model> model;
        QString error;
    };
    // ponytail: one lock for loading and looking up; per-file locks if big models load while others draw.
    static QMutex mutex;
    static QHash<QString, Entry> cache;
    QMutexLocker lock(&mutex);
    const QString key = fi.absoluteFilePath();
    if (auto it = cache.constFind(key); it != cache.constEnd() && it->modified == fi.lastModified() && it->size == fi.size()) {
        if (error)
            *error = it->error;
        return it->model;
    }
    if (cache.size() >= 32)
        cache.clear();
    auto model = std::make_shared<Model>();
    const QString ext = fi.suffix().toLower();
    std::shared_ptr<Model::Data> d;
    if (ext == QLatin1String("obj"))
        d = loadObj(key, model->textures, &why);
    else if (ext == QLatin1String("gltf") || ext == QLatin1String("glb"))
        d = loadGltf(key, model->textures, &why);
    else
        why = QStringLiteral("3D models are .obj, .gltf or .glb files.");
    if (d) {
        for (int i : d->drawn)
            for (const Model::Data::Prim& p : d->meshes[size_t(d->nodes[size_t(i)].mesh)])
                model->triangles += int(p.index.size() / 3);
        if (model->triangles == 0)
            why = QStringLiteral("%1 has no triangles.").arg(fi.fileName());
    }
    if (d && why.isEmpty()) {
        // Its size and middle standing as made, for fitting it into a unit box.
        QVector3D lo(1e30f, 1e30f, 1e30f), hi(-1e30f, -1e30f, -1e30f);
        for (const Triangle& t : d->pose(-1, 0, {}))
            for (const Corner& c : t.c) {
                lo = QVector3D(std::min(lo.x(), c.p.x()), std::min(lo.y(), c.p.y()), std::min(lo.z(), c.p.z()));
                hi = QVector3D(std::max(hi.x(), c.p.x()), std::max(hi.y(), c.p.y()), std::max(hi.z(), c.p.z()));
            }
        d->center = (lo + hi) / 2;
        const QVector3D e = hi - lo;
        d->size = std::max({e.x(), e.y(), e.z(), 1e-6f});
        for (const Model::Data::Node& nd : d->nodes)
            model->nodes << nd.name;
        for (size_t a = 0; a < d->anims.size(); ++a)
            model->animations << (d->anims[a].name.isEmpty() ? QStringLiteral("Animation %1").arg(a + 1) : d->anims[a].name);
        model->data = d;
    } else
        model.reset();
    cache.insert(key, {fi.lastModified(), fi.size(), model, why});
    if (error)
        *error = why;
    return model;
}

} // namespace model3d
