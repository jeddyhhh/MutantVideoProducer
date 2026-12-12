#pragma once
// 3D models for the Retro3D renderer: Wavefront OBJ (with its MTL colours and textures) and glTF 2.0 (.gltf, .glb):
// meshes, node trees, materials (base colour, texture, both sides), vertex colours, skins and animations.
// Loaded once and kept (a file changed on disk is read again).
#include <QImage>
#include <QMatrix4x4>
#include <QQuaternion>
#include <QString>
#include <QStringList>
#include <QVector3D>
#include <memory>
#include <vector>

namespace model3d {

struct Corner {
    QVector3D p, n; // (n zero: none in the file, shaded flat)
    float u = 0, v = 0;
    QVector3D color{1, 1, 1}; // (vertex colour times the material's)
};
struct Triangle {
    Corner c[3];
    int texture = -1; // (in textures; -1: none)
    bool twoSided = false;
    bool mouth = false; // (the mouth drawn on the face: a "mouth": false object leaves it out, for a lip-sync mouth)
};

// Parts turned on top of the animation (a part's index in Model::nodes, and the turn in its own axes): a pose.
using Bend = std::vector<std::pair<int, QQuaternion>>;

struct Model {
    std::vector<QImage> textures; // (made small, 256 at most)
    QStringList animations;       // (their names, or "Animation n")
    QStringList nodes;            // (its parts' names, "" for one without: things can hang on a part)
    int triangles = 0;
    // Its triangles at `seconds` into animation `animation` (-1: standing as made), fitted into a unit box round the
    // origin (fit) or as made. The pose time is the caller's to loop.
    std::vector<Triangle> pose(int animation, double seconds, bool fit, const Bend& bend = {}) const;
    double duration(int animation) const;
    // How part `node` has moved at that moment from where it stands as made (in the same space as pose()): something
    // placed against the model as made, moved by this, goes with that part. Identity for a part it doesn't have.
    QMatrix4x4 nodeMotion(int animation, double seconds, bool fit, const QString& node, const Bend& bend = {}) const;

    struct Data;
    std::shared_ptr<const Data> data;
};

// The model in a file (.obj, .gltf, .glb), or null and why not.
std::shared_ptr<const Model> load(const QString& path, QString* error = nullptr);

} // namespace model3d
