#pragma once
// A small 3D renderer in the manner of the first 3D consoles (PS1, N64): low resolution, few triangles, small textures,
// 15-bit colour. Deliberately limited. Used by the "scene3d" animation layer (MotionGraphics.cpp).
#include <QImage>
#include <QJsonObject>
#include <QMatrix4x4>
#include <QString>
#include <QVector3D>
#include <functional>
#include <vector>

namespace retro3d {

constexpr int kMaxObjects = 1024;   // objects in one 3D layer
constexpr int kMaxTriangles = 65536; // triangles drawn per frame (the rest are left out; reflections, weather and the sky aside)
constexpr int kMaxLines = 480;      // the most lines of resolution (over the full picture's height)
constexpr int kMaxSegments = 16;    // round shapes: sides at most
constexpr int kMaxPlaneSegments = 32; // planes: squares across at most (finer floors catch lamps' light: it's worked out at corners)
constexpr int kMaxLights = 8;       // lamps (point and spot lights) lighting a frame, besides the far light: the nearest the camera
constexpr int kMaxWeather = 1024;   // rain drops, flakes and the like at amount 1
constexpr int kTexturePs1 = 256, kTextureN64 = 64; // the largest texture side (a PS1 texture page; the N64's 4 KB TMEM)
// "hd": no console's limits: the frame's own size (up to these), full-size smooth textures, full colour, depth-tested.
constexpr int kHdWidth = 4096, kHdHeight = 2160, kTextureHd = 4096;
// The style a Console choice gives (0 PS1, 1 N64, 2 HD).
inline const char* consoleStyle(int choice) { return choice == 2 ? "hd" : choice == 1 ? "n64" : "ps1"; }

// The shapes.
QStringList shapes();
// The biomes: each a sky, fog, light, ground and weather together.
QStringList biomes();
// The weather.
QStringList weathers();
// The layer with its biome's sky, fog, light, ground and weather filled in where it doesn't give its own (as drawn).
QJsonObject withBiomeFilled(const QJsonObject& layer);

// What is wrong with a scene3d layer, or nothing.
QString check(const QJsonObject& layer);

// What a render saw, for the 3D editor: the object on top at each pixel, where each object is, and the camera.
struct Seen {
    std::vector<int> ids;           // (width x height; -1: no object)
    std::vector<QMatrix4x4> frames; // (each object's place: its parent's, moved and turned; no size or pivot)
    std::vector<bool> shown;        // (drawn: it and its parents visible)
    QMatrix4x4 viewProj;
    QVector3D eye;
};
// Draws a scene3d layer whose keyframes and bindings are already worked out, at `pixels` (its own low resolution:
// the caller scales it up without smoothing). `texture` gives an object's picture (its texture or video), or none.
QImage render(const QJsonObject& layer, QSize pixels, const std::function<QImage(const QJsonObject& object)>& texture,
              Seen* seen = nullptr);

// While one is alive on a thread whose OpenGL context is current (the GPU compositor's), render() and drawOver() draw
// the triangles on the GPU (by the same rules; edges can differ by a pixel) and read back the small picture.
// MVP_CPU_3D=1: always on the CPU.
struct GpuScope {
    GpuScope();
    ~GpuScope();
    GpuScope(const GpuScope&) = delete;
    GpuScope& operator=(const GpuScope&) = delete;
    bool previous;
};
// As render(), into a texture of the current OpenGL context (row 0 at the top, nearest filtering, kept until a few
// more renders) for painting through OpenGL; 0 when the GPU can't (no GpuScope, no OpenGL 3.3): use render() then.
unsigned renderTexture(const QJsonObject& layer, QSize pixels, const std::function<QImage(const QJsonObject& object)>& texture);

// The 3D effects and transitions: `layer` drawn `lines` high (96-480; 0: the frame's own size, for HD) for a frame the size of `onto`, blown up in
// blocks over it (premultiplied). An object whose "texture" is "@n" shows pictures[n], made small first as the
// console's were; one whose picture is missing (a transition from nothing) isn't drawn.
void drawOver(QImage& onto, const QJsonObject& layer, int lines, const std::vector<QImage>& pictures);

// What a 3D effect, PiP or transition shows at one moment, worked out without the frames' pixels, so the GPU
// compositor can draw it from its own textures. A picture ("@n") is a part (pixels) of frame 0 (the effect's picture,
// a transition's first) or frame 1 (a transition's second); frame -1: missing (a transition from nothing).
struct Pic {
    int frame = 0;
    QRect rect;
};
struct Shot {
    QJsonObject layer; // (empty: no 3D at this moment)
    int lines = 240;
    std::vector<Pic> pictures;
};
// The pictures cut from the frames, for drawOver (a missing frame or part: a null picture).
std::vector<QImage> cut(const std::vector<Pic>& pictures, const QImage* frame0, const QImage* frame1 = nullptr);
// The largest texture side of the layer's console: drawOver makes bigger pictures this small first, smoothly.
int textureSide(const QJsonObject& layer);
// A picture already on the GPU: a part (texels) of a texture of the current OpenGL context (premultiplied, row 0 at
// the top, at most textureSide() a side); tex 0: missing.
struct GpuPicture {
    unsigned tex = 0;
    QRect rect;
};
// As drawOver, inside a GpuScope, from pictures already on the GPU: the 3D `lines` high for a frame of `frame` pixels,
// into a texture (premultiplied, row 0 at the top, nearest filtering, kept until a few more renders) for the caller
// to blow up over the frame. 0 when the GPU can't: use drawOver then.
unsigned drawOverTexture(const QJsonObject& layer, int lines, QSize frame, const std::vector<GpuPicture>& pictures);

// For scenes made in code: a picture ("@n") standing up facing +z (a plane stood up), w wide and h high round its
// middle; an empty (a joint to hang others on); each with `more` settings.
QJsonObject card(const QString& id, int picture, double w, double h, const QJsonObject& more = {});
QJsonObject empty(const QString& id, const QJsonObject& more = {});

// Triangles in an object's shape (for the limit).
int triangles(const QJsonObject& object);

} // namespace retro3d
