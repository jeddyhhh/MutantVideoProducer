// PiP effects (Editor > Effects > PiP): picture-in-picture moves timed in beats from the project's tempo map. Each one
// draws its event's picture somewhere in the frame: placed, turned, cut to a shape, in perspective, or in pieces. Events
// that show one PiP together (a triptych's three strips, a 2x2 wall's tiles) each take a different Slot.
#include "core/PipEffects.h"

#include "core/EffectHelpers.h"
#include "core/ImageOps.h"
#include "core/TempoMap.h"

#include <QPainter>
#include <QPainterPath>
#include <QPolygonF>
#include <QTransform>
#include <algorithm>
#include <cmath>
#include <map>

namespace {
using fx::choice;
using fx::color;
using fx::flag;
using fx::num;

constexpr double kPi = 3.14159265358979323846;

double clamp01(double v) { return std::clamp(v, 0.0, 1.0); }
double lerp(double a, double b, double t) { return a + (b - a) * t; }
double easeOut(double t) { t = clamp01(t); return 1 - std::pow(1 - t, 3); }
double easeIn(double t) { t = clamp01(t); return t * t * t; }
double easeInOut(double t) { t = clamp01(t); return t < 0.5 ? 4 * t * t * t : 1 - std::pow(-2 * t + 2, 3) / 2; }
double backOut(double t) // (overshoots a little, then settles)
{
    t = clamp01(t);
    const double c = 1.70158;
    return 1 + (c + 1) * std::pow(t - 1, 3) + c * std::pow(t - 1, 2);
}
double frac(double v) { return v - std::floor(v); }
// Moves that land on the beat: n counts them (a whole number: the beat one lands on), each taking `len` (0..1) of the
// gap before it. Returns the moves made, fractions while one is under way (n - len .. n goes from n - 1 to n).
double landed(double n, double len)
{
    len = std::clamp(len, 0.01, 1.0);
    const double m = n + len;
    return std::floor(m) - 1 + easeInOut(frac(m) / len);
}
// The same number for the same two whole numbers, 0..1.
double rnd(int a, int b) { return double(fx::hash32(uint32_t(a + 7919), uint32_t(b + 104729), 0x50495031u) & 0xffffffu) / double(0x1000000); }

enum Shape { Rectangle, Rounded, Circle, Oval, Diamond, Hexagon, Star, Heart };
QStringList shapeNames()
{
    return {QStringLiteral("Rectangle"), QStringLiteral("Rounded"), QStringLiteral("Circle"), QStringLiteral("Oval"),
            QStringLiteral("Diamond"),   QStringLiteral("Hexagon"), QStringLiteral("Star"),   QStringLiteral("Heart")};
}

using pip::Draw;
using pip::Outline;

Outline polygon(QPolygonF points)
{
    Outline o;
    o.points = std::move(points);
    return o;
}
Outline rect(const QRectF& r) { return polygon(QPolygonF{r.topLeft(), r.topRight(), r.bottomRight(), r.bottomLeft()}); }
Outline star(QPointF c, double r, int points, double inner, double turnDeg)
{
    QPolygonF poly;
    points = std::clamp(points, 2, pip::kMaxPoints / 2);
    for (int i = 0; i < 2 * points; ++i) {
        const double a = (i * kPi / points) - kPi / 2 + turnDeg * kPi / 180, rr = i % 2 ? r * inner : r;
        poly << QPointF(c.x() + std::cos(a) * rr, c.y() + std::sin(a) * rr);
    }
    return polygon(poly);
}

// A shape inside the source rectangle (the round ones as wide as they are high, as big as fits).
Outline outlineFor(int shape, const QRectF& r)
{
    const QPointF c = r.center();
    const double m = std::min(r.width(), r.height()) / 2;
    const QRectF square(c.x() - m, c.y() - m, 2 * m, 2 * m);
    Outline o;
    switch (shape) {
    case Rounded: o.kind = Outline::RoundBox; o.box = r; o.radius = m * 0.16; return o;
    case Circle: o.kind = Outline::Ellipse; o.box = square; return o;
    case Oval: o.kind = Outline::Ellipse; o.box = r; return o;
    case Diamond: return polygon(QPolygonF{{c.x(), c.y() - m}, {c.x() + m, c.y()}, {c.x(), c.y() + m}, {c.x() - m, c.y()}});
    case Hexagon: {
        QPolygonF poly;
        for (int i = 0; i < 6; ++i)
            poly << QPointF(c.x() + std::cos(i * kPi / 3) * m, c.y() + std::sin(i * kPi / 3) * m);
        return polygon(poly);
    }
    case Star: return star(c, m, 5, 0.45, 0);
    case Heart: o.kind = Outline::Heart; o.box = square; return o;
    default: return rect(r);
    }
}

// The outline as a path (the GPU shader's shapes: GpuCompositor's kFragPip).
QPainterPath toPath(const Outline& o)
{
    QPainterPath path;
    switch (o.kind) {
    case Outline::Ellipse: path.addEllipse(o.box); break;
    case Outline::RoundBox: path.addRoundedRect(o.box, o.radius, o.radius); break;
    case Outline::Heart: { // a square on its corner and two circles, the point down (as the shader's)
        const QPointF c = o.box.center();
        const double s = o.box.width() / 1.21;
        auto P = [&](double x, double y) { return QPointF(c.x() + x * s, c.y() - (y - 0.552) * s); };
        path.addPolygon(QPolygonF{P(0, 0), P(0.5, 0.5), P(0, 1), P(-0.5, 0.5)});
        path.closeSubpath();
        const double r = std::sqrt(2.0) / 4 * s;
        path.addEllipse(P(0.25, 0.75), r, r);
        path.addEllipse(P(-0.25, 0.75), r, r);
        path = path.simplified();
        break;
    }
    default:
        path.addPolygon(o.points);
        path.closeSubpath();
        break;
    }
    return path;
}

void render(QImage& img, const std::vector<Draw>& draws)
{
    QImage out(img.size(), QImage::Format_ARGB32_Premultiplied);
    out.fill(Qt::transparent);
    QPainter p(&out);
    p.setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform);
    const QBrush texture(img);
    QBrush blurred; // (made the first time a backdrop asks for it)
    for (const Draw& d : draws) {
        if (d.opacity <= 0.003)
            continue;
        const QPainterPath path = toPath(d.outline);
        p.setTransform(d.T);
        p.setOpacity(std::min(1.0, d.opacity));
        if (d.border > 0.05) { // (as wide in the frame whatever the scale: the pen is in source pixels)
            const double s = std::sqrt(std::abs(d.T.m11() * d.T.m22() - d.T.m12() * d.T.m21()));
            if (s > 1e-6) {
                QPen pen(d.borderColor, 2 * d.border / s);
                pen.setJoinStyle(Qt::MiterJoin);
                p.strokePath(path, pen);
            }
        }
        if (d.blur > 0 && blurred.style() == Qt::NoBrush) {
            QImage b = img.copy();
            imageops::boxBlur(b, int(std::lround(d.blur)), int(std::lround(d.blur)), 3);
            blurred = QBrush(b);
        }
        if (d.solid.isValid())
            p.fillPath(path, d.solid);
        else
            p.fillPath(path, d.blur > 0 ? blurred : texture);
        if (d.shade > 0.003)
            p.fillPath(path, QColor(0, 0, 0, int(255 * std::min(1.0, d.shade))));
    }
    p.end();
    img = std::move(out);
}

// Source pixels to the frame: the source's middle to `centre`, turned, scaled.
QTransform place(const QRectF& src, QPointF centre, double scale, double rotDeg, double sx = 1, double sy = 1)
{
    QTransform t;
    t.translate(centre.x(), centre.y());
    t.rotate(rotDeg);
    t.scale(scale * sx, scale * sy);
    t.translate(-src.center().x(), -src.center().y());
    return t;
}
QTransform quad(const QRectF& src, const QPolygonF& to)
{
    QTransform t;
    QTransform::quadToQuad(QPolygonF{src.topLeft(), src.topRight(), src.bottomRight(), src.bottomLeft()}, to, t);
    return t;
}
// Frame-pixel transform M applied after T, about frame point c.
QTransform about(QPointF c, double rotDeg, double sx, double sy, QPointF move = {})
{
    QTransform m;
    m.translate(c.x() + move.x(), c.y() + move.y());
    m.rotate(rotDeg);
    m.scale(sx, sy);
    m.translate(-c.x(), -c.y());
    return m;
}

// A 3D point seen by a camera `f` pixels in front of the frame, the frame's middle at `c` (z towards the camera).
QPointF project(double x, double y, double z, QPointF c, double f) { const double k = f / std::max(1.0, f - z); return {c.x() + x * k, c.y() + y * k}; }

// Everything a PiP needs at one frame.
struct Pip {
    const Params& p;
    const RenderContext& ctx;
    double W, H;      // the frame
    QRectF src;       // the picture (source pixels)
    double fit;       // frame pixels per source pixel with the picture fitted to the frame (Size 1)
    double since = 0; // beats since the event started, less this slot's wait
    double abs = 0;   // the edit's beat (bar 1 = 0), fractions included: what lands on the beat
    double total = 0; // the event's length in beats (0: not known)
    double begin = 0; // beats already gone at the event's start (Already gone: carrying on from the event before)
    int slot = 0;     // 0-based
    double num(const char* id) const { return p.num(QLatin1String(id)); }
    int pick(const char* id) const { return p.choice(QLatin1String(id)); }
    bool on(const char* id) const { return p.flag(QLatin1String(id)); }
    double size() const { return num("size"); }
    QPointF at(double x, double y) const { return {W * (0.5 + x), H * (0.5 + y)}; } // frame widths / heights from the middle
    QPointF home() const { return at(num("x"), num("y")); }
    // How far an arrival `len` beats long has come (0..1), `wait` beats after this slot starts. It lands on a beat of the
    // edit, the one nearest the start + len, so a move lands on the beat whatever its length (one under half a beat
    // long is there at once).
    double arrival(double len, double wait = 0) const
    {
        len = std::max(len, 1e-3);
        const double land = std::round(abs - since + wait + len);
        return clamp01((abs - (land - len)) / len);
    }
    Draw draw(const QTransform& T, double op = 1) const
    {
        Draw d;
        d.src = src;
        d.T = T;
        d.outline = outlineFor(pick("shape"), src);
        d.opacity = num("opacity") * op;
        d.border = num("border") * ctx.scale;
        d.borderColor = p.color(QStringLiteral("borderColor"));
        return d;
    }
    // The picture at (x, y) (frame units from the middle), `scale` of the fitted size, turned rot degrees.
    Draw placed(double x, double y, double scale, double rot = 0, double op = 1, double sx = 1, double sy = 1) const
    {
        return draw(place(src, at(x, y), fit * scale, rot, sx, sy), op);
    }
};

// ---- The settings every PiP has ----------------------------------------------------------------------------------
enum Has { HasPos = 1, HasShape = 2, HasBorder = 4, HasSize = 8, HasStagger = 16 };
struct Defaults {
    double size = 0.4;
    double border = 0;
    int shape = Rectangle;
    double stagger = 1;
    int has = HasPos | HasShape | HasBorder | HasSize | HasStagger;
};

std::vector<ParamDef> pipParams(const Defaults& d, std::vector<ParamDef> own)
{
    std::vector<ParamDef> ps;
    ParamDef slot = num("slot", "Slot", 1, 8, 1, 0);
    slot.tooltip = QStringLiteral("Events showing this PiP together each take a different slot (a strip, a tile, a place in "
                                  "the line, a later start). Adding a PiP to several selected events numbers them.");
    ps.push_back(slot);
    if (d.has & HasSize) {
        ParamDef s = num("size", "Size", 0.02, 2, d.size, 2);
        s.tooltip = QStringLiteral("1: the picture as big as fits the frame");
        ps.push_back(s);
    }
    if (d.has & HasPos) {
        ps.push_back(num("x", "Position X", -1, 1, 0, 2));
        ps.push_back(num("y", "Position Y", -1, 1, 0, 2));
    }
    for (ParamDef& o : own)
        ps.push_back(std::move(o));
    if (d.has & HasShape)
        ps.push_back(choice("shape", "Shape", shapeNames(), d.shape));
    if (d.has & HasBorder) {
        ps.push_back(num("border", "Border", 0, 60, d.border, 0, " px"));
        ps.push_back(color("borderColor", "Border colour", 0xffffff));
    }
    ParamDef fill = choice("fit", "Picture", {QStringLiteral("As it is"), QStringLiteral("Fill the frame")}, 1);
    fill.tooltip = QStringLiteral("Fill the frame: a picture of another shape (4:3, upright) is cut to the frame's shape first");
    ps.push_back(fill);
    ps.push_back(num("opacity", "Opacity", 0, 1, 1));
    ParamDef behind = choice("behind", "Behind it", {QStringLiteral("Nothing"), QStringLiteral("Blurred copy filling the frame")});
    behind.tooltip = QStringLiteral("What shows round the PiP: what is on the tracks below, or its own picture blurred and darkened "
                                    "filling the frame (no black corners when a full-frame PiP turns or shrinks)");
    ps.push_back(behind);
    ps.push_back(num("behindDim", "Darken behind", 0, 1, 0.35));
    if (d.has & HasStagger) {
        ParamDef st = num("stagger", "Wait per slot", 0, 16, d.stagger, 2, " beats");
        st.tooltip = QStringLiteral("Each slot starts this much later than the one before");
        ps.push_back(st);
    }
    ParamDef begin = num("begin", "Already gone", 0, 512, 0, 2, " beats");
    begin.tooltip = QStringLiteral("The move as if it had started this many beats before the event: an event carrying on from "
                                   "the one before it (the same PiP on the next shot) carries on its move");
    ps.push_back(begin);
    ParamDef leave = choice("leave", "Leave", {QStringLiteral("Stay"), QStringLiteral("Fade"), QStringLiteral("Shrink"),
                                                QStringLiteral("Drop"), QStringLiteral("Fly up")});
    leave.tooltip = QStringLiteral("How it goes at the end of the event");
    ps.push_back(leave);
    ps.push_back(num("leaveBeats", "Leave over", 0.25, 8, 1, 2, " beats"));
    ParamDef bpm = num("bpm", "Tempo without a tempo map", 40, 300, 120, 1, " BPM");
    bpm.tooltip = QStringLiteral("The beats follow the project's tempo map (Timeline > Tempo); with none, this tempo");
    ps.push_back(bpm);
    return ps;
}

Pip makePip(QSize frame, const Params& p, const RenderContext& ctx)
{
    Pip pip{p, ctx, double(frame.width()), double(frame.height()), {}, 1};
    const QRectF all(0, 0, frame.width(), frame.height());
    QRectF r = ctx.contentRect.isEmpty() ? all : ctx.contentRect.intersected(all);
    if (r.isEmpty())
        r = all;
    if (p.choice(QStringLiteral("fit")) == 1) { // (cut to the frame's shape, from the middle)
        const double want = pip.W / pip.H;
        if (r.width() / r.height() > want)
            r = QRectF(r.center().x() - r.height() * want / 2, r.top(), r.height() * want, r.height());
        else
            r = QRectF(r.left(), r.center().y() - r.width() / want / 2, r.width(), r.width() / want);
    }
    pip.src = r;
    pip.fit = std::min(pip.W / r.width(), pip.H / r.height());
    // The beats: the tempo map's, else the fallback tempo's.
    const TimeUs start = ctx.timelineTime - ctx.time;
    double since;
    if (ctx.tempo && ctx.tempo->active()) {
        const double b0 = ctx.tempo->beatAt(start);
        pip.abs = ctx.tempo->beatAt(ctx.timelineTime);
        since = pip.abs - b0;
        if (ctx.clipLength > 0)
            pip.total = ctx.tempo->beatAt(start + ctx.clipLength) - b0;
    } else {
        const double perUs = p.num(QStringLiteral("bpm")) / 60.0 / double(kUsPerSecond);
        since = double(ctx.time) * perUs;
        pip.abs = double(ctx.timelineTime) * perUs;
        if (ctx.clipLength > 0)
            pip.total = double(ctx.clipLength) * perUs;
    }
    pip.slot = std::max(0, int(std::lround(p.num(QStringLiteral("slot")))) - 1);
    pip.begin = p.num(QStringLiteral("begin"));
    pip.since = since + pip.begin - pip.slot * p.num(QStringLiteral("stagger"));
    return pip;
}

// The Leave setting, on every copy, over the event's last beats.
void leave(const Pip& pip, std::vector<Draw>& draws)
{
    const int how = pip.pick("leave");
    if (!how || pip.total <= 0)
        return;
    const double left = pip.total - (pip.since + pip.slot * pip.num("stagger") - pip.begin);
    const double e = easeIn(1 - left / pip.num("leaveBeats"));
    if (e <= 0)
        return;
    for (Draw& d : draws) {
        const QPointF c = d.T.map(d.src.center());
        switch (how) {
        case 1: d.opacity *= 1 - e; break;
        case 2: d.T = d.T * about(c, 0, 1 - e, 1 - e); break;
        case 3: d.T = d.T * about(c, e * 25, 1, 1, {0, e * pip.H * 1.3}); break;
        default: d.T = d.T * about(c, 0, 1, 1, {0, -e * pip.H * 1.3}); break;
        }
    }
}

using Builder = std::function<std::vector<Draw>(const Pip&)>;
std::map<QString, Builder>& builders()
{
    static std::map<QString, Builder> map;
    return map;
}

struct Reg {
    std::vector<EffectDef>& list;
    void operator()(const char* id, const char* name, const char* group, const char* description, const Defaults& d,
                    std::vector<ParamDef> own, Builder build) const
    {
        EffectDef e;
        e.id = QStringLiteral("pip_") + QLatin1String(id);
        e.name = QString::fromUtf8(name);
        e.category = QStringLiteral("PiP/") + QLatin1String(group);
        e.description = QString::fromUtf8(description);
        e.params = pipParams(d, std::move(own));
        builders()[e.id] = std::move(build);
        e.apply = [id = e.id](QImage& img, const Params& p, const RenderContext& ctx, std::unique_ptr<EffectState>&) {
            std::vector<Draw> list;
            if (pip::draws(id, img.size(), p, ctx, list))
                render(img, list);
        };
        list.push_back(std::move(e));
    }
};

// A vertical (or level) band of the picture filling the frame: strip i of n, for the strips, reels and triptychs.
Outline band(const Pip& pip, int i, int n, bool across, double gapPx, double scale)
{
    QRectF r = pip.src;
    if (across) {
        const double w = r.width() / n;
        r = QRectF(r.left() + i * w + gapPx / scale / 2, r.top(), std::max(1.0, w - gapPx / scale), r.height());
    } else {
        const double h = r.height() / n;
        r = QRectF(r.left(), r.top() + i * h + gapPx / scale / 2, r.width(), std::max(1.0, h - gapPx / scale));
    }
    return rect(r);
}

} // namespace

bool pip::draws(const QString& type, QSize frame, const Params& p, const RenderContext& ctx, std::vector<Draw>& out)
{
    videoEffects(); // (the PiP effects registered)
    const auto it = builders().find(type);
    if (it == builders().end() || frame.isEmpty())
        return false;
    const Pip q = makePip(frame, p, ctx);
    out = it->second(q);
    leave(q, out);
    if (q.pick("behind") == 1 && !out.empty()) { // its own picture, blurred and darkened, filling the frame behind it
        const double s = std::max(q.W / q.src.width(), q.H / q.src.height()) * 1.04;
        Draw d = q.draw(place(q.src, q.at(0, 0), s, 0));
        d.outline = rect(q.src);
        d.border = 0;
        d.shade = q.num("behindDim");
        d.blur = 0.02 * q.W;
        out.insert(out.begin(), d);
    }
    return true;
}

void addPipEffects(std::vector<EffectDef>& list)
{
    const Reg add{list};
    using V = std::vector<Draw>;

    // ================================ Arrive ================================
    add("polaroids", "Polaroids", "Arrive", "Photos drop in from above and pile up, each tilted its own way.", {0.4, 14, Rectangle, 1},
        {num("tilt", "Tilt", 0, 45, 12, 0, "°"), num("scatter", "Scatter", 0, 0.6, 0.22), num("arrive", "Drop over", 0.1, 4, 0.6, 2, " beats")},
        [](const Pip& q) -> V {
            if (q.since < 0)
                return {};
            const double a = easeOut(q.arrival(q.num("arrive"))), s = q.size();
            const double ox = (rnd(q.slot, 1) - 0.5) * 2 * q.num("scatter"), oy = (rnd(q.slot, 2) - 0.5) * q.num("scatter");
            const double rot = (q.slot % 2 ? 1 : -1) * q.num("tilt") * (0.5 + rnd(q.slot, 3));
            const double x = q.num("x") + ox, y = q.num("y") + oy;
            return {q.placed(lerp(x * 0.4, x, a), lerp(-0.5 - s, y, a), s * lerp(1.15, 1, a), lerp(-2 * rot, rot, a))};
        });
    add("flyby", "Fly-by", "Arrive", "Crosses the frame on an arc, turning as it goes.", {0.38, 6, Rectangle, 2},
        {num("cross", "Crossing", 0.25, 16, 2, 2, " beats"), num("arc", "Arc", -0.6, 0.6, 0.22), num("spin", "Turn", -180, 180, 20, 0, "°"),
         choice("direction", "Direction", {QStringLiteral("Left to right"), QStringLiteral("Right to left"), QStringLiteral("Alternate by slot")}, 2),
         flag("loop", "Again and again", false)},
        [](const Pip& q) -> V {
            double u = q.since / q.num("cross");
            if (q.on("loop"))
                u = frac(u);
            if (u < 0 || u > 1)
                return {};
            const int dir = q.pick("direction");
            const bool rtl = dir == 1 || (dir == 2 && q.slot % 2);
            const double reach = 0.5 + q.size() * 0.6 + 0.05;
            const double x = rtl ? lerp(reach, -reach, u) : lerp(-reach, reach, u);
            return {q.placed(x, q.num("y") - std::sin(kPi * u) * q.num("arc"), q.size(), (u - 0.5) * q.num("spin") * (rtl ? -1 : 1))};
        });
    add("shrink_away", "Shrink Away", "Arrive", "The full picture shrinks away into a corner, turning, uncovering what's below.",
        {1, 8, Rectangle, 0},
        {choice("corner", "Corner", {QStringLiteral("Top right"), QStringLiteral("Bottom right"), QStringLiteral("Bottom left"), QStringLiteral("Top left")}),
         num("turn", "Turn", -180, 180, 30, 0, "°"), num("end", "End size", 0, 1, 0.12), num("length", "Over", 0.25, 32, 4, 2, " beats")},
        [](const Pip& q) -> V {
            const double a = easeIn(q.since / q.num("length"));
            static const double K[4][2] = {{1, -1}, {1, 1}, {-1, 1}, {-1, -1}};
            const int c = q.pick("corner");
            return {q.placed(q.num("x") + a * 0.42 * K[c][0], q.num("y") + a * 0.34 * K[c][1], lerp(q.size(), q.num("end"), a), a * q.num("turn") * K[c][0])};
        });
    add("spin_in", "Spin In", "Arrive", "Spins in from nothing, then keeps turning if you like.", {0.45, 6, Rectangle, 1},
        {num("turns", "Turns", -6, 6, 1, 2), num("arrive", "Spin over", 0.1, 16, 2, 2, " beats"), num("keep", "Then turn", -360, 360, 0, 0, "° a bar")},
        [](const Pip& q) -> V {
            if (q.since < 0)
                return {};
            const double a = easeOut(q.arrival(q.num("arrive")));
            return {q.placed(q.num("x"), q.num("y"), q.size() * a, (1 - a) * q.num("turns") * 360 + q.num("keep") * q.since / 4)};
        });
    add("zoom_through", "Zoom Through", "Arrive", "Grows out of the middle until it fills the frame and beyond: into the next section.",
        {0.15, 0, Circle, 0, HasPos | HasShape | HasBorder | HasStagger},
        {num("from", "From size", 0, 1, 0.15), num("to", "To size", 0.5, 4, 2.3), num("twist", "Turn", -360, 360, 0, 0, "°"),
         num("length", "Over", 0.25, 32, 4, 2, " beats")},
        [](const Pip& q) -> V {
            if (q.since < 0)
                return {};
            const double a = easeIn(q.since / q.num("length"));
            return {q.placed(q.num("x") * (1 - a), q.num("y") * (1 - a), lerp(q.num("from"), q.num("to"), a), q.num("twist") * a)};
        });
    add("rain", "Rain", "Arrive", "Drops in on the beat, sits, then falls away; each slot in its own column.", {0.3, 6, Rectangle, 1},
        {num("hold", "Sit for", 0, 16, 2, 2, " beats"), num("spread", "Columns across", 0, 1, 0.7), num("period", "Again every", 0, 32, 0, 2, " beats")},
        [](const Pip& q) -> V {
            if (q.since < 0)
                return {};
            // (beats since the first drop started falling: it lands on the beat nearest half a beat in)
            double t = q.abs - (std::round(q.abs - q.since + 0.5) - 0.5);
            if (q.num("period") > 0 && t >= 0)
                t = std::fmod(t, q.num("period"));
            if (t < 0)
                return {};
            const double x = q.num("x") + (rnd(q.slot, 5) - 0.5) * q.num("spread");
            const double a = easeOut(t / 0.5), e = easeIn((t - 0.5 - q.num("hold")) / 0.75);
            const double y = lerp(-0.5 - q.size(), q.num("y"), a) + e * 1.4;
            return {q.placed(x, y, q.size(), (rnd(q.slot, 6) - 0.5) * 10 + e * 25)};
        });

    // ================================ Move ================================
    add("orbit", "Orbit", "Move", "Circles the middle; slots share the circle evenly.", {0.3, 4, Circle, 0},
        {num("rx", "Width", 0, 0.6, 0.3), num("ry", "Height", 0, 0.6, 0.24), num("turnsPerBar", "Turns", -2, 2, 0.25, 2, " a bar"),
         num("count", "Slots on the circle", 1, 8, 3, 0), flag("spinWith", "Turn with it", false)},
        [](const Pip& q) -> V {
            const double ang = 2 * kPi * (q.num("turnsPerBar") * (q.since + q.slot * q.num("stagger")) / 4 + q.slot / std::max(1.0, q.num("count")));
            return {q.placed(q.num("x") + q.num("rx") * std::cos(ang), q.num("y") + q.num("ry") * std::sin(ang), q.size(),
                             q.on("spinWith") ? ang * 180 / kPi + 90 : 0)};
        });
    add("bounce", "Bounce", "Move", "Hops on every beat, squashing as it lands, drifting from side to side.", {0.36, 6, Rectangle, 0},
        {num("height", "Height", 0, 0.8, 0.25), num("squash", "Squash", 0, 0.5, 0.15), num("travel", "Drift", 0, 0.6, 0.3),
         num("span", "Across in", 1, 32, 8, 1, " beats"), num("spin", "Flip", 0, 360, 0, 0, "° a hop")},
        [](const Pip& q) -> V {
            const double ph = frac(q.abs), up = std::sin(kPi * ph), k = 1 - std::min(1.0, up * 4);
            const double x = q.num("x") + q.num("travel") * std::sin(kPi * q.since / q.num("span"));
            return {q.placed(x, q.num("y") + 0.2 - q.num("height") * up, q.size(), q.num("spin") * ph, 1, 1 + q.num("squash") * k,
                             1 - q.num("squash") * k)};
        });
    add("snake", "Snake", "Move", "Slots chase one another round a figure of eight.", {0.26, 4, Circle, 0},
        {num("w", "Width", 0, 0.6, 0.34), num("h", "Height", 0, 0.6, 0.24), num("period", "Once round in", 1, 32, 4, 1, " bars"),
         num("lag", "Gap between slots", 0, 4, 0.5, 2, " bars")},
        [](const Pip& q) -> V {
            const double u = ((q.since + q.slot * q.num("stagger")) / 4 - q.slot * q.num("lag")) / q.num("period");
            return {q.placed(q.num("x") + q.num("w") * std::sin(2 * kPi * u), q.num("y") + q.num("h") * std::sin(4 * kPi * u), q.size())};
        });
    add("glide", "Shape Glide", "Move", "A shaped window glides to a new place every bar.", {0.3, 6, Diamond, 0},
        {num("every", "Move every", 0.25, 16, 4, 2, " beats"), num("range", "Range", 0, 1, 0.55), num("move", "Glide for", 0.05, 1, 0.5, 2),
         num("turn", "Turn", -180, 180, 0, 0, "° a move")},
        [](const Pip& q) -> V {
            const double pos = landed(q.since / q.num("every"), q.num("move")); // (it arrives on the beat)
            const int k = int(std::floor(pos));
            const double f = pos - k, r = q.num("range");
            auto P = [&](int i) { return QPointF((rnd(q.slot, i * 2) - 0.5) * r, (rnd(q.slot, i * 2 + 1) - 0.5) * r * 0.7); };
            const QPointF a = P(k), b = P(k + 1);
            return {q.placed(q.num("x") + lerp(a.x(), b.x(), f), q.num("y") + lerp(a.y(), b.y(), f), q.size(), (k + f) * q.num("turn"))};
        });

    // ================================ Layout ================================
    add("triptych", "Triptych", "Layout", "Upright strips of the frame, each its own event, sliding in from above and below on beats 1, 2, 3.",
        {1, 5, Rectangle, 1, HasBorder | HasStagger},
        {num("strips", "Strips", 2, 6, 3, 0), num("arrive", "Slide over", 0.1, 4, 1, 2, " beats")},
        [](const Pip& q) -> V {
            if (q.since < 0)
                return {};
            const int n = int(q.num("strips")), i = q.slot % n;
            const double scale = q.H / q.src.height(), sw = q.W / n, a = easeOut(q.arrival(q.num("arrive")));
            Draw d = q.draw(place(q.src, QPointF(sw * (i + 0.5), q.H / 2 + (i % 2 ? 1 : -1) * (1 - a) * q.H * 1.05), scale, 0));
            const double w = sw / scale; // (the middle of the picture, a strip wide)
            d.outline = rect(QRectF(q.src.center().x() - w / 2, q.src.top(), w, q.src.height()));
            return {d};
        });
    add("strips", "Sliding Strips", "Layout", "Level bands of the picture slide in from the sides, one after another.",
        {1, 4, Rectangle, 2, HasBorder | HasStagger},
        {num("bands", "Bands", 2, 8, 2, 0), num("arrive", "Slide over", 0.1, 4, 0.75, 2, " beats"), num("gap", "Gap", 0, 40, 0, 0, " px")},
        [](const Pip& q) -> V {
            if (q.since < 0)
                return {};
            const int n = int(q.num("bands")), i = q.slot % n;
            const double scale = q.fit, a = easeOut(q.arrival(q.num("arrive")));
            Draw d = q.draw(place(q.src, QPointF(q.W / 2 + (i % 2 ? 1 : -1) * (1 - a) * q.W * 1.05, q.H / 2), scale, 0));
            d.outline = band(q, i, n, false, q.num("gap") * q.ctx.scale, scale);
            return {d};
        });
    add("panels", "Panels", "Layout", "Two screens in perspective swinging in from the sides like an open book: slot 1 left, slot 2 right.",
        {0.43, 0, Rectangle, 0, HasBorder | HasStagger | HasSize},
        {num("angle", "Angle", 0, 60, 25, 0, "°"), num("arrive", "Swing over", 0.1, 8, 1.4, 2, " beats"), num("gapMid", "Gap in the middle", 0, 0.3, 0.06)},
        [](const Pip& q) -> V {
            if (q.since < 0)
                return {};
            const bool left = q.slot % 2 == 0;
            const double a = easeOut(q.arrival(q.num("arrive"))), off = (1 - a) * 0.6 * (left ? -1 : 1);
            const double w = q.size(), g = q.num("gapMid") / 2, d = 0.18 * std::tan(q.num("angle") * kPi / 180) / std::tan(25 * kPi / 180);
            const double hs = w * (q.W / q.H) * (q.src.height() / q.src.width()); // (its height, the picture's shape kept)
            const double hOut = hs * (1 + d), hIn = hs * (1 - d);                  // (the outer edge nearer, taller)
            const double inner = 0.5 + (left ? -g : g), outer = left ? inner - w : inner + w;
            auto P = [&](double x, double y) { return QPointF((x + off) * q.W, y * q.H); };
            QPolygonF to = left ? QPolygonF{P(outer, 0.5 - hOut / 2), P(inner, 0.5 - hIn / 2), P(inner, 0.5 + hIn / 2), P(outer, 0.5 + hOut / 2)}
                                : QPolygonF{P(inner, 0.5 - hIn / 2), P(outer, 0.5 - hOut / 2), P(outer, 0.5 + hOut / 2), P(inner, 0.5 + hIn / 2)};
            Draw dr = q.draw(quad(q.src, to));
            dr.outline = rect(q.src);
            return {dr};
        });
    add("filmstrip", "Filmstrip", "Layout", "Frames scroll right to left along a row, one per slot.", {0.27, 6, Rectangle, 2},
        {num("cross", "Across in", 0.5, 32, 8, 1, " beats"), flag("loop", "Again and again", false), flag("leftToRight", "Left to right", false)},
        [](const Pip& q) -> V {
            double u = q.since / q.num("cross");
            if (q.on("loop"))
                u = frac(u);
            if (u < 0 || u > 1)
                return {};
            const double reach = 0.5 + q.size() / 2 + 0.03;
            return {q.placed(q.on("leftToRight") ? lerp(-reach, reach, u) : lerp(reach, -reach, u), q.num("y") + 0.31, q.size())};
        });
    add("wall", "Wall", "Layout", "A grid of tiles (2x2 and up), each slot its own tile, popping in one after another.",
        {1, 0, Rectangle, 0.5, HasBorder | HasStagger | HasShape},
        {num("grid", "Grid", 2, 4, 2, 0), num("gap", "Gap", 0, 60, 8, 0, " px"), num("pop", "Pop over", 0.05, 4, 0.5, 2, " beats")},
        [](const Pip& q) -> V {
            if (q.since < 0)
                return {};
            const int g = int(q.num("grid")), cell = q.slot % (g * g), col = cell % g, row = cell / g;
            const double gap = q.num("gap") * q.ctx.scale, cw = (q.W - (g + 1) * gap) / g, ch = (q.H - (g + 1) * gap) / g;
            const double a = backOut(q.arrival(q.num("pop")));
            return {q.draw(place(q.src, QPointF(gap + cw / 2 + col * (cw + gap), gap + ch / 2 + row * (ch + gap)),
                                 std::min(cw / q.src.width(), ch / q.src.height()) * a, 0))};
        });
    add("cascade", "Cascade", "Layout", "A stack builds down the screen, each slot sliding in on the half beat.", {0.34, 6, Rectangle, 0.5},
        {num("count", "In the stack", 2, 8, 4, 0), num("spread", "Spread", 0, 0.5, 0.28), num("arrive", "Slide over", 0.1, 4, 0.5, 2, " beats")},
        [](const Pip& q) -> V {
            if (q.since < 0)
                return {};
            const int n = int(q.num("count"));
            const double f = double(q.slot % n) / std::max(1, n - 1), sp = q.num("spread"), a = backOut(q.arrival(q.num("arrive")));
            return {q.placed(q.num("x") + lerp(-sp, sp, f) - (1 - a) * 1.2, q.num("y") + lerp(-sp * 0.8, sp * 0.8, f), q.size(), (1 - a) * -20)};
        });
    add("swap", "Swap", "Layout", "A 2x2 wall whose tiles change places round the square on every beat.", {0.5, 4, Rectangle, 0, HasBorder | HasShape | HasSize},
        {num("move", "Move for", 0.05, 1, 0.35, 2, " of a beat"), num("every", "Every", 0.25, 8, 1, 2, " beats"), flag("back", "The other way round", false)},
        [](const Pip& q) -> V {
            static const double T[4][2] = {{-0.25, -0.25}, {0.25, -0.25}, {0.25, 0.25}, {-0.25, 0.25}};
            const double pos = landed(q.abs / q.num("every"), q.num("move")); // (the tiles land on the beat)
            const int k = int(std::floor(pos)), dir = q.on("back") ? -1 : 1;
            auto idx = [&](int i) { return ((q.slot + dir * i) % 4 + 4) % 4; };
            const double f = pos - k;
            const int a = idx(k), b = idx(k + 1);
            return {q.placed(lerp(T[a][0], T[b][0], f), lerp(T[a][1], T[b][1], f), q.size() * 0.96)};
        });
    add("mirror", "Mirror", "Layout", "The picture and its mirror image side by side, punching in.", {0.5, 4, Rectangle, 0, HasBorder | HasSize | HasShape},
        {num("punch", "Punch", 0, 0.5, 0.08), num("arrive", "Punch over", 0.05, 4, 0.8, 2, " beats"), flag("vertical", "One above the other", false)},
        [](const Pip& q) -> V {
            const double s = q.size() * (1 + q.num("punch") * (1 - easeOut(q.since / q.num("arrive"))));
            const bool v = q.on("vertical");
            return {q.placed(v ? 0 : -0.25, v ? -0.25 : 0, s), q.placed(v ? 0 : 0.25, v ? 0.25 : 0, s, 0, 1, v ? 1 : -1, v ? -1 : 1)};
        });

    // ================================ Copies ================================
    add("magnifier", "Magnifier", "Copies", "A round lens drifts over the picture showing it bigger.", {1, 5, Circle, 0},
        {num("zoom", "Zoom", 1, 6, 2, 2, "x"), num("lens", "Lens size", 0.05, 1, 0.34), num("drift", "Drift", 0, 0.5, 0.22),
         num("period", "Round in", 0.5, 32, 4, 1, " bars")},
        [](const Pip& q) -> V {
            const QTransform base = place(q.src, q.home(), q.fit * q.size(), 0);
            Draw under = q.draw(base);
            under.border = 0;
            under.outline = rect(q.src);
            const double u = q.since / 4 / q.num("period");
            const QPointF lc = q.at(q.num("x") + q.num("drift") * std::sin(2 * kPi * u), q.num("y") + q.num("drift") * 0.6 * std::sin(4 * kPi * u));
            const QPointF src = base.inverted().map(lc);
            const double k = q.fit * q.size() * q.num("zoom"), r = q.num("lens") * q.H / 2 / k;
            QTransform t;
            t.translate(lc.x(), lc.y());
            t.scale(k, k);
            t.translate(-src.x(), -src.y());
            Draw lens = q.draw(t);
            QRectF box(src.x() - r, src.y() - r, 2 * r, 2 * r);
            lens.outline = outlineFor(q.pick("shape") == Rectangle ? Circle : q.pick("shape"), box);
            return {under, lens};
        });
    add("star_iris", "Star Iris", "Copies", "The picture seen through a star that opens or closes, turning.", {1, 6, Star, 0, HasPos | HasBorder | HasSize},
        {choice("way", "Way", {QStringLiteral("Open"), QStringLiteral("Close")}, 1), num("points", "Points", 3, 12, 5, 0),
         num("inner", "Inner", 0.1, 0.9, 0.45), num("twist", "Turn", -720, 720, 180, 0, "°"), num("length", "Over", 0.25, 32, 4, 2, " beats")},
        [](const Pip& q) -> V {
            double a = easeIn(q.since / q.num("length"));
            if (q.pick("way") == 0)
                a = 1 - easeOut(q.since / q.num("length"));
            const double R = lerp(1.2, 0.01, a) * std::hypot(q.src.width(), q.src.height()) / 2;
            Draw d = q.draw(place(q.src, q.home(), q.fit * q.size(), 0));
            d.outline = star(q.src.center(), R, int(q.num("points")), q.num("inner"), q.num("twist") * a);
            return {d};
        });
    add("tunnel", "Tunnel", "Copies", "The picture inside itself, ring after ring, each turning the other way and pulsing on the beat.",
        {0.85, 4, Rectangle, 0},
        {num("levels", "Rings", 2, 8, 4, 0), num("ratio", "Each ring", 0.3, 0.95, 0.72), num("spin", "Turn", -360, 360, 45, 0, "° a bar"),
         num("pulse", "Pulse", 0, 0.5, 0.08)},
        [](const Pip& q) -> V {
            V out;
            const double pulse = 1 + q.num("pulse") * std::pow(1 - frac(q.abs), 3);
            for (int i = 0; i < int(q.num("levels")); ++i)
                out.push_back(q.placed(q.num("x"), q.num("y"), q.size() * std::pow(q.num("ratio"), i) * pulse, (i % 2 ? -1 : 1) * q.num("spin") * q.since / 4));
            return out;
        });
    add("kaleido", "Kaleido", "Copies", "The picture four ways: as it is, mirrored, upside down and both; punching in on every bar.",
        {0.5, 0, Rectangle, 0, HasBorder | HasSize | HasShape},
        {num("punch", "Punch", 0, 0.5, 0.15), num("every", "Every", 0.25, 16, 4, 2, " beats"), num("spin", "Turn", -360, 360, 0, 0, "° a bar")},
        [](const Pip& q) -> V {
            const double k = easeOut(frac(q.abs / q.num("every")) * q.num("every")), s = q.size() * (1 + q.num("punch") * (1 - k));
            static const double F[4][4] = {{-0.25, -0.25, 1, 1}, {0.25, -0.25, -1, 1}, {-0.25, 0.25, 1, -1}, {0.25, 0.25, -1, -1}};
            V out;
            for (const auto& f : F)
                out.push_back(q.placed(f[0], f[1], s, q.num("spin") * q.since / 4 * f[2] * f[3], 1, f[2], f[3]));
            return out;
        });

    // ================================ Wild ================================
    add("shatter", "Shatter", "Wild", "Breaks into shards that burst out on the beat, spin, and fly back together.", {0.9, 0, Rectangle, 0},
        {num("pieces", "Pieces across", 2, 16, 7, 0), num("force", "Force", 0, 2, 0.6), num("spin", "Spin", 0, 720, 200, 0, "°"),
         num("every", "Every", 0.5, 16, 4, 2, " beats"), num("burst", "Out for", 0.05, 0.95, 0.4, 2), num("jitter", "Jagged", 0, 0.45, 0.32)},
        [](const Pip& q) -> V {
            const double ph = frac(q.since / q.num("every")), b = q.num("burst");
            const double e = ph < b ? easeOut(ph / b) : 1 - easeInOut((ph - b) / (1 - b));
            const QTransform base = place(q.src, q.home(), q.fit * q.size(), 0);
            const int cols = int(q.num("pieces")), rows = std::max(2, int(std::lround(cols * q.src.height() / q.src.width())));
            const double cw = q.src.width() / cols, ch = q.src.height() / rows, j = q.num("jitter");
            auto V2 = [&](int c, int r) { // (inside corners jiggled, shared, so the shards fit together)
                const bool edge = c == 0 || r == 0 || c == cols || r == rows;
                return QPointF(q.src.left() + (c + (edge ? 0 : (rnd(c, r) - 0.5) * 2 * j)) * cw, q.src.top() + (r + (edge ? 0 : (rnd(r + 99, c) - 0.5) * 2 * j)) * ch);
            };
            const QPointF mid = base.map(q.src.center());
            V out;
            for (int r = 0; r < rows; ++r)
                for (int c = 0; c < cols; ++c) {
                    const QPointF a = V2(c, r), b2 = V2(c + 1, r), cc = V2(c + 1, r + 1), d = V2(c, r + 1);
                    const bool diag = rnd(c * 31 + r, 17) > 0.5;
                    const QPolygonF tris[2] = {diag ? QPolygonF{a, b2, cc} : QPolygonF{a, b2, d}, diag ? QPolygonF{a, cc, d} : QPolygonF{b2, cc, d}};
                    for (int t = 0; t < 2; ++t) {
                        const QPointF cen = base.map((tris[t][0] + tris[t][1] + tris[t][2]) / 3);
                        QPointF dir = cen - mid;
                        const double len = std::max(1.0, std::hypot(dir.x(), dir.y()));
                        const int id = (r * cols + c) * 2 + t;
                        dir = dir / len * (0.4 + rnd(id, 3)) * q.num("force") * q.W * 0.5 + QPointF((rnd(id, 4) - 0.5) * q.W * 0.2, (rnd(id, 5) - 0.5) * q.H * 0.2);
                        Draw dr = q.draw(base * about(cen, e * q.num("spin") * (rnd(id, 6) - 0.5) * 2, 1 - 0.35 * e, 1 - 0.35 * e, dir * e));
                        dr.outline = polygon(tris[t]);
                        dr.border = e > 0.01 ? dr.border : 0;
                        out.push_back(dr);
                    }
                }
            return out;
        });
    add("cube", "Cube", "Wild", "The picture on the sides of a turning box: a quarter turn on every beat.", {0.55, 0, Rectangle, 0, HasPos | HasBorder | HasSize | HasStagger},
        {num("every", "Turn every", 0.25, 16, 1, 2, " beats"), num("snap", "Turn for", 0.05, 1, 0.4, 2, " of it"), num("tilt", "Tilt", -45, 45, 16, 0, "°"),
         num("depth", "Perspective", 1, 8, 2.6, 1), flag("upDown", "Roll up instead", false)},
        [](const Pip& q) -> V {
            const double n = std::max(0.0, q.since) / q.num("every");
            const double th = landed(n, q.num("snap")) * kPi / 2; // (a face comes round on the beat)
            const double w = q.src.width() * q.fit * q.size(), h = q.src.height() * q.fit * q.size(), f = q.num("depth") * std::max(w, h);
            const double tilt = q.num("tilt") * kPi / 180;
            const bool roll = q.on("upDown");
            const double d = (roll ? h : w) / 2;
            const QPointF c = q.home();
            struct Face { double z; QPolygonF poly; double nz; };
            std::vector<Face> faces;
            for (int k = 0; k < 4; ++k) {
                const double a = th + k * kPi / 2;
                auto pt = [&](double x, double y) { // (a corner of face k, turned, tilted, seen)
                    double X = x, Y = y, Z = d;
                    if (roll) { const double y2 = Y * std::cos(a) - Z * std::sin(a), z2 = Y * std::sin(a) + Z * std::cos(a); Y = y2; Z = z2; }
                    else { const double x2 = X * std::cos(a) + Z * std::sin(a), z2 = -X * std::sin(a) + Z * std::cos(a); X = x2; Z = z2; }
                    const double y3 = Y * std::cos(tilt) - Z * std::sin(tilt), z3 = Y * std::sin(tilt) + Z * std::cos(tilt);
                    return std::pair{project(X, y3, z3, c, f), z3};
                };
                const auto tl = pt(-w / 2, -h / 2), tr = pt(w / 2, -h / 2), br = pt(w / 2, h / 2), bl = pt(-w / 2, h / 2);
                const double nz = roll ? std::cos(a + tilt) : std::cos(a) * std::cos(tilt); // (facing the camera: > 0)
                faces.push_back({(tl.second + tr.second + br.second + bl.second) / 4, {tl.first, tr.first, br.first, bl.first}, nz});
            }
            std::sort(faces.begin(), faces.end(), [](const Face& a, const Face& b) { return a.z < b.z; });
            V out;
            for (const Face& fc : faces) {
                if (fc.nz <= 0.01)
                    continue;
                Draw dr = q.draw(quad(q.src, fc.poly));
                dr.outline = rect(q.src);
                dr.shade = (1 - fc.nz) * 0.55;
                out.push_back(dr);
            }
            return out;
        });
    add("vortex", "Vortex", "Wild", "Copies spiral into the middle like water down a drain.", {0.5, 3, Rectangle, 0},
        {num("count", "Copies", 2, 24, 10, 0), num("turns", "Turns", -4, 4, 1.5, 2), num("cycle", "Down in", 0.5, 32, 4, 1, " beats"),
         num("radius", "Width", 0.05, 0.8, 0.42)},
        [](const Pip& q) -> V {
            const int n = int(q.num("count"));
            struct C { double u; Draw d; };
            std::vector<C> cs;
            for (int i = 0; i < n; ++i) {
                const double u = frac(q.since / q.num("cycle") + double(i) / n);
                const double ang = 2 * kPi * (q.num("turns") * u + double(i) / n), r = (1 - u) * q.num("radius");
                const double op = std::min(1.0, u / 0.12) * std::min(1.0, (1 - u) / 0.1);
                cs.push_back({u, q.placed(q.num("x") + r * std::cos(ang) * q.H / q.W, q.num("y") + r * std::sin(ang), q.size() * std::pow(1 - u, 1.3) + 0.01,
                                          ang * 180 / kPi + 90, op)});
            }
            std::sort(cs.begin(), cs.end(), [](const C& a, const C& b) { return a.u > b.u; });
            V out;
            for (C& c : cs)
                out.push_back(c.d);
            return out;
        });
    add("infinite_zoom", "Infinite Zoom", "Wild", "The picture inside itself again and again, zooming in for ever.", {1, 4, Rectangle, 0},
        {num("ratio", "Inner size", 0.2, 0.85, 0.5), num("levels", "Levels", 2, 10, 6, 0), num("beats", "A level every", 0.25, 32, 4, 2, " beats"),
         num("twist", "Turn", -90, 90, 0, 0, "° a level")},
        [](const Pip& q) -> V {
            const double z = frac(std::max(0.0, q.since) / q.num("beats")), r = q.num("ratio");
            V out;
            for (int k = 0; k < int(q.num("levels")); ++k) {
                const double lv = k - z;
                out.push_back(q.placed(q.num("x"), q.num("y"), q.size() * std::pow(r, lv), q.num("twist") * lv, 1));
            }
            out.front().border = 0;
            return out;
        });
    add("slot_machine", "Slot Machine", "Wild", "Upright reels of the picture spin and land one after another with a clunk.", {1, 3, Rectangle, 0, HasBorder | HasSize | HasPos},
        {num("reels", "Reels", 2, 6, 3, 0), num("spinFor", "Spin for", 0.25, 16, 2, 2, " beats"), num("land", "Then one every", 0, 4, 1, 2, " beats"),
         num("speed", "Speed", 0.5, 12, 3, 1, " frames a beat"), num("cycle", "Again every", 0, 64, 8, 1, " beats")},
        [](const Pip& q) -> V {
            double t = std::max(0.0, q.since);
            if (q.num("cycle") > 0)
                t = std::fmod(t, q.num("cycle"));
            const int n = int(q.num("reels"));
            const double scale = q.fit * q.size(), hgt = q.src.height() * scale;
            const QPointF c = q.home();
            V out;
            for (int i = 0; i < n; ++i) {
                const double stop = q.num("spinFor") + i * q.num("land"), D = std::ceil(q.num("speed") * stop);
                const double pos = D * backOut(t / stop), off = frac(pos) * hgt;
                for (int k = 0; k < 2; ++k) {
                    Draw d = q.draw(place(q.src, QPointF(c.x(), c.y() + off - k * hgt), scale, 0));
                    d.outline = band(q, i, n, true, 0, scale);
                    out.push_back(d);
                }
            }
            return out;
        });
    add("tile_storm", "Tile Storm", "Wild", "The picture comes in as a grid of tiles flipping over one by one, then storms off and back.",
        {0.9, 0, Rectangle, 0},
        {num("grid", "Tiles across", 2, 16, 6, 0), num("spread", "Arrive over", 0, 16, 2, 2, " beats"), num("flip", "Flip for", 0.05, 4, 0.5, 2, " beats"),
         num("again", "Again every", 0, 64, 0, 1, " beats"), num("gap", "Gap", 0, 30, 3, 0, " px")},
        [](const Pip& q) -> V {
            double t = q.since;
            int round = 0;
            if (q.num("again") > 0 && t >= 0) {
                round = int(t / q.num("again"));
                t = std::fmod(t, q.num("again"));
            }
            const int cols = int(q.num("grid")), rows = std::max(1, int(std::lround(cols * q.src.height() / q.src.width())));
            const double scale = q.fit * q.size(), cw = q.src.width() / cols, ch = q.src.height() / rows, gap = q.num("gap") * q.ctx.scale / scale;
            const QTransform base = place(q.src, q.home(), scale, 0);
            V out;
            for (int r = 0; r < rows; ++r)
                for (int c = 0; c < cols; ++c) {
                    // (each lands on a beat: some on the first, the rest on the beats over Arrive over)
                    const double delay = std::floor(rnd(c + round * 131, r) * q.num("spread"));
                    const double f = easeOut(q.arrival(q.num("flip"), delay + round * q.num("again")));
                    if (f <= 0)
                        continue;
                    const QRectF cell(q.src.left() + c * cw + gap / 2, q.src.top() + r * ch + gap / 2, cw - gap, ch - gap);
                    const QPointF cen = base.map(cell.center());
                    Draw d = q.draw(base * about(cen, (1 - f) * (rnd(c, r + 7) - 0.5) * 120, std::sin(f * kPi / 2), 0.6 + 0.4 * f));
                    d.outline = rect(cell);
                    d.shade = (1 - f) * 0.6;
                    out.push_back(d);
                }
            return out;
        });
    add("card_flip", "Card Flip", "Wild", "Flips over like a card every few beats, its back the mirror image.", {0.6, 6, Rectangle, 0},
        {num("every", "Flip every", 0.25, 16, 2, 2, " beats"), num("flipFor", "Flip for", 0.05, 1, 0.5, 2, " of it"),
         choice("axis", "Turn about", {QStringLiteral("Upright"), QStringLiteral("Level")}), num("depth", "Perspective", 1, 8, 2.5, 1)},
        [](const Pip& q) -> V {
            const double n = std::max(0.0, q.since) / q.num("every");
            const double ph = landed(n, q.num("flipFor")) * kPi; // (it lands face up on the beat)
            const double w = q.src.width() * q.fit * q.size(), h = q.src.height() * q.fit * q.size(), f = q.num("depth") * std::max(w, h);
            const bool level = q.pick("axis") == 1;
            const double co = std::cos(ph), si = std::sin(ph);
            const QPointF c = q.home();
            auto pt = [&](double x, double y) {
                return level ? project(x, y * co, y * si, c, f) : project(x * co, y, -x * si, c, f);
            };
            Draw d = q.draw(quad(q.src, QPolygonF{pt(-w / 2, -h / 2), pt(w / 2, -h / 2), pt(w / 2, h / 2), pt(-w / 2, h / 2)}));
            d.shade = (1 - std::abs(co)) * 0.4 + (co < 0 ? 0.15 : 0);
            return {d};
        });
    add("wrecking_ball", "Wrecking Ball", "Wild", "Hangs on a rope from the top and swings in, kicked again every bar.", {0.36, 6, Rectangle, 0},
        {num("rope", "Rope", 0.05, 1, 0.3), num("swing", "Swing", 0, 80, 38, 0, "°"), num("damping", "Slows", 0, 3, 0.6, 2),
         num("kick", "Kicked every", 0.5, 32, 4, 1, " beats"), num("rate", "Swings", 0.25, 4, 1, 2, " a beat"), color("ropeColor", "Rope colour", 0xdddddd)},
        [](const Pip& q) -> V {
            if (q.since < 0)
                return {};
            const double tk = std::fmod(q.since, q.num("kick"));
            const double th = q.num("swing") * kPi / 180 * std::exp(-q.num("damping") * tk) * std::sin(kPi * q.num("rate") * tk); // (through the middle on the beat)
            const QPointF pivot = q.at(q.num("x"), -0.5);
            const double h = q.src.height() * q.fit * q.size(), L = q.num("rope") * q.H;
            const QPointF dir(std::sin(th), std::cos(th));
            const QPointF end = pivot + dir * L, mid = pivot + dir * (L + h / 2);
            V out;
            Draw rope;
            rope.src = q.src;
            const QPointF side(dir.y() * 2 * q.ctx.scale, -dir.x() * 2 * q.ctx.scale); // (the rope: in frame pixels)
            rope.outline = polygon(QPolygonF{pivot - side, pivot + side, end + side, end - side});
            rope.solid = q.p.color(QStringLiteral("ropeColor"));
            rope.opacity = q.num("opacity");
            out.push_back(rope);
            out.push_back(q.draw(place(q.src, mid, q.fit * q.size(), -th * 180 / kPi)));
            return out;
        });
    add("accordion", "Accordion", "Wild", "Folds up into upright pleats and opens out again in time.", {0.8, 0, Rectangle, 0, HasPos | HasSize | HasStagger},
        {num("pleats", "Pleats", 2, 16, 6, 0), num("every", "Fold and open every", 0.5, 32, 2, 2, " beats"), num("fold", "Fold", 0, 85, 70, 0, "°"),
         num("depth", "Perspective", 1, 8, 2.5, 1), num("shade", "Shade", 0, 1, 0.45)},
        [](const Pip& q) -> V {
            const int n = int(q.num("pleats"));
            const double k = (1 - std::cos(2 * kPi * std::max(0.0, q.since) / q.num("every"))) / 2;
            const double al = q.num("fold") * kPi / 180 * easeInOut(k);
            const double w = q.src.width() * q.fit * q.size(), h = q.src.height() * q.fit * q.size(), pw = w / n, f = q.num("depth") * std::max(w, h);
            const double total = n * pw * std::cos(al);
            const QPointF c = q.home();
            V out;
            for (int i = 0; i < n; ++i) {
                const double x0 = -total / 2 + i * pw * std::cos(al), x1 = x0 + pw * std::cos(al);
                const double z0 = i % 2 ? pw * std::sin(al) : 0, z1 = i % 2 ? 0 : pw * std::sin(al);
                const QPolygonF to{project(x0, -h / 2, z0, c, f), project(x1, -h / 2, z1, c, f), project(x1, h / 2, z1, c, f), project(x0, h / 2, z0, c, f)};
                const QRectF part(q.src.left() + i * q.src.width() / n, q.src.top(), q.src.width() / n, q.src.height());
                Draw d = q.draw(quad(part, to));
                d.src = part;
                d.outline = rect(part);
                d.shade = (i % 2 ? 1 : 0.25) * q.num("shade") * std::sin(al);
                out.push_back(d);
            }
            return out;
        });
    add("echo_trail", "Echo Trail", "Wild", "Loops through the frame with a trail of fading echoes, each a little behind.", {0.34, 4, Rounded, 0},
        {num("echoes", "Echoes", 1, 16, 6, 0), num("lag", "Each behind by", 0.02, 2, 0.2, 2, " beats"), num("w", "Width", 0, 0.6, 0.3),
         num("h", "Height", 0, 0.6, 0.22), num("period", "Round in", 0.5, 32, 2, 1, " bars"), num("fade", "Fade", 0, 1, 0.75), num("shrink", "Shrink", 0, 1, 0.3)},
        [](const Pip& q) -> V {
            const int n = int(q.num("echoes"));
            V out;
            for (int k = n; k >= 0; --k) {
                const double t = q.since - k * q.num("lag"), u = t / 4 / q.num("period"), g = double(k) / std::max(1, n);
                const double x = q.num("x") + q.num("w") * std::sin(2 * kPi * u), y = q.num("y") + q.num("h") * std::sin(4 * kPi * u + kPi / 4);
                Draw d = q.placed(x, y, q.size() * (1 - q.num("shrink") * g), std::sin(2 * kPi * u) * 12, 1 - q.num("fade") * g);
                if (k)
                    d.border *= 0.5;
                out.push_back(d);
            }
            return out;
        });
}
