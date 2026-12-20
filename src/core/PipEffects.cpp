// PiP effects (Editor > Effects > PiP): picture-in-picture moves timed in beats from the project's tempo map. Each one
// draws its event's picture somewhere in the frame: placed, turned, cut to a shape, in perspective, or in pieces. Events
// that show one PiP together (a triptych's three strips, a 2x2 wall's tiles) each take a different Slot.
#include "core/PipEffects.h"

#include "core/EffectHelpers.h"
#include "core/ImageOps.h"
#include "core/Retro3D.h"
#include "core/TempoMap.h"

#include <QJsonArray>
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
        path.setFillRule(Qt::WindingFill); // (the union: odd-even would cut the overlaps out and outline them)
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
    bpm.tooltip = QStringLiteral("The beats follow the project's tempo map (Options > Grid > Tempo Map); with none, this tempo");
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

// The width and height of the picture at Size (frame pixels).
QSizeF sized(const Pip& q) { return {q.src.width() * q.fit * q.size(), q.src.height() * q.fit * q.size()}; }

// The second set (25 more moves).
void addMorePipEffects(const Reg& add)
{
    using V = std::vector<Draw>;
    const QStringList sides = {QStringLiteral("Left"), QStringLiteral("Right"), QStringLiteral("Top"), QStringLiteral("Bottom"),
                               QStringLiteral("Alternate by slot")};

    // ================================ Arrive ================================
    add("slide_in", "Slide In", "Arrive", "Slides in from a side and lands on the beat with a little overshoot.", {0.45, 6, Rectangle, 1},
        {choice("from", "From", sides, 4), num("arrive", "Slide over", 0.1, 8, 1, 2, " beats"), num("tilt", "Tilt", -30, 30, 8, 0, "°")},
        [](const Pip& q) -> V {
            if (q.since < 0)
                return {};
            const double a = backOut(q.arrival(q.num("arrive"))), s = q.size();
            int from = q.pick("from");
            if (from == 4)
                from = q.slot % 2;
            static const double D[4][2] = {{-1, 0}, {1, 0}, {0, -1}, {0, 1}};
            const double reach = 0.5 + s * 0.6 + 0.05;
            return {q.placed(q.num("x") + D[from][0] * reach * (1 - a), q.num("y") + D[from][1] * reach * (1 - a), s,
                             q.num("tilt") * (1 - a) * (from % 2 ? -1 : 1))};
        });
    add("drop_bounce", "Drop & Bounce", "Arrive", "Falls in from above, hits its place on the beat and bounces to rest.", {0.4, 6, Rectangle, 1},
        {num("fall", "Fall for", 0.1, 8, 1, 2, " beats"), num("bounce", "Bounce", 0, 0.5, 0.12), num("squash", "Squash", 0, 0.5, 0.18)},
        [](const Pip& q) -> V {
            if (q.since < 0)
                return {};
            const double len = std::max(q.num("fall"), 1e-3), land = std::round(q.abs - q.since + len), t = q.abs - land; // (beats since it landed)
            const double s = q.size(), y0 = q.num("y");
            if (t < 0)
                return {q.placed(q.num("x"), lerp(-0.5 - s, y0, easeIn(clamp01((t + len) / len))), s)};
            const double hop = q.num("bounce") * std::exp(-3 * t) * std::abs(std::sin(2 * kPi * t));
            const double sq = q.num("squash") * std::exp(-6 * t) * std::cos(4 * kPi * t);
            return {q.placed(q.num("x"), y0 - hop, s, 0, 1, 1 + sq, 1 - sq)};
        });
    add("door", "Door Swing", "Arrive", "Swings shut onto the frame on a hinge, in perspective, flat on the beat.",
        {0.5, 4, Rectangle, 1, HasPos | HasBorder | HasSize | HasStagger},
        {num("arrive", "Swing over", 0.1, 8, 1.5, 2, " beats"),
         choice("hinge", "Hinge", {QStringLiteral("Left"), QStringLiteral("Right"), QStringLiteral("Alternate by slot")}, 2),
         num("depth", "Perspective", 1, 8, 2.5, 1)},
        [](const Pip& q) -> V {
            if (q.since < 0)
                return {};
            const double a = easeOut(q.arrival(q.num("arrive"))), th = (1 - a) * kPi / 2 * 0.98;
            int hinge = q.pick("hinge");
            if (hinge == 2)
                hinge = q.slot % 2;
            const QSizeF sz = sized(q);
            const double w = sz.width(), h = sz.height(), f = q.num("depth") * std::max(w, h), sg = hinge ? -1 : 1;
            const QPointF c = q.home();
            auto pt = [&](double x, double y) { return project(-sg * w / 2 + sg * x * std::cos(th), y, x * std::sin(th), c, f); }; // (x: from the hinge)
            const QPolygonF to = hinge ? QPolygonF{pt(w, -h / 2), pt(0, -h / 2), pt(0, h / 2), pt(w, h / 2)}
                                       : QPolygonF{pt(0, -h / 2), pt(w, -h / 2), pt(w, h / 2), pt(0, h / 2)};
            Draw d = q.draw(quad(q.src, to));
            d.outline = rect(q.src);
            d.shade = (1 - std::cos(th)) * 0.4;
            return {d};
        });
    add("unfold", "Unfold", "Arrive", "Opens out of a line: first across, then up and down, open on the beat.", {0.5, 4, Rectangle, 1},
        {num("arrive", "Open over", 0.1, 8, 1, 2, " beats"), flag("upright", "Up and down first", false)},
        [](const Pip& q) -> V {
            if (q.since < 0)
                return {};
            const double a = q.arrival(q.num("arrive"));
            const double one = std::max(0.02, easeOut(a * 2)), two = std::max(0.02, easeOut(a * 2 - 1));
            const bool up = q.on("upright");
            return {q.placed(q.num("x"), q.num("y"), q.size(), 0, 1, up ? two : one, up ? one : two)};
        });
    add("spiral_in", "Spiral In", "Arrive", "Spirals in from outside the frame to its place, growing as it comes.", {0.4, 6, Rectangle, 1},
        {num("turns", "Turns", -4, 4, 1.25, 2), num("arrive", "Spiral over", 0.1, 16, 2, 2, " beats"), num("spin", "Turn with it", 0, 1, 1, 2)},
        [](const Pip& q) -> V {
            if (q.since < 0)
                return {};
            const double a = easeOut(q.arrival(q.num("arrive"))), ang = (1 - a) * q.num("turns") * 2 * kPi + q.slot * kPi / 2, r = (1 - a) * 0.9;
            return {q.placed(q.num("x") + r * std::cos(ang), q.num("y") + r * std::sin(ang) * 0.7, q.size() * lerp(0.3, 1, a),
                             q.num("spin") * (1 - a) * q.num("turns") * 360)};
        });

    // ================================ Move ================================
    add("metronome", "Metronome", "Move", "Rocks from side to side about its bottom edge, ticking over on every beat.", {0.4, 6, Rectangle, 0},
        {num("angle", "Rock", 0, 60, 14, 0, "°"), num("every", "Tick every", 0.25, 8, 1, 2, " beats"), num("move", "Rock for", 0.05, 1, 0.4, 2, " of it")},
        [](const Pip& q) -> V {
            const double pos = landed(q.abs / q.num("every"), q.num("move"));
            const int k = int(std::floor(pos));
            auto side = [&](int i) { return ((i & 1) ? 1.0 : -1.0) * q.num("angle"); };
            const double rot = lerp(side(k), side(k + 1), pos - k), rr = rot * kPi / 180, h = sized(q).height();
            const QPointF pivot = q.home() + QPointF(0, h / 2);
            return {q.draw(place(q.src, pivot + QPointF(std::sin(rr) * h / 2, -std::cos(rr) * h / 2), q.fit * q.size(), rot))};
        });
    add("heartbeat", "Heartbeat", "Move", "Thumps on every beat: a big beat and a small one just after, like a heart.", {0.45, 6, Heart, 0},
        {num("thump", "Thump", 0, 0.6, 0.18), num("second", "Second beat", 0, 1, 0.6), num("every", "Every", 0.25, 8, 1, 2, " beats")},
        [](const Pip& q) -> V {
            const double ph = frac(q.abs / q.num("every")) * q.num("every");
            auto pulse = [](double t) { return t < 0 ? 0.0 : std::exp(-t * 9); };
            return {q.placed(q.num("x"), q.num("y"), q.size() * (1 + q.num("thump") * (pulse(ph) + q.num("second") * pulse(ph - 0.25))))};
        });
    add("zigzag", "Zigzag", "Move", "Jumps from side to side on every beat, working its way down the frame.", {0.3, 6, Rectangle, 0},
        {num("width", "Width", 0, 0.5, 0.28), num("rows", "Rows", 2, 8, 4, 0), num("every", "Every", 0.25, 8, 1, 2, " beats"),
         num("move", "Jump for", 0.05, 1, 0.35, 2, " of it")},
        [](const Pip& q) -> V {
            const double pos = landed(q.since / q.num("every"), q.num("move"));
            const int k = int(std::floor(pos)), rows = int(q.num("rows"));
            const double f = pos - k;
            auto P = [&](int i) {
                const int r = ((i % rows) + rows) % rows;
                return QPointF(((i & 1) ? 1 : -1) * q.num("width"), -0.3 + 0.6 * r / std::max(1, rows - 1));
            };
            const QPointF a = P(k), b = P(k + 1);
            return {q.placed(q.num("x") + lerp(a.x(), b.x(), f), q.num("y") + lerp(a.y(), b.y(), f) - std::sin(kPi * f) * 0.06, q.size(),
                             (b.x() > a.x() ? 1 : -1) * std::sin(kPi * f) * 12)};
        });
    add("ping_pong", "Ping-Pong", "Move", "Bounces round the frame off its edges, hitting an edge on the beat.",
        {0.3, 6, Rectangle, 0, HasShape | HasBorder | HasSize | HasStagger},
        {num("cross", "Across in", 1, 32, 3, 0, " beats"), num("down", "Down in", 1, 32, 2, 0, " beats"), num("squash", "Squash", 0, 0.4, 0.15)},
        [](const Pip& q) -> V {
            auto tri = [](double u) { const double m = frac(u / 2) * 2; return m < 1 ? m : 2 - m; };
            auto nearEdge = [](double u, double beats) { return std::exp(-std::min(frac(u), 1 - frac(u)) * beats * 10); };
            const QSizeF sz = sized(q);
            const double hw = std::min(0.5, sz.width() / q.W / 2), hh = std::min(0.5, sz.height() / q.H / 2);
            const double u = (q.since + q.slot) / q.num("cross"), v = (q.since + 2 * q.slot) / q.num("down");
            const double kx = q.num("squash") * nearEdge(u, q.num("cross")), ky = q.num("squash") * nearEdge(v, q.num("down"));
            return {q.placed(lerp(-0.5 + hw, 0.5 - hw, tri(u)), lerp(-0.5 + hh, 0.5 - hh, tri(v)), q.size(), 0, 1, 1 - kx + ky, 1 - ky + kx)};
        });
    add("jelly", "Jelly", "Move", "Wobbles like jelly on every beat: squashed on the hit, springing back.", {0.45, 6, Rounded, 0},
        {num("wobble", "Wobble", 0, 0.6, 0.22), num("every", "Every", 0.25, 8, 1, 2, " beats"), num("springs", "Springs", 0.5, 6, 2.5, 1)},
        [](const Pip& q) -> V {
            const double t = frac(q.abs / q.num("every")) * q.num("every");
            const double k = q.num("wobble") * std::exp(-t * 4) * std::cos(2 * kPi * q.num("springs") * t);
            return {q.placed(q.num("x"), q.num("y"), q.size(), 0, 1, 1 + k, 1 - k)};
        });
    add("conveyor", "Conveyor", "Move", "Slots march round the edge of the frame, a step on every beat.", {0.22, 4, Rectangle, 0},
        {num("count", "Slots round it", 2, 16, 8, 0), num("every", "Step every", 0.25, 8, 1, 2, " beats"),
         num("move", "Step for", 0.05, 1, 0.4, 2, " of it"), num("inset", "Inset", 0, 0.4, 0.16)},
        [](const Pip& q) -> V {
            const int n = int(q.num("count"));
            const double pos = landed(q.abs / q.num("every"), q.num("move")), u = frac((q.slot + pos) / n);
            const double a = (0.5 - q.num("inset")) * q.W, b = std::max(0.05 * q.H, 0.5 * q.H - q.num("inset") * q.W);
            double d = u * (4 * a + 4 * b);
            QPointF pt;
            if (d < 2 * a)
                pt = {-a + d, -b};
            else if ((d -= 2 * a) < 2 * b)
                pt = {a, -b + d};
            else if ((d -= 2 * b) < 2 * a)
                pt = {a - d, b};
            else
                pt = {-a, b - (d - 2 * a)};
            return {q.draw(place(q.src, q.home() + pt, q.fit * q.size(), 0))};
        });

    // ================================ Layout ================================
    add("diagonal_split", "Diagonal Split", "Layout",
        "Two pictures share the frame, split by a slanted line that swings over every bar: slot 1 on the left, slot 2 on the right.",
        {1, 6, Rectangle, 0, HasBorder},
        {num("angle", "Slant", 0, 60, 20, 0, "°"), num("every", "Swing every", 0.25, 16, 4, 2, " beats"),
         num("move", "Swing for", 0.05, 1, 0.3, 2, " of it"), num("gap", "Gap", 0, 60, 8, 0, " px")},
        [](const Pip& q) -> V {
            const double pos = landed(q.abs / q.num("every"), q.num("move"));
            const int k = int(std::floor(pos));
            const double sk = lerp((k & 1) ? 1 : -1, (k & 1) ? -1 : 1, pos - k) * std::tan(q.num("angle") * kPi / 180) * q.H / 2;
            const bool right = q.slot & 1;
            const double g = q.num("gap") * q.ctx.scale / 2 * (right ? 1 : -1);
            const QPointF top(q.W / 2 + sk + g, -2), bot(q.W / 2 - sk + g, q.H + 2);
            const QPolygonF frame = right ? QPolygonF{top, {q.W + 2, -2}, {q.W + 2, q.H + 2}, bot} : QPolygonF{{-2, -2}, top, bot, {-2, q.H + 2}};
            const QTransform T = place(q.src, q.at(0, 0), std::max(q.W / q.src.width(), q.H / q.src.height()), 0);
            Draw d = q.draw(T);
            d.outline = polygon(T.inverted().map(frame));
            return {d};
        });
    add("spotlight", "Spotlight Grid", "Layout", "A grid of tiles, one per slot; on every beat the light moves on and that tile pops forward.",
        {1, 0, Rectangle, 0, HasBorder | HasShape},
        {num("grid", "Grid", 2, 4, 3, 0), num("count", "Tiles in use", 1, 16, 9, 0), num("gap", "Gap", 0, 60, 10, 0, " px"),
         num("every", "Move every", 0.25, 8, 1, 2, " beats"), num("dim", "Dim the rest", 0, 1, 0.6), num("pop", "Pop", 0, 0.5, 0.12)},
        [](const Pip& q) -> V {
            if (q.since < 0)
                return {};
            const int g = int(q.num("grid")), cells = g * g, used = std::clamp(int(q.num("count")), 1, cells), cell = q.slot % cells;
            const double gap = q.num("gap") * q.ctx.scale, cw = (q.W - (g + 1) * gap) / g, ch = (q.H - (g + 1) * gap) / g, every = q.num("every");
            const int beat = int(std::floor(q.abs / every)), lit = ((beat % used) + used) % used;
            const double t = frac(q.abs / every) * every;
            const bool on = lit == cell;
            const double s = std::min(cw / q.src.width(), ch / q.src.height()) * (on ? 1 + q.num("pop") * (0.4 + 0.6 * std::exp(-t * 4)) : 1);
            Draw d = q.draw(place(q.src, QPointF(gap + cw / 2 + (cell % g) * (cw + gap), gap + ch / 2 + (cell / g) * (ch + gap)), s, 0));
            d.shade = on ? 0 : q.num("dim");
            return {d};
        });
    add("carousel", "Carousel", "Layout", "Slots ride a turning ring, the front one biggest, a step round on every beat.", {0.38, 4, Rectangle, 0},
        {num("count", "Slots on the ring", 2, 8, 4, 0), num("rx", "Width", 0, 0.6, 0.34), num("tilt", "Ring tilt", -0.3, 0.3, 0.08),
         num("every", "Step every", 0.25, 8, 1, 2, " beats"), num("move", "Step for", 0.05, 1, 0.45, 2, " of it"), num("back", "Back ones", 0.2, 1, 0.55)},
        [](const Pip& q) -> V {
            const double pos = landed(q.abs / q.num("every"), q.num("move"));
            const double ang = 2 * kPi * (q.slot + pos) / q.num("count"), z = std::cos(ang), depth = (z + 1) / 2; // (1: in front)
            Draw d = q.placed(q.num("x") + q.num("rx") * std::sin(ang), q.num("y") + q.num("tilt") * z, q.size() * lerp(q.num("back"), 1, depth), 0,
                              lerp(0.6, 1, depth));
            d.shade = (1 - depth) * 0.45;
            return {d};
        });
    add("coverflow", "Cover Flow", "Layout", "Slots in a row in perspective, the middle one facing you; the row steps along on every beat.",
        {0.42, 4, Rectangle, 0, HasPos | HasBorder | HasSize | HasStagger},
        {num("count", "In the row", 2, 12, 5, 0), num("angle", "Side angle", 0, 80, 55, 0, "°"), num("spacing", "Spacing", 0.02, 0.4, 0.12),
         num("every", "Step every", 0.25, 8, 1, 2, " beats"), num("move", "Step for", 0.05, 1, 0.4, 2, " of it"), num("depth", "Perspective", 1, 8, 2.5, 1)},
        [](const Pip& q) -> V {
            const int n = int(q.num("count"));
            const double pos = landed(q.abs / q.num("every"), q.num("move"));
            double d = std::fmod(q.slot - pos, double(n)); // (places from the middle, -n/2..n/2)
            if (d < 0)
                d += n;
            if (d >= n / 2.0)
                d -= n;
            const QSizeF sz = sized(q);
            const double w = sz.width(), h = sz.height(), f = q.num("depth") * std::max(w, h), sp = q.num("spacing") * q.W;
            const double side = std::clamp(d, -1.0, 1.0), th = side * q.num("angle") * kPi / 180;
            const double cx = side * (w * 0.5 + sp) + (d - side) * sp;
            const QPointF c = q.home() + QPointF(cx, 0);
            auto pt = [&](double x, double y) { return project(x * std::cos(th), y, -x * std::sin(th) - std::abs(side) * w * 0.3, c, f); };
            Draw dr = q.draw(quad(q.src, QPolygonF{pt(-w / 2, -h / 2), pt(w / 2, -h / 2), pt(w / 2, h / 2), pt(-w / 2, h / 2)}));
            dr.outline = rect(q.src);
            dr.shade = std::abs(side) * 0.35;
            dr.opacity *= std::clamp(n / 2.0 - std::abs(d) + 0.5, 0.0, 1.0);
            return {dr};
        });
    add("deck", "Deck Shuffle", "Layout", "A pile of copies: on every beat the top one slides out and tucks in at the back.", {0.5, 6, Rectangle, 0},
        {num("count", "Cards", 2, 12, 4, 0), num("every", "Every", 0.25, 8, 1, 2, " beats"), num("move", "Slide for", 0.05, 1, 0.6, 2, " of it"),
         num("offset", "Pile offset", 0, 0.05, 0.015, 3)},
        [](const Pip& q) -> V {
            const int n = int(q.num("count"));
            const double pos = landed(q.abs / q.num("every"), q.num("move"));
            const int k = int(std::floor(pos));
            const double f = pos - k, o = q.num("offset");
            V out;
            for (int i = n - 1; i >= 1; --i) { // (the pile, back first, each moving up a place)
                const double pl = i - f;
                Draw d = q.placed(q.num("x") + pl * o, q.num("y") + pl * o, q.size(), (rnd(i + k, 9) - 0.5) * 6);
                d.shade = pl * 0.1;
                out.push_back(d);
            }
            const double s = std::sin(kPi * f), back = f * (n - 1) * o; // (the top one: out to the side and in at the back)
            Draw top = q.placed(q.num("x") + s * q.size() * 0.95 * ((k & 1) ? -1 : 1) + back, q.num("y") + back, q.size(),
                                (rnd(k, 9) - 0.5) * 6 + s * 12);
            top.shade = f * (n - 1) * 0.1;
            if (f < 0.5)
                out.push_back(top);
            else
                out.insert(out.begin(), top);
            return out;
        });

    // ================================ Copies ================================
    add("beat_echo", "Beat Echo", "Copies", "On every beat a copy bursts out from behind it and fades, like a ring of sound.", {0.45, 6, Rectangle, 0},
        {num("echoes", "Echoes", 1, 6, 3, 0), num("grow", "Grow", 0, 2, 0.6), num("every", "Every", 0.25, 8, 1, 2, " beats"),
         num("fade", "Fade over", 0.1, 8, 1, 2, " beats")},
        [](const Pip& q) -> V {
            V out;
            const double every = q.num("every"), t = frac(q.abs / every) * every;
            for (int i = int(q.num("echoes")) - 1; i >= 0; --i) {
                const double u = (t + i * every) / q.num("fade");
                if (u < 1)
                    out.push_back(q.placed(q.num("x"), q.num("y"), q.size() * (1 + q.num("grow") * easeOut(u)), 0, (1 - u) * 0.55));
            }
            out.push_back(q.placed(q.num("x"), q.num("y"), q.size()));
            return out;
        });
    add("mirror_wall", "Mirror Wall", "Copies", "The frame tiled with mirrored copies that slide along a tile every bar.", {1, 0, Rectangle, 0, HasBorder | HasShape},
        {num("grid", "Tiles across", 2, 6, 3, 0), num("every", "Slide every", 0.25, 16, 4, 2, " beats"), num("move", "Slide for", 0.05, 1, 0.35, 2, " of it"),
         choice("way", "Slide", {QStringLiteral("Across"), QStringLiteral("Down"), QStringLiteral("Diagonally")}, 2)},
        [](const Pip& q) -> V {
            const int g = int(q.num("grid")), way = q.pick("way");
            const double tw = q.W / g, th = q.H / g, s = std::min(tw / q.src.width(), th / q.src.height());
            const double pos = landed(q.abs / q.num("every"), q.num("move")), shift = frac(pos / 2) * 2; // (the pattern repeats every two tiles)
            const double sx = way != 1 ? shift : 0, sy = way != 0 ? shift : 0;
            V out;
            for (int r = -2; r <= g + 1; ++r)
                for (int c = -2; c <= g + 1; ++c) {
                    const QPointF at((c + 0.5 + sx) * tw, (r + 0.5 + sy) * th);
                    if (at.x() < -tw || at.x() > q.W + tw || at.y() < -th || at.y() > q.H + th)
                        continue;
                    out.push_back(q.draw(place(q.src, at, s, 0, (c & 1) ? -1 : 1, (r & 1) ? -1 : 1)));
                }
            return out;
        });
    add("fan", "Fan", "Copies", "Copies fan out like a hand of cards, opening on the beat and fluttering on every one after.", {0.42, 6, Rectangle, 0},
        {num("count", "Cards", 2, 9, 5, 0), num("spread", "Spread", 0, 180, 70, 0, "°"), num("arrive", "Open over", 0.1, 8, 1, 2, " beats"),
         num("flutter", "Flutter", 0, 20, 5, 0, "°")},
        [](const Pip& q) -> V {
            if (q.since < 0)
                return {};
            const int n = int(q.num("count"));
            const double open = easeOut(q.arrival(q.num("arrive"))), flut = q.num("flutter") * std::exp(-frac(q.abs) * 5), h = sized(q).height();
            const QPointF pivot = q.home() + QPointF(0, h * 0.6);
            V out;
            for (int i = 0; i < n; ++i) {
                const double f = n > 1 ? double(i) / (n - 1) - 0.5 : 0, a = (f * q.num("spread") * open + f * 2 * flut) * kPi / 180;
                out.push_back(q.draw(place(q.src, pivot + QPointF(std::sin(a) * h * 0.6, -std::cos(a) * h * 0.6), q.fit * q.size(), a * 180 / kPi)));
            }
            return out;
        });
    add("clone_row", "Clone Row", "Copies", "Copies pop into a row one beat after another, then all hop on every beat.", {0.22, 4, Rectangle, 0},
        {num("count", "Copies", 2, 8, 4, 0), num("gapX", "Spacing", 0, 0.2, 0.03), num("hop", "Hop", 0, 0.2, 0.04), num("pop", "Pop over", 0.05, 2, 0.4, 2, " beats")},
        [](const Pip& q) -> V {
            if (q.since < 0)
                return {};
            const int n = int(q.num("count"));
            const double w = sized(q).width() / q.W + q.num("gapX"), hop = q.num("hop") * std::sin(kPi * frac(q.abs));
            V out;
            for (int i = 0; i < n; ++i) {
                const double a = backOut(q.arrival(q.num("pop"), i));
                if (a > 0.001)
                    out.push_back(q.placed(q.num("x") + (i - (n - 1) / 2.0) * w, q.num("y") - hop * (i % 2 ? 0.6 : 1), q.size() * a));
            }
            return out;
        });

    // ================================ Wild ================================
    add("page_turn", "Page Turn", "Wild", "The right half turns over like a book's page every few beats, in perspective.",
        {0.7, 0, Rectangle, 0, HasPos | HasSize | HasStagger},
        {num("every", "Turn every", 0.25, 16, 2, 2, " beats"), num("turn", "Turn for", 0.05, 1, 0.6, 2, " of it"), num("depth", "Perspective", 1, 8, 2.5, 1)},
        [](const Pip& q) -> V {
            const double th = frac(landed(std::max(0.0, q.since) / q.num("every"), q.num("turn"))) * kPi; // (0..pi while a page turns)
            const QSizeF sz = sized(q);
            const double w = sz.width(), h = sz.height(), f = q.num("depth") * std::max(w, h);
            const QPointF c = q.home();
            const QRectF L(q.src.left(), q.src.top(), q.src.width() / 2, q.src.height()), R(q.src.center().x(), q.src.top(), q.src.width() / 2, q.src.height());
            auto piece = [&](const QRectF& part, const QPolygonF& to, double shade) {
                Draw d = q.draw(quad(part, to));
                d.src = part;
                d.outline = rect(part);
                d.shade = shade;
                return d;
            };
            V out{piece(L, QPolygonF{c + QPointF(-w / 2, -h / 2), c + QPointF(0, -h / 2), c + QPointF(0, h / 2), c + QPointF(-w / 2, h / 2)}, 0),
                  piece(R, QPolygonF{c + QPointF(0, -h / 2), c + QPointF(w / 2, -h / 2), c + QPointF(w / 2, h / 2), c + QPointF(0, h / 2)}, 0)};
            if (th > 0.001) {
                const double co = std::cos(th), si = std::sin(th);
                auto pt = [&](double x, double y) { return project(x * co, y, x * si, c, f); }; // (x: from the spine)
                out.push_back(co >= 0 ? piece(R, QPolygonF{pt(0, -h / 2), pt(w / 2, -h / 2), pt(w / 2, h / 2), pt(0, h / 2)}, (1 - co) * 0.5)
                                      : piece(L, QPolygonF{pt(w / 2, -h / 2), pt(0, -h / 2), pt(0, h / 2), pt(w / 2, h / 2)}, (1 + co) * 0.5));
            }
            return out;
        });
    add("pinwheel", "Pinwheel", "Wild", "Cut into four triangles from the middle that spin out on the beat and fly back together.",
        {0.7, 4, Rectangle, 0, HasPos | HasSize | HasBorder | HasStagger},
        {num("every", "Every", 0.5, 16, 2, 2, " beats"), num("out", "Out for", 0.05, 0.95, 0.45, 2), num("spin", "Spin", -720, 720, 180, 0, "°"),
         num("push", "Push", 0, 1, 0.25)},
        [](const Pip& q) -> V {
            const double ph = frac(std::max(0.0, q.since) / q.num("every")), b = q.num("out");
            const double e = ph < b ? easeOut(ph / b) : 1 - easeInOut((ph - b) / (1 - b));
            const QTransform base = place(q.src, q.home(), q.fit * q.size(), 0);
            const QPointF m = q.src.center(), mid = base.map(m);
            const QPointF cs[4] = {q.src.topLeft(), q.src.topRight(), q.src.bottomRight(), q.src.bottomLeft()};
            V out;
            for (int i = 0; i < 4; ++i) {
                const QPointF cen = base.map((m + cs[i] + cs[(i + 1) % 4]) / 3);
                Draw d = q.draw(base * about(cen, e * q.num("spin") * (i % 2 ? -1 : 1), 1, 1, (cen - mid) * q.num("push") * 2 * e));
                d.outline = polygon(QPolygonF{m, cs[i], cs[(i + 1) % 4]});
                d.border = e > 0.01 ? d.border : 0;
                out.push_back(d);
            }
            return out;
        });
    add("puzzle", "Sliding Puzzle", "Wild", "Cut into tiles with one missing; on every beat a tile slides into the gap.",
        {0.8, 0, Rectangle, 0, HasPos | HasSize | HasStagger},
        {num("grid", "Tiles across", 2, 6, 3, 0), num("every", "Slide every", 0.25, 8, 1, 2, " beats"), num("move", "Slide for", 0.05, 1, 0.5, 2, " of it"),
         num("gap", "Gap", 0, 30, 4, 0, " px")},
        [](const Pip& q) -> V {
            const int g = int(q.num("grid")), cells = g * g;
            const double pos = landed(std::max(0.0, q.since) / q.num("every"), q.num("move"));
            const int k = std::clamp(int(std::floor(pos)), 0, 4096); // (moves made; the next one is under way by f)
            const double f = pos - std::floor(pos);
            std::vector<int> at(cells); // (the tile at each place)
            for (int i = 0; i < cells; ++i)
                at[i] = i;
            int hole = cells - 1, prev = -1, mover = -1;
            for (int j = 0; j <= k; ++j) { // (each move: a neighbour of the gap, not the one that just moved)
                const int hx = hole % g, hy = hole / g;
                const int cand[4] = {hx > 0 ? hole - 1 : -1, hx < g - 1 ? hole + 1 : -1, hy > 0 ? hole - g : -1, hy < g - 1 ? hole + g : -1};
                int opts[4], no = 0;
                for (int c : cand)
                    if (c >= 0 && c != prev)
                        opts[no++] = c;
                const int pick = opts[int(rnd(j, 77) * no) % no];
                if (j == k) {
                    mover = pick;
                    break;
                }
                std::swap(at[hole], at[pick]);
                prev = hole;
                hole = pick;
            }
            const double scale = q.fit * q.size(), cw = q.src.width() / g, ch = q.src.height() / g, gap = q.num("gap") * q.ctx.scale / scale;
            const QTransform base = place(q.src, q.home(), scale, 0);
            V out;
            for (int pl = 0; pl < cells; ++pl) {
                if (pl == hole)
                    continue;
                const int t = at[pl];
                double dx = (pl % g - t % g) * cw, dy = (pl / g - t / g) * ch; // (from the tile's own place to this one, source pixels)
                if (pl == mover) {
                    dx += (hole % g - pl % g) * cw * f;
                    dy += (hole / g - pl / g) * ch * f;
                }
                Draw d = q.draw(base * QTransform::fromTranslate(dx * scale, dy * scale));
                d.outline = rect(QRectF(q.src.left() + (t % g) * cw + gap / 2, q.src.top() + (t / g) * ch + gap / 2, cw - gap, ch - gap));
                out.push_back(d);
            }
            return out;
        });
    add("tornado", "Tornado", "Wild", "Copies whirl up round a funnel in perspective, widening as they rise.", {0.25, 3, Rectangle, 0},
        {num("count", "Copies", 2, 24, 10, 0), num("turns", "Turns", -2, 2, 0.5, 2, " a bar"), num("rise", "Up in", 0.5, 32, 4, 1, " beats"),
         num("width", "Width", 0.05, 0.6, 0.32)},
        [](const Pip& q) -> V {
            const int n = int(q.num("count"));
            struct C { double z; Draw d; };
            std::vector<C> cs;
            for (int i = 0; i < n; ++i) {
                const double u = frac(q.since / q.num("rise") + double(i) / n); // (0 at the bottom, 1 at the top)
                const double ang = 2 * kPi * (q.num("turns") * q.since / 4 + double(i) / n * 2.3), z = std::cos(ang), depth = (z + 1) / 2;
                const double r = q.num("width") * lerp(0.25, 1, u), op = std::min(1.0, u / 0.1) * std::min(1.0, (1 - u) / 0.1);
                Draw d = q.placed(q.num("x") + r * std::sin(ang), q.num("y") + lerp(0.38, -0.38, u), q.size() * lerp(0.55, 1, depth) * lerp(0.6, 1.1, u),
                                  std::sin(ang) * 15, op);
                d.shade = (1 - depth) * 0.45;
                cs.push_back({z, d});
            }
            std::sort(cs.begin(), cs.end(), [](const C& a, const C& b) { return a.z < b.z; });
            V out;
            for (C& c : cs)
                out.push_back(c.d);
            return out;
        });
    add("slice_shift", "Slice Shift", "Wild", "Level slices jump sideways on the beat and slide back into line.", {0.7, 0, Rectangle, 0, HasPos | HasSize | HasStagger},
        {num("slices", "Slices", 2, 24, 8, 0), num("shift", "Jump", 0, 0.5, 0.12), num("every", "Every", 0.25, 8, 1, 2, " beats"),
         num("back", "Back over", 0.05, 4, 0.6, 2, " beats")},
        [](const Pip& q) -> V {
            const int n = int(q.num("slices"));
            const double every = q.num("every"), t = frac(q.abs / every) * every, k = 1 - easeOut(t / q.num("back"));
            const int beat = int(std::floor(q.abs / every));
            const double hh = q.src.height() / n;
            const QTransform base = place(q.src, q.home(), q.fit * q.size(), 0);
            V out;
            for (int i = 0; i < n; ++i) {
                Draw d = q.draw(base * QTransform::fromTranslate((rnd(i, beat * 7 + 3) - 0.5) * 2 * q.num("shift") * q.W * k, 0));
                d.outline = rect(QRectF(q.src.left(), q.src.top() + i * hh, q.src.width(), hh + 0.5));
                out.push_back(d);
            }
            return out;
        });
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

namespace {

// ---- The 3D PiPs: the picture on cards, boxes and balls drawn by the Retro3D renderer (PS1 or N64 style) ----------
// World units are the frame's height; the camera looks straight on from kNear3d, where a picture at z = 0 is as big as
// a flat PiP's.
constexpr double kFov3d = 40;
const double kNear3d = 0.5 / std::tan(kFov3d / 2 * kPi / 180);
struct Stage {
    double A = 1, w = 1, h = 1;    // the frame's width over its height; the picture's width and height at Size
    double x = 0, y = 0;           // where Position X and Y put its middle
    std::vector<retro3d::Pic> pictures; // "@0": the picture (its part of the frame)
    QJsonArray objects;
    QJsonObject more;              // (other layer settings: fog, ground)
};
using Build3d = std::function<void(const Pip&, Stage&)>;
std::map<QString, Build3d>& builds3d() // (by effect id)
{
    static std::map<QString, Build3d> all;
    return all;
}
// A part (pixels of the picture) of a picture.
retro3d::Pic within(const retro3d::Pic& pic, QRect r) { return {pic.frame, r.translated(pic.rect.topLeft())}; }

// What the 3D PiP shows at one frame: the 3D (none yet: its layer empty), the copy of it the PiP draws (its opacity and
// Leave), and its own picture blurred behind it (or nothing).
void shot3dOf(const Build3d& build, QSize frame, const Params& p, const RenderContext& ctx, retro3d::Shot& out, std::vector<Draw>& whole,
              std::vector<Draw>& back)
{
    const Pip q = makePip(frame, p, ctx);
    if (q.since >= 0) {
        Stage st;
        st.A = q.W / q.H;
        const QSizeF at = sized(q);
        st.w = at.width() / q.H;
        st.h = at.height() / q.H;
        st.x = q.num("x") * st.A;
        st.y = -q.num("y");
        st.pictures = {{0, q.src.toAlignedRect()}};
        build(q, st);
        QJsonObject layer = st.more;
        layer[QStringLiteral("style")] = QLatin1String(retro3d::consoleStyle(q.pick("console")));
        layer[QStringLiteral("objects")] = st.objects;
        if (!layer.contains(QStringLiteral("camera"))) // (a PiP's own camera: an orbit, a walk)
            layer[QStringLiteral("camera")] = QJsonObject{{QStringLiteral("y"), 0}, {QStringLiteral("z"), kNear3d}, {QStringLiteral("fov"), kFov3d}};
        if (!layer.contains(QStringLiteral("light")))
            layer[QStringLiteral("light")] = QJsonObject{{QStringLiteral("x"), 0.25}, {QStringLiteral("y"), -0.35}, {QStringLiteral("z"), -1},
                                                         {QStringLiteral("ambient"), 0.45}};
        out.layer = layer;
        out.lines = q.pick("console") == 2 ? 0 : int(std::lround(q.num("lines"))); // (HD: the frame's own size)
        out.pictures = std::move(st.pictures);
    }
    // Opacity and Leave as the flat PiPs have them, on the whole 3D picture.
    whole.assign(1, Draw());
    whole[0].src = QRectF(0, 0, q.W, q.H);
    whole[0].outline = rect(whole[0].src);
    whole[0].opacity = q.num("opacity");
    leave(q, whole);
    back.clear();
    if (q.pick("behind") == 1 && q.since >= 0) { // (its own picture, blurred and darkened, filling the frame behind it)
        const double s = std::max(q.W / q.src.width(), q.H / q.src.height()) * 1.04;
        back = {q.draw(place(q.src, q.at(0, 0), s, 0))};
        back[0].outline = rect(q.src);
        back[0].border = 0;
        back[0].shade = q.num("behindDim");
        back[0].blur = 0.02 * q.W;
    }
}
using retro3d::card;
using retro3d::empty;
QString S(const char* s) { return QString::fromLatin1(s); }

void add3d(std::vector<EffectDef>& list, const char* id, const char* name, const char* description, const Defaults& d,
           std::vector<ParamDef> own, Build3d build)
{
    ParamDef console = choice("console", "Console", {QStringLiteral("PS1"), QStringLiteral("N64"), QStringLiteral("HD")});
    console.tooltip = QStringLiteral("PS1 or N64: the look of the first 3D consoles. HD: the project's own resolution, smooth textures, full colour");
    own.push_back(console);
    ParamDef lines = num("lines", "Lines", 96, retro3d::kMaxLines, 240, 0);
    lines.tooltip = QStringLiteral("The 3D's resolution: lines over the frame's height (not for HD)");
    own.push_back(lines);
    EffectDef e;
    e.id = QStringLiteral("pip_3d_") + QLatin1String(id);
    e.name = QString::fromUtf8(name);
    e.category = QStringLiteral("PiP/3D");
    e.description = QString::fromUtf8(description);
    e.params = pipParams(d, std::move(own));
    builds3d()[e.id] = build;
    e.apply = [build = std::move(build)](QImage& img, const Params& p, const RenderContext& ctx, std::unique_ptr<EffectState>&) {
        if (img.isNull())
            return;
        retro3d::Shot shot;
        std::vector<Draw> whole, back;
        shot3dOf(build, img.size(), p, ctx, shot, whole, back);
        QImage three(img.size(), QImage::Format_ARGB32_Premultiplied);
        three.fill(Qt::transparent);
        if (!shot.layer.isEmpty())
            retro3d::drawOver(three, shot.layer, shot.lines, retro3d::cut(shot.pictures, &img));
        render(three, whole);
        QImage out(img.size(), QImage::Format_ARGB32_Premultiplied);
        out.fill(Qt::transparent);
        if (!back.empty()) {
            out = img;
            render(out, back);
        }
        QPainter painter(&out);
        painter.drawImage(0, 0, three);
        painter.end();
        img = std::move(out);
    };
    list.push_back(std::move(e));
}

// The picture on a card with the picture on its back too (the right way round from behind), hung from `parent`.
void twoSided(Stage& st, const QString& id, const QString& parent, int picture, double w, double h, const QJsonObject& more = {})
{
    QJsonObject front = card(id, picture, w, h, more), back = card(id + S("_back"), picture, w, h, more);
    front[S("parent")] = parent;
    back[S("parent")] = parent;
    back[S("ry")] = 180;
    st.objects.append(front);
    st.objects.append(back);
}

void addPip3dEffects(std::vector<EffectDef>& list)
{
    const int noShape = HasPos | HasSize | HasStagger;
    const QStringList flips = {QStringLiteral("Upright axis"), QStringLiteral("Level axis")};
    ParamDef snap = num("snap", "Turn over", 0.05, 1, 0.4, 2);
    snap.tooltip = QStringLiteral("How much of the time between turns each turn takes: it lands on the beat");

    add3d(list, "cube", "3D Cube", "The picture on every side of a box that turns a quarter on the beat.", {0.42, 0, Rectangle, 1, noShape},
          {num("every", "Turn every", 0.25, 16, 1, 2, " beats"), snap,
           choice("turn", "Turns", {QStringLiteral("Sideways"), QStringLiteral("Over"), QStringLiteral("Both, in turn")}),
           num("tilt", "Tilt", -45, 45, 15, 0, "°")},
          [](const Pip& q, Stage& st) {
              const double n = std::max(0.0, landed(q.since / q.num("every"), q.num("snap")));
              const int how = q.pick("turn");
              double ry = 0, rx = 0;
              if (how == 0)
                  ry = 90 * n;
              else if (how == 1)
                  rx = -90 * n;
              else { // (even turns sideways, odd ones over)
                  const double whole = std::floor(n), part = n - whole;
                  ry = 90 * (std::floor((whole + 1) / 2) + (int(whole) % 2 == 0 ? part : 0));
                  rx = -90 * (std::floor(whole / 2) + (int(whole) % 2 == 1 ? part : 0));
              }
              st.objects = {empty(S("tilt"), {{S("x"), st.x}, {S("y"), st.y}, {S("rx"), q.num("tilt")}}),
                            QJsonObject{{S("id"), S("box")}, {S("shape"), S("cube")}, {S("parent"), S("tilt")}, {S("texture"), S("@0")},
                                        {S("sx"), st.w}, {S("sy"), st.h}, {S("sz"), how == 0 ? st.w : st.h}, {S("segments"), 2},
                                        {S("ry"), ry}, {S("rx"), rx}}};
          });

    add3d(list, "flip", "3D Flip Card", "A card with the picture on both sides that flips over on the beat.", {0.42, 0, Rectangle, 1, noShape},
          {num("every", "Flip every", 0.25, 16, 2, 2, " beats"), snap, choice("axis", "Flips round", flips)},
          [](const Pip& q, Stage& st) {
              const QString axis = q.pick("axis") ? S("rx") : S("ry");
              st.objects = {empty(S("card"), {{S("x"), st.x}, {S("y"), st.y}, {axis, 180 * std::max(0.0, landed(q.since / q.num("every"), q.num("snap")))}}),
                            card(S("front"), 0, st.w, st.h, {{S("parent"), S("card")}}),
                            empty(S("turned"), {{S("parent"), S("card")}, {axis, 180}}), // (so the back is the right way up)
                            card(S("back"), 0, st.w, st.h, {{S("parent"), S("turned")}})};
          });

    add3d(list, "carousel", "3D Carousel", "Copies of the picture round a turning carousel that moves on one place each beat.",
          {0.3, 0, Rectangle, 1, noShape},
          {num("count", "Copies", 2, 8, 4, 0), num("every", "Move every", 0.25, 16, 1, 2, " beats"), snap,
           num("radius", "Radius", 0.1, 1.5, 0.45, 2), num("tilt", "Tilt", -40, 40, 12, 0, "°")},
          [](const Pip& q, Stage& st) {
              const int n = int(std::lround(q.num("count")));
              const double R = q.num("radius") * st.A * 0.5, step = 360.0 / n;
              st.objects.append(empty(S("ring"), {{S("x"), st.x}, {S("y"), st.y}, {S("z"), -R}, {S("rx"), q.num("tilt")},
                                                  {S("ry"), -step * std::max(0.0, landed(q.since / q.num("every"), q.num("snap")))}}));
              for (int i = 0; i < n; ++i) {
                  const QString slot = S("slot") + QString::number(i);
                  st.objects.append(empty(slot, {{S("parent"), S("ring")}, {S("ry"), i * step}}));
                  twoSided(st, S("copy") + QString::number(i), slot, 0, st.w, st.h, {{S("z"), R}});
              }
          });

    add3d(list, "globe", "3D Globe", "The picture wrapped round a turning ball.", {0.5, 0, Rectangle, 1, noShape},
          {num("turn", "Turn", -720, 720, 90, 0, "° a bar"), num("tilt", "Tilt", -60, 60, 15, 0, "°"), num("sides", "Sides", 6, 16, 16, 0)},
          [](const Pip& q, Stage& st) {
              st.objects = {empty(S("tilt"), {{S("x"), st.x}, {S("y"), st.y}, {S("rz"), q.num("tilt")}}),
                            QJsonObject{{S("id"), S("ball")}, {S("shape"), S("sphere")}, {S("parent"), S("tilt")}, {S("texture"), S("@0")},
                                        {S("segments"), int(std::lround(q.num("sides")))}, {S("scale"), st.h},
                                        {S("sz"), -1}, {S("double_sided"), true}, // (turned inside out so the picture reads the right way)
                                        {S("ry"), 90 + q.num("turn") * q.since / 4}}};
          });

    add3d(list, "tv", "3D TV", "The picture on the screen of an old TV set that hops on the beat and sways.", {0.36, 0, Rectangle, 1, noShape},
          {fx::color("body", "TV colour", 0x8a7f72), num("sway", "Sway", 0, 45, 14, 0, "°"), num("hop", "Hop", 0, 1, 0.35, 2)},
          [](const Pip& q, Stage& st) {
              const double w = st.w, h = st.h, depth = h * 0.9, f = frac(q.since);
              const QString body = q.p.color(QStringLiteral("body")).name();
              st.objects = {empty(S("tv"), {{S("x"), st.x}, {S("y"), st.y + h * 0.15 * q.num("hop") * std::sin(kPi * f)},
                                            {S("ry"), q.num("sway") * std::sin(kPi * q.since / 2)}}),
                            QJsonObject{{S("id"), S("box")}, {S("shape"), S("cube")}, {S("parent"), S("tv")}, {S("color"), body},
                                        {S("y"), -h * 0.06}, {S("sx"), w * 1.22}, {S("sy"), h * 1.36}, {S("sz"), depth}, {S("floor"), true}},
                            // (the box drawn first: on a PS1, sorted by triangle, it would poke through the screen)
                            card(S("screen"), 0, w, h, {{S("parent"), S("tv")}, {S("z"), depth / 2 + h * 0.01}, {S("unlit"), true}})};
              for (int side = -1; side <= 1; side += 2) {
                  st.objects.append(QJsonObject{{S("id"), S("aerial") + QString::number(side)}, {S("shape"), S("cylinder")}, {S("parent"), S("tv")},
                                                {S("segments"), 4}, {S("color"), S("#d8d8d8")}, {S("y"), h * 0.62}, {S("pivot_y"), -0.5},
                                                {S("sx"), h * 0.04}, {S("sy"), h * 0.7}, {S("sz"), h * 0.04}, {S("rz"), -28.0 * side}});
                  st.objects.append(QJsonObject{{S("id"), S("foot") + QString::number(side)}, {S("shape"), S("cube")}, {S("parent"), S("tv")},
                                                {S("color"), S("#3a3a3a")}, {S("x"), side * w * 0.42}, {S("y"), -h * 0.8},
                                                {S("sx"), w * 0.14}, {S("sy"), h * 0.1}, {S("sz"), depth * 0.6}});
              }
          });

    add3d(list, "stand_up", "3D Stand Up", "The picture lies flat, then stands up on its bottom edge, landing on the beat.",
          {0.42, 0, Rectangle, 1, noShape},
          {num("arrive", "Stand up over", 0.1, 8, 1, 2, " beats"), num("angle", "Turned", -60, 60, 15, 0, "°")},
          [](const Pip& q, Stage& st) {
              st.objects = {empty(S("base"), {{S("x"), st.x}, {S("y"), st.y - st.h / 2}, {S("ry"), q.num("angle")}}),
                            card(S("picture"), 0, st.w, st.h, {{S("parent"), S("base")}, {S("pivot_z"), 0.5}, {S("double_sided"), true},
                                                               {S("rx"), 90 * backOut(q.arrival(q.num("arrive")))}})};
          });

    add3d(list, "corridor", "3D Corridor", "The picture on the walls, floor and ceiling of a corridor rushing towards you.",
          {1, 0, Rectangle, 0, HasSize | HasStagger},
          {num("speed", "Speed", -4, 4, 0.5, 2, " panels a beat"), num("panels", "Panels", 3, 8, 6, 0)},
          [](const Pip& q, Stage& st) {
              const int n = int(std::lround(q.num("panels")));
              const double s = q.size(), W = st.A * s, L = W, f = frac(q.since * q.num("speed"));
              for (int k = 0; k < n; ++k) {
                  const double z = kNear3d - (k + 0.5 - f) * L;
                  const QString i = QString::number(k);
                  const QJsonObject lit{{S("unlit"), true}, {S("z"), z}};
                  QJsonObject left = card(S("left") + i, 0, L, s, lit), right = card(S("right") + i, 0, L, s, lit);
                  left[S("x")] = -W / 2;
                  left[S("ry")] = 90;
                  right[S("x")] = W / 2;
                  right[S("ry")] = -90;
                  st.objects.append(left);
                  st.objects.append(right);
                  for (int up = 0; up < 2; ++up)
                      st.objects.append(QJsonObject{{S("id"), (up ? S("ceiling") : S("floor")) + i}, {S("shape"), S("plane")}, {S("texture"), S("@0")},
                                                    {S("unlit"), true}, {S("y"), up ? s / 2 : -s / 2}, {S("rx"), up ? 180 : 0}, {S("z"), z},
                                                    {S("sx"), W}, {S("sz"), L}, {S("segments"), 4}});
              }
              st.more[S("fog")] = QJsonObject{{S("color"), S("#000000")}, {S("near"), L}, {S("far"), L * n}};
          });

    add3d(list, "showroom", "3D Showroom", "The picture standing on a turning checked floor, as if on show.", {0.42, 0, Rectangle, 1, noShape},
          {num("turn", "Turn", -360, 360, 45, 0, "° a bar"), num("tilt", "Look down", 0, 60, 18, 0, "°"), fx::color("floor", "Floor colour", 0x6a6a78)},
          [](const Pip& q, Stage& st) {
              const double ground = st.y - st.h / 2;
              st.objects = {empty(S("stand"), {{S("x"), st.x}, {S("y"), ground}, {S("rx"), q.num("tilt")}, {S("ry"), q.num("turn") * q.since / 4}}),
                            QJsonObject{{S("id"), S("floor")}, {S("shape"), S("plane")}, {S("parent"), S("stand")}, {S("texture"), S("checker")},
                                        {S("checks"), 6}, {S("color2"), q.p.color(QStringLiteral("floor")).name()}, {S("scale"), st.w * 1.5},
                                        {S("floor"), true}, {S("segments"), 6}}};
              twoSided(st, S("picture"), S("stand"), 0, st.w, st.h, {{S("y"), st.h / 2}});
          });

    add3d(list, "tumble", "3D Tumble", "A box with the picture on it rolls in over the ground a quarter turn a beat and stops upright.",
          {0.32, 0, Rectangle, 1, noShape},
          {num("turns", "Rolls", 1, 3, 1, 0, " full turns"), num("every", "Roll every", 0.25, 8, 1, 2, " beats"), snap,
           choice("from", "From", {QStringLiteral("Left"), QStringLiteral("Right"), QStringLiteral("Alternate by slot")})},
          [](const Pip& q, Stage& st) {
              const double s = st.h, rolls = 4 * std::lround(q.num("turns"));
              const int from = q.pick("from");
              const double dir = from == 1 || (from == 2 && q.slot % 2) ? -1 : 1; // (1: moving right)
              const double r = std::clamp(landed(q.since / q.num("every"), q.num("snap")), 0.0, rolls);
              const double whole = std::min(std::floor(r), rolls - 1), part = r - whole;
              const double ground = st.y - s / 2;
              // Over the edge it's rolling on: the middle goes round that edge.
              const double edge = st.x - dir * (rolls - whole) * s + dir * s / 2, a = -dir * kPi / 2 * part;
              const double cx = edge + (-dir * s / 2) * std::cos(a) - (s / 2) * std::sin(a);
              const double cy = ground + (-dir * s / 2) * std::sin(a) + (s / 2) * std::cos(a);
              const QRect pic = st.pictures[0].rect;
              const int side = std::min(pic.width(), pic.height());
              st.pictures.push_back(within(st.pictures[0], QRect((pic.width() - side) / 2, (pic.height() - side) / 2, side, side))); // (a square from the middle)
              st.objects = {QJsonObject{{S("id"), S("box")}, {S("shape"), S("cube")}, {S("texture"), S("@1")}, {S("segments"), 2},
                                        {S("x"), cx}, {S("y"), cy}, {S("scale"), s}, {S("rz"), -dir * 90 * r}, {S("shadow"), true}}};
              st.more[S("ground")] = ground;
          });

    add3d(list, "blinds", "3D Blinds", "The picture cut into upright strips that each spin round, one after another, landing on the beat.",
          {0.5, 0, Rectangle, 1, noShape},
          {num("strips", "Strips", 3, 16, 8, 0), num("every", "Spin every", 0.25, 16, 4, 2, " beats"), num("wave", "Wave over", 0, 8, 1, 2, " beats"), snap},
          [](const Pip& q, Stage& st) {
              const int n = int(std::lround(q.num("strips")));
              const QRect pic = st.pictures[0].rect;
              for (int i = 0; i < n; ++i) {
                  st.pictures.push_back(within(st.pictures[0], QRectF(pic.width() * double(i) / n, 0, pic.width() / double(n), pic.height()).toAlignedRect()));
                  const double t = q.since - q.num("wave") * i / std::max(1, n - 1);
                  const double turns = t < 0 ? 0 : std::max(0.0, landed(t / q.num("every"), q.num("snap")));
                  st.objects.append(card(S("strip") + QString::number(i), i + 1, st.w / n, st.h,
                                         {{S("x"), st.x - st.w / 2 + (i + 0.5) * st.w / n}, {S("y"), st.y}, {S("ry"), 360 * turns},
                                          {S("double_sided"), true}, {S("segments"), 2}}));
              }
          });
}


// ---- The game-style 3D PiPs (PiP/3D Games): the picture in the kinds of scenes the first 3D consoles' games had ----
using KV = std::initializer_list<std::pair<const char*, QJsonValue>>;
QJsonObject M(KV kv) // (settings for an object, written short)
{
    QJsonObject o;
    for (const auto& [k, v] : kv)
        o.insert(QLatin1String(k), v);
    return o;
}
QJsonObject O(const QString& id, const char* shape, KV kv = {})
{
    QJsonObject o = M(kv);
    o[S("id")] = id;
    o[S("shape")] = QLatin1String(shape);
    return o;
}
QString N(const char* s, int i) { return QLatin1String(s) + QString::number(i); }
QString at(int picture) { return S("@") + QString::number(picture); }
double hit(double beats, double sharp = 6) { return std::exp(-frac(beats) * sharp); } // (1 on the beat, dying away)
// A square from the middle of the picture, for round and square things; its number.
int squareOf(Stage& st)
{
    const QRect pic = st.pictures[0].rect;
    const int side = std::min(pic.width(), pic.height());
    st.pictures.push_back(within(st.pictures[0], QRect((pic.width() - side) / 2, (pic.height() - side) / 2, side, side)));
    return int(st.pictures.size()) - 1;
}
// A part of the picture (fractions); its number.
int partOf(Stage& st, double x, double y, double w, double h)
{
    const QRect pic = st.pictures[0].rect;
    st.pictures.push_back(within(st.pictures[0], QRectF(x * pic.width(), y * pic.height(), w * pic.width(), h * pic.height()).toAlignedRect()));
    return int(st.pictures.size()) - 1;
}
// Twinkling sparkles rising round (x, y).
void sparkles(Stage& st, int n, double x, double y, double r, double t, const QString& color, double size)
{
    for (int i = 0; i < n; ++i) {
        const double u = frac(t * 0.5 + rnd(i, 7)), a = 2 * kPi * rnd(i, 8);
        st.objects.append(O(N("spark", i), "sprite",
                            {{"x", x + r * std::cos(a)}, {"y", y + r * 0.6 * std::sin(a) + u * r * 0.6}, {"z", r * 0.3 * std::sin(a * 1.7)},
                             {"scale", size}, {"color", color}, {"opacity", std::sin(kPi * u)}}));
    }
}
QString hue(double degrees, int s = 190, int v = 255) { return QColor::fromHsv(int(std::fmod(std::fmod(degrees, 360) + 360, 360)), s, v).name(); }

void addPip3dGameEffects(std::vector<EffectDef>& list)
{
    const size_t first = list.size();
    const int noShape = HasPos | HasSize | HasStagger, fullFrame = HasSize | HasStagger;
    ParamDef snap = num("snap", "Move over", 0.05, 1, 0.4, 2);
    snap.tooltip = QStringLiteral("How much of the time between moves each move takes: it lands on the beat");

    add3d(list, "arcade", "3D Arcade Cabinet", "The picture on the screen of an arcade cabinet that sways; its joystick and buttons go on the beat.",
          {0.3, 0, Rectangle, 1, noShape}, {fx::color("body", "Cabinet colour", 0x2a3a8c), num("sway", "Sway", 0, 60, 20, 0, "°")},
          [](const Pip& q, Stage& st) {
              const double w = st.w, h = st.h, W = w * 1.4, D = h * 1.1, t = q.since;
              const QColor body = q.p.color(QStringLiteral("body"));
              const QString cab = S("cab"), stick = S("stick");
              st.objects = {empty(cab, M({{"x", st.x}, {"y", st.y + h * 0.35}, {"rx", 6}, {"ry", q.num("sway") * std::sin(kPi * t / 4)}})),
                            O(S("body"), "cube", {{"parent", cab}, {"color", body.name()}, {"y", -h * 0.5}, {"sx", W}, {"sy", h * 2.4}, {"sz", D}, {"floor", true}}),
                            card(S("screen"), 0, w, h, M({{"parent", cab}, {"y", h * 0.15}, {"z", D / 2 + h * 0.012}, {"unlit", true}})),
                            O(S("marquee"), "cube", {{"parent", cab}, {"color", hue(t * 45, 150)}, {"unlit", true}, {"y", h * 0.86}, {"z", h * 0.1},
                                                     {"sx", W * 1.04}, {"sy", h * 0.28}, {"sz", D * 1.2}}),
                            O(S("panel"), "cube", {{"parent", cab}, {"color", body.darker(160).name()}, {"y", -h * 0.5}, {"z", D / 2 + h * 0.22},
                                                   {"rx", 20}, {"sx", W}, {"sy", h * 0.12}, {"sz", h * 0.5}}),
                            empty(stick, M({{"parent", cab}, {"x", -w * 0.28}, {"y", -h * 0.42}, {"z", D / 2 + h * 0.25},
                                            {"rz", 25 * std::sin(kPi * t)}, {"rx", 15 * std::cos(kPi * t / 2)}})),
                            O(S("shaft"), "cylinder", {{"parent", stick}, {"color", "#222222"}, {"y", h * 0.09}, {"sx", h * 0.05}, {"sy", h * 0.18}, {"sz", h * 0.05}, {"segments", 6}}),
                            O(S("ball"), "sphere", {{"parent", stick}, {"color", "#e02828"}, {"y", h * 0.2}, {"scale", h * 0.1}, {"segments", 8}})};
              static const char* colours[3] = {"#e33b3b", "#f5d22c", "#3b7bf5"};
              for (int k = 0; k < 3; ++k) {
                  const double press = int(std::floor(t)) % 3 == k ? hit(t, 8) : 0;
                  st.objects.append(O(N("button", k), "cylinder", {{"parent", cab}, {"color", colours[k]}, {"x", w * (0.02 + k * 0.16)},
                                                                   {"y", -h * (0.42 + 0.03 * press)}, {"z", D / 2 + h * 0.25},
                                                                   {"sx", h * 0.08}, {"sy", h * 0.04}, {"sz", h * 0.08}, {"segments", 8}}));
              }
          });

    add3d(list, "loot_crate", "3D Loot Crate", "A wooden crate with the picture on every side hops and turns a quarter on the beat, sparkling.",
          {0.34, 0, Rectangle, 1, noShape},
          {num("every", "Turn every", 0.25, 16, 1, 2, " beats"), snap, num("hop", "Hop", 0, 1, 0.35, 2), fx::color("wood", "Wood colour", 0x8a5a2b)},
          [](const Pip& q, Stage& st) {
              const double w = st.w, h = st.h, t = q.since, e = std::min(w, h) * 0.08;
              const double up = h * 0.4 * q.num("hop") * std::sin(kPi * frac(t));
              const QString wood = q.p.color(QStringLiteral("wood")).name(), box = S("box");
              st.objects = {empty(box, M({{"x", st.x}, {"y", st.y + up}, {"rx", 12},
                                          {"ry", 25 + 90 * std::max(0.0, landed(t / q.num("every"), q.num("snap")))}})),
                            O(S("crate"), "cube", {{"parent", box}, {"texture", "@0"}, {"sx", w}, {"sy", h}, {"sz", w}, {"segments", 2}, {"shadow", true}})};
              int k = 0;
              for (int a = -1; a <= 1; a += 2) // (the twelve edges)
                  for (int b = -1; b <= 1; b += 2) {
                      st.objects.append(O(N("edge", k++), "cube", {{"parent", box}, {"color", wood}, {"x", a * w / 2}, {"z", b * w / 2}, {"sx", e}, {"sy", h + e}, {"sz", e}}));
                      st.objects.append(O(N("edge", k++), "cube", {{"parent", box}, {"color", wood}, {"y", a * h / 2}, {"z", b * w / 2}, {"sx", w + e}, {"sy", e}, {"sz", e}}));
                      st.objects.append(O(N("edge", k++), "cube", {{"parent", box}, {"color", wood}, {"x", a * w / 2}, {"y", b * h / 2}, {"sx", e}, {"sy", e}, {"sz", w + e}}));
                  }
              sparkles(st, 6, st.x, st.y + up, std::max(w, h) * 0.8, t, S("#fff3a0"), h * 0.07);
              st.more[S("ground")] = st.y - h * 0.75;
          });

    add3d(list, "medal", "3D Medal Spin", "The picture on a gold medal that spins round and bobs like a pickup, popping on the beat.",
          {0.45, 0, Rectangle, 1, noShape}, {num("every", "A turn every", 0.25, 16, 2, 2, " beats"), fx::color("gold", "Rim colour", 0xe8b830)},
          [](const Pip& q, Stage& st) {
              const int sq = squareOf(st);
              const double t = q.since, d = std::min(st.w, st.h) * (1 + 0.08 * hit(t, 7)), T = d * 0.12;
              const QString spin = S("spin");
              st.objects = {empty(spin, M({{"x", st.x}, {"y", st.y + d * 0.06 * std::sin(kPi * t / 2)}, {"ry", 360 * t / q.num("every")}})),
                            O(S("face"), "cylinder", {{"parent", spin}, {"texture", at(sq)}, {"rx", 90}, {"sx", d}, {"sy", T}, {"sz", d}, {"segments", 16}}),
                            O(S("rim"), "cylinder", {{"parent", spin}, {"color", q.p.color(QStringLiteral("gold")).name()}, {"rx", 90},
                                                     {"sx", d * 1.12}, {"sy", T * 0.85}, {"sz", d * 1.12}, {"segments", 16}})};
              sparkles(st, 6, st.x, st.y, d * 0.75, t, S("#fff3a0"), d * 0.07);
          });

    add3d(list, "level_select", "3D Level Select", "Copies of the picture stand at the stops of a winding map path; a marker hops on to the next stop on the beat.",
          {0.16, 0, Rectangle, 1, noShape},
          {num("every", "Hop every", 0.25, 16, 2, 2, " beats"), snap, num("tilt", "Look down", 20, 80, 55, 0, "°"),
           fx::color("ground", "Ground colour", 0x3f8f3a)},
          [](const Pip& q, Stage& st) {
              const double w = st.w, h = st.h, gap = std::max(w, h) * 1.6, t = q.since;
              const double cur = std::max(0.0, landed(t / q.num("every"), q.num("snap")));
              auto zAt = [&](double k) { return gap * 0.45 * std::sin(k * 1.3); };
              const int k0 = int(std::floor(cur));
              const double f = cur - k0, mx = cur * gap, mz = zAt(k0) + (zAt(k0 + 1) - zAt(k0)) * f;
              const double size = gap * 12, check = size / 16;
              const QString board = S("board"), track = S("track");
              st.objects = {empty(board, M({{"x", st.x}, {"y", st.y - h * 0.3}, {"rx", q.num("tilt")}})),
                            empty(track, M({{"parent", board}, {"x", -mx}, {"z", -mz}})),
                            O(S("ground"), "plane", {{"parent", track}, {"texture", "checker"}, {"checks", 16}, {"color", q.p.color(QStringLiteral("ground")).name()},
                                                     {"color2", "#cfcfcf"}, {"floor", true}, {"segments", 8}, {"scale", size},
                                                     {"x", std::round(mx / (2 * check)) * 2 * check}, {"z", std::round(mz / (2 * check)) * 2 * check}})};
              for (int k = k0 - 3; k <= k0 + 4; ++k) {
                  const int i = k - k0 + 3;
                  st.objects.append(O(N("stop", i), "cylinder", {{"parent", track}, {"color", hue(k * 47, 120, 230)}, {"x", k * gap}, {"z", zAt(k)},
                                                                 {"y", h * 0.04}, {"sx", w * 0.9}, {"sy", h * 0.08}, {"sz", w * 0.9}, {"segments", 10}}));
                  st.objects.append(O(N("level", i), "sprite", {{"parent", track}, {"texture", "@0"}, {"upright", true}, {"x", k * gap}, {"z", zAt(k)},
                                                                {"y", h * 0.62}, {"sx", w}, {"sy", h}}));
                  if (k < k0 + 4)
                      for (int j = 1; j <= 3; ++j)
                          st.objects.append(O(N("dot", i * 3 + j), "cube", {{"parent", track}, {"color", "#ffffff"}, {"x", (k + j / 4.0) * gap},
                                                                            {"z", zAt(k) + (zAt(k + 1) - zAt(k)) * j / 4.0}, {"y", h * 0.02}, {"scale", h * 0.08}}));
              }
              st.objects.append(O(S("marker"), "cone", {{"parent", track}, {"color", "#e8282e"}, {"x", mx}, {"z", mz}, {"rx", 180}, {"ry", t * 90},
                                                        {"y", h * (1.45 + 0.6 * std::sin(kPi * f) + 0.06 * std::sin(kPi * t))},
                                                        {"sx", h * 0.3}, {"sy", h * 0.4}, {"sz", h * 0.3}, {"segments", 6}}));
          });

    add3d(list, "race_track", "3D Race Track", "Driving down a race track: copies of the picture on billboards rush past either side as the car sways.",
          {0.5, 0, Rectangle, 0, fullFrame},
          {num("speed", "Speed", 0.25, 8, 1.5, 2, " billboards a beat"), num("sway", "Sway", 0, 1, 0.5, 2), fx::color("sky", "Sky colour", 0x6fa8ff)},
          [](const Pip& q, Stage& st) {
              const double t = q.since, g = -0.32, L = 2.2, travel = t * q.num("speed") * L, f = frac(travel / L), f2 = frac(travel / 1.1);
              const double sway = q.num("sway") * 0.25 * std::sin(kPi * t / 4), w = st.w, h = st.h;
              const QString sky = q.p.color(QStringLiteral("sky")).name(), world = S("world");
              st.objects = {empty(world, M({{"x", -sway}, {"rz", sway * 10}})),
                            O(S("sky"), "plane", {{"parent", world}, {"color", sky}, {"unlit", true}, {"floor", true}, {"rx", 90}, {"z", -40}, {"y", 8},
                                                  {"sx", 240}, {"sz", 40}}),
                            O(S("grassL"), "plane", {{"parent", world}, {"color", "#3f8f3a"}, {"floor", true}, {"y", g}, {"x", -15.4}, {"z", -20},
                                                     {"sx", 29.2}, {"sz", 60}, {"segments", 2}}),
                            O(S("grassR"), "plane", {{"parent", world}, {"color", "#3f8f3a"}, {"floor", true}, {"y", g}, {"x", 15.4}, {"z", -20},
                                                     {"sx", 29.2}, {"sz", 60}, {"segments", 2}}),
                            O(S("road"), "plane", {{"parent", world}, {"color", "#4d4d52"}, {"floor", true}, {"y", g}, {"z", -20}, {"sx", 1.6}, {"sz", 60}, {"segments", 4}}),
                            O(S("bonnet"), "cube", {{"color", "#c8202a"}, {"y", -0.2}, {"z", kNear3d - 0.7}, {"rx", 4}, {"sx", 0.9}, {"sy", 0.12}, {"sz", 0.6}})};
              for (int k = 0; k < 4; ++k)
                  st.objects.append(O(N("hill", k), "pyramid", {{"parent", world}, {"color", "#2c6a2a"}, {"x", -18 + k * 12 + rnd(k, 1) * 4}, {"z", -34},
                                                                {"y", g + 2.5}, {"sx", 10}, {"sy", 5 + 3 * rnd(k, 2)}, {"sz", 6}}));
              for (int k = 0; k < 8; ++k)
                  st.objects.append(O(N("dash", k), "cube", {{"parent", world}, {"color", "#f0f0f0"}, {"y", g + 0.003}, {"z", kNear3d - (k + 1 - f2) * 1.1},
                                                             {"sx", 0.05}, {"sy", 0.005}, {"sz", 0.5}}));
              for (int k = 0; k < 5; ++k)
                  for (int side = -1; side <= 1; side += 2) {
                      const double z = kNear3d - (k + 1 - f) * L, x = side * (0.95 + w / 2);
                      const int i = k * 2 + (side > 0);
                      st.objects.append(card(N("board", i), 0, w, h, M({{"parent", world}, {"x", x}, {"z", z}, {"y", g + 0.3 + h / 2}, {"ry", -side * 15}})));
                      st.objects.append(O(N("post", i), "cylinder", {{"parent", world}, {"color", "#9a9a9a"}, {"x", x}, {"z", z - 0.02}, {"y", g + 0.15},
                                                                     {"sx", 0.05}, {"sy", 0.3}, {"sz", 0.05}, {"segments", 5}}));
                  }
              st.more[S("fog")] = M({{"color", sky}, {"near", 5}, {"far", 16}});
          });

    add3d(list, "dungeon", "3D Dungeon Crawl", "A step a beat down a torch-lit stone corridor hung with paintings of the picture.", {0.55, 0, Rectangle, 0, fullFrame},
          {num("every", "Step every", 0.25, 16, 1, 2, " beats"), snap, fx::color("stone", "Stone colour", 0x8a8278)},
          [](const Pip& q, Stage& st) {
              const double t = q.since, pos = std::max(0.0, landed(t / q.num("every"), q.num("snap"))), Wc = 1.2, T = 1;
              const double step = pos - std::floor(pos), w = st.w, h = st.h;
              const QColor stone = q.p.color(QStringLiteral("stone"));
              const QString world = S("world");
              st.objects = {empty(world, M({{"z", pos * T}, {"y", -0.035 * std::sin(kPi * step)}}))};
              const int k0 = int(std::floor(pos));
              for (int k = k0 - 1; k <= k0 + 6; ++k) {
                  const double z = -k * T;
                  const int i = k - k0 + 1;
                  const KV wall = {{"texture", "checker"}, {"checks", 4}, {"color2", "#9a9a9a"}, {"unlit", true}};
                  QJsonObject l = O(N("left", i), "plane", wall), r = O(N("right", i), "plane", wall), fl = O(N("floor", i), "plane", wall),
                              c = O(N("ceiling", i), "plane", wall);
                  for (QJsonObject* o : {&l, &r, &fl, &c}) {
                      (*o)[S("parent")] = world;
                      (*o)[S("z")] = z;
                      (*o)[S("color")] = stone.name();
                      (*o)[S("sz")] = T;
                  }
                  l[S("x")] = -Wc / 2, l[S("rz")] = -90, l[S("sx")] = 1;
                  r[S("x")] = Wc / 2, r[S("rz")] = 90, r[S("sx")] = 1;
                  fl[S("y")] = -0.5, fl[S("sx")] = Wc, fl[S("color")] = stone.darker(130).name();
                  c[S("y")] = 0.5, c[S("rx")] = 180, c[S("sx")] = Wc, c[S("color")] = stone.darker(170).name();
                  st.objects.append(l), st.objects.append(r), st.objects.append(fl), st.objects.append(c);
                  if (k % 2 == 0) { // (a painting on one side, a torch on the other)
                      const int side = (k / 2) % 2 ? 1 : -1;
                      const double x = side * Wc / 2;
                      st.objects.append(O(N("frame", i), "cube", {{"parent", world}, {"color", "#a07020"}, {"x", x - side * 0.004}, {"z", z}, {"y", 0.02},
                                                                  {"sx", 0.01}, {"sy", h * 1.14}, {"sz", w * 1.1}}));
                      st.objects.append(card(N("painting", i), 0, w, h, M({{"parent", world}, {"x", x - side * 0.015}, {"z", z}, {"y", 0.02},
                                                                          {"ry", -90 * side}, {"unlit", true}})));
                      st.objects.append(O(N("torch", i), "cube", {{"parent", world}, {"color", hue(28 + 14 * rnd(int(t * 8), k), 220, 255)}, {"unlit", true},
                                                                  {"x", -x + side * 0.03}, {"z", z}, {"y", 0.12}, {"sx", 0.05}, {"sy", 0.12}, {"sz", 0.05}}));
                  }
              }
              st.more[S("fog")] = M({{"color", "#140a04"}, {"near", 1.2}, {"far", 6.5}});
          });

    add3d(list, "platformer", "3D Platformer", "A box with the picture on it jumps from block to block on the beat, past spinning coins.", {0.16, 0, Rectangle, 1, noShape},
          {num("every", "Jump every", 0.25, 16, 1, 2, " beats"), num("height", "Jump height", 0, 3, 1, 2), fx::color("block", "Block colour", 0xb5651d)},
          [](const Pip& q, Stage& st) {
              const int sq = squareOf(st);
              const double s = st.h, gap = s * 2.4, bs = s * 1.4, t = q.since / q.num("every");
              const int n = int(std::floor(t));
              const double u = t - n;
              auto top = [&](int k) { return s * 0.45 * std::round(2 * std::sin(k * 1.7)) / 2; };
              const double hx = (n + u) * gap, hy = top(n) + (top(n + 1) - top(n)) * u + s * 0.5 + s * q.num("height") * 4 * u * (1 - u);
              const double squash = 0.22 * std::exp(-u * 10);
              const QColor block = q.p.color(QStringLiteral("block"));
              const QString view = S("view"), world = S("world");
              st.objects = {empty(view, M({{"x", st.x}, {"y", st.y - s * 0.3}, {"ry", -20}, {"rx", 10}})), empty(world, M({{"parent", view}, {"x", -hx}})),
                            O(S("hero"), "cube", {{"parent", world}, {"texture", at(sq)}, {"x", hx}, {"y", hy - s * squash / 2}, {"rz", -90 * easeInOut(u)},
                                                  {"sx", s * (1 + squash)}, {"sy", s * (1 - squash)}, {"sz", s}})};
              for (int k = n - 3; k <= n + 4; ++k) {
                  const int i = k - n + 3;
                  st.objects.append(O(N("block", i), "cube", {{"parent", world}, {"texture", "checker"}, {"checks", 2}, {"color", block.name()},
                                                              {"color2", "#b0b0b0"}, {"x", k * gap}, {"y", top(k) - bs / 2}, {"scale", bs}}));
                  if (k > n)
                      st.objects.append(O(N("coin", i), "cylinder", {{"parent", world}, {"color", "#f2c230"}, {"x", (k - 0.5) * gap},
                                                                     {"y", (top(k) + top(k - 1)) / 2 + s * 1.7}, {"rx", 90}, {"ry", q.since * 120},
                                                                     {"sx", s * 0.45}, {"sy", s * 0.08}, {"sz", s * 0.45}, {"segments", 10}}));
              }
          });

    add3d(list, "char_select", "3D Character Select", "The picture turning on a lit pedestal, with arrows either side that nudge out on the beat.",
          {0.42, 0, Rectangle, 1, noShape},
          {num("turn", "Turn", -360, 360, 90, 0, "° a bar"), fx::color("pedestal", "Pedestal colour", 0x404a80), fx::color("beam", "Light colour", 0xfff2b0)},
          [](const Pip& q, Stage& st) {
              const double w = st.w, h = st.h, t = q.since, out = h * 0.12 * hit(t, 5);
              const QString stage = S("stage"), spin = S("spin");
              st.objects = {empty(stage, M({{"x", st.x}, {"y", st.y - h / 2}, {"rx", 10}})),
                            O(S("floor"), "plane", {{"parent", stage}, {"texture", "checker"}, {"checks", 6}, {"color", "#5a5a6a"}, {"color2", "#9a9aa8"},
                                                    {"floor", true}, {"y", -h * 0.08}, {"scale", std::max(w, h) * 2.6}, {"segments", 6}}),
                            O(S("pedestal"), "cylinder", {{"parent", stage}, {"color", q.p.color(QStringLiteral("pedestal")).name()}, {"y", -h * 0.04},
                                                          {"sx", w * 1.3}, {"sy", h * 0.08}, {"sz", w * 1.3}, {"segments", 14}}),
                            empty(spin, M({{"parent", stage}, {"ry", q.num("turn") * t / 4}}))};
              twoSided(st, S("picture"), spin, 0, w, h, M({{"y", h / 2}}));
              st.objects.append(O(S("beam"), "cone", {{"parent", stage}, {"color", q.p.color(QStringLiteral("beam")).name()}, {"unlit", true}, {"opacity", 0.22},
                                                      {"y", h * 0.75}, {"sx", w * 1.5}, {"sy", h * 1.6}, {"sz", w * 1.5}, {"segments", 12}}));
              for (int side = -1; side <= 1; side += 2)
                  st.objects.append(O(N("arrow", side + 1), "pyramid", {{"parent", stage}, {"color", "#ffd21e"}, {"unlit", true}, {"rz", side * -90},
                                                                       {"x", side * (w * 0.95 + out)}, {"y", h / 2}, {"sx", h * 0.18}, {"sy", h * 0.2}, {"sz", h * 0.05}}));
          });

    add3d(list, "power_up", "3D Power-Up", "The picture turning gently with gems circling round it, pulsing on the beat.", {0.38, 0, Rectangle, 1, noShape},
          {num("count", "Gems", 3, 8, 6, 0), num("speed", "Circle", -4, 4, 1, 2, " turns a bar")},
          [](const Pip& q, Stage& st) {
              const double t = q.since, pulse = 1 + 0.07 * hit(t, 6), w = st.w * pulse, h = st.h * pulse, R = std::max(w, h) * 0.78;
              const int n = int(std::lround(q.num("count")));
              const QString core = S("core"), ring = S("ring");
              st.objects = {empty(core, M({{"x", st.x}, {"y", st.y}, {"ry", 25 * std::sin(kPi * t / 2)}})),
                            empty(ring, M({{"x", st.x}, {"y", st.y}, {"rx", 70}, {"rz", 12}}))};
              twoSided(st, S("picture"), core, 0, w, h);
              const double turn = 360 * q.num("speed") * t / 4 + 30 * hit(t, 4);
              for (int i = 0; i < n; ++i) {
                  const double a = (turn + i * 360.0 / n) * kPi / 180;
                  const QString gem = N("gem", i);
                  st.objects.append(empty(gem, M({{"parent", ring}, {"x", R * std::cos(a)}, {"y", R * std::sin(a)}, {"rx", -70}, {"ry", t * 120 + i * 40}})));
                  const KV look = {{"color", hue(i * 360.0 / n, 170, 255)}, {"sx", h * 0.12}, {"sy", h * 0.1}, {"sz", h * 0.12}};
                  QJsonObject a1 = O(N("top", i), "pyramid", look), a2 = O(N("bottom", i), "pyramid", look);
                  a1[S("parent")] = gem, a1[S("y")] = h * 0.05;
                  a2[S("parent")] = gem, a2[S("y")] = -h * 0.05, a2[S("rz")] = 180;
                  st.objects.append(a1), st.objects.append(a2);
              }
              sparkles(st, 6, st.x, st.y, R, t, S("#ffffff"), h * 0.06);
          });

    add3d(list, "slam", "3D Slam Down", "The picture drops from above and slams down on the beat, squashing, throwing up dust and shaking.",
          {0.4, 0, Rectangle, 1, noShape},
          {num("every", "Slam every", 0.5, 16, 4, 2, " beats"), num("drop", "Drop over", 0.1, 2, 0.5, 2, " beats"), fx::color("dust", "Dust colour", 0xc8c0b0)},
          [](const Pip& q, Stage& st) {
              const double w = st.w, h = st.h, t = q.since, E = q.num("every"), F = std::min(q.num("drop"), E / 2), ground = st.y - h / 2;
              double lift = 0, c = -1;                 // (c: beats since it last landed; the first landing a beat in)
              const double top = 0.6 - ground;         // (its bottom above the frame)
              if (t < 1) {
                  lift = t < 1 - F ? top : top * (1 - easeIn((t - (1 - F)) / F));
              } else {
                  c = std::fmod(t - 1, E);
                  if (const double r = c - (E - 2 * F); r > 0)
                      lift = h * 1.2 * (r < F ? easeOut(r / F) : 1 - easeIn((r - F) / F));
              }
              const double sq = c >= 0 ? 0.25 * std::exp(-c * 8) : 0, shake = c >= 0 ? h * 0.04 * std::exp(-c * 6) * std::sin(c * 60) : 0;
              st.objects = {card(S("picture"), 0, w * (1 + sq), h * (1 - sq), M({{"x", st.x + shake}, {"y", ground + lift}, {"pivot_z", 0.5}, {"shadow", true}, {"double_sided", true}}))};
              if (c >= 0 && c < 0.8)
                  for (int k = 0; k < 10; ++k) {
                      const double side = k % 2 ? 1 : -1, r = c * w * 0.7 * (0.5 + rnd(k, 1));
                      st.objects.append(O(N("dust", k), "cube", {{"color", q.p.color(QStringLiteral("dust")).name()}, {"opacity", 1 - c / 0.8},
                                                                 {"x", st.x + side * (w / 2 * rnd(k, 2) + r)}, {"y", ground + h * 0.35 * std::sin(kPi * c / 0.8) * rnd(k, 3)},
                                                                 {"z", (rnd(k, 4) - 0.3) * r}, {"scale", h * 0.06}, {"ry", c * 300}}));
                  }
              st.more[S("ground")] = ground;
          });

    add3d(list, "star_run", "3D Star Run", "The picture flies through space past rushing stars, dodging to a new place on the beat and banking.",
          {0.36, 0, Rectangle, 1, noShape},
          {num("speed", "Speed", 0.25, 8, 2, 2), num("dodge", "Dodge", 0, 1, 0.5, 2), choice("space", "Behind it", {QStringLiteral("Space"), QStringLiteral("What's below")})},
          [](const Pip& q, Stage& st) {
              const double t = q.since, w = st.w, h = st.h, u = frac(t), sp = q.num("speed");
              const int n = int(std::floor(t));
              auto lane = [&](int b) { return b <= 0 ? 0.0 : (rnd(b, 3) - 0.5) * 1.4 * q.num("dodge"); };
              const double a = lane(n), b = lane(n + 1), x = st.x + (a + (b - a) * easeInOut(u)) * w;
              st.objects = {card(S("ship"), 0, w, h, M({{"x", x}, {"y", st.y + h * 0.04 * std::sin(kPi * t / 2)}, {"rz", -(b - a) * 40 * std::sin(kPi * u)},
                                                        {"ry", (b - a) * 25 * std::sin(kPi * u)}, {"unlit", true}}))};
              for (int side = -1; side <= 1; side += 2)
                  st.objects.append(O(N("engine", side + 1), "cube", {{"color", hue(25 + 20 * rnd(int(t * 10), side + 5), 220, 255)}, {"unlit", true},
                                                                      {"x", x + side * w * 0.3}, {"y", st.y - h * 0.45}, {"z", -h * 0.1}, {"scale", h * (0.1 + 0.04 * hit(t * 4, 3))}}));
              for (int i = 0; i < 36; ++i) {
                  const double z = kNear3d - 0.3 - 12 * (1 - frac(rnd(i, 3) + t * 0.25 * sp));
                  st.objects.append(O(N("star", i), "cube", {{"color", "#ffffff"}, {"unlit", true}, {"x", (rnd(i, 1) - 0.5) * 6}, {"y", (rnd(i, 2) - 0.5) * 3.4},
                                                             {"z", z}, {"sx", 0.012}, {"sy", 0.012}, {"sz", 0.02 + sp * 0.06}}));
              }
              if (q.pick("space") == 0)
                  st.objects.append(O(S("space"), "plane", {{"color", "#02030a"}, {"unlit", true}, {"floor", true}, {"rx", 90}, {"z", -14}, {"sx", 80}, {"sz", 40}}));
              st.more[S("fog")] = M({{"color", "#02030a"}, {"near", 4}, {"far", 13}});
          });

    add3d(list, "block_build", "3D Block Build", "The picture builds itself block by block, each dropping into place in time with the beat.",
          {0.45, 0, Rectangle, 1, noShape},
          {num("columns", "Columns", 2, 8, 5, 0), num("rows", "Rows", 2, 6, 4, 0), num("rate", "Blocks a beat", 0.25, 8, 2, 2), num("tilt", "Turned", -45, 45, 14, 0, "°")},
          [](const Pip& q, Stage& st) {
              const int cols = int(std::lround(q.num("columns"))), rows = std::min(int(std::lround(q.num("rows"))), 60 / cols);
              const double cw = st.w / cols, ch = st.h / rows, t = q.since, rate = q.num("rate");
              const QString board = S("board");
              st.objects = {empty(board, M({{"x", st.x}, {"y", st.y}, {"ry", q.num("tilt")}, {"rx", q.num("tilt") * 0.4}}))};
              for (int k = 0; k < cols * rows; ++k) {
                  const int i = k % cols, j = rows - 1 - k / cols; // (j: from the top; filled from the bottom row)
                  const double land = (k + 1) / rate, d = (land - t) / 0.5; // (falls over half a beat)
                  if (d >= 1)
                      continue;
                  const int pic = partOf(st, double(i) / cols, double(j) / rows, 1.0 / cols, 1.0 / rows);
                  st.objects.append(O(N("block", k), "cube", {{"parent", board}, {"texture", at(pic)}, {"x", -st.w / 2 + (i + 0.5) * cw},
                                                              {"y", st.h / 2 - (j + 0.5) * ch + 1.1 * std::pow(std::max(0.0, d), 2)},
                                                              {"z", -cw * 0.4}, {"sx", cw}, {"sy", ch}, {"sz", cw * 0.8}}));
              }
          });

    add3d(list, "voxel_wave", "3D Voxel Wave", "The picture made of blocks; on the beat a ripple runs out from the middle, pushing them out and back.",
          {0.5, 0, Rectangle, 1, noShape},
          {num("columns", "Columns", 3, 10, 8, 0), num("rows", "Rows", 2, 7, 5, 0), num("amount", "Ripple", 0, 1, 0.5, 2), num("turn", "Sway", 0, 45, 20, 0, "°")},
          [](const Pip& q, Stage& st) {
              const int cols = int(std::lround(q.num("columns"))), rows = std::min(int(std::lround(q.num("rows"))), 62 / cols);
              const double cw = st.w / cols, ch = st.h / rows, t = q.since, amp = q.num("amount") * st.h * 0.5;
              const QString grid = S("grid");
              st.objects = {empty(grid, M({{"x", st.x}, {"y", st.y}, {"ry", q.num("turn") * std::sin(kPi * t / 4)}}))};
              for (int j = 0; j < rows; ++j)
                  for (int i = 0; i < cols; ++i) {
                      const double dx = (i + 0.5) / cols - 0.5, dy = ((j + 0.5) / rows - 0.5) * st.h / st.w, dd = std::hypot(dx, dy) * 1.4;
                      const double bump = std::exp(-std::pow((frac(t) - dd) * 6, 2));
                      const int pic = partOf(st, double(i) / cols, double(j) / rows, 1.0 / cols, 1.0 / rows);
                      st.objects.append(O(N("voxel", j * cols + i), "cube", {{"parent", grid}, {"texture", at(pic)}, {"x", -st.w / 2 + (i + 0.5) * cw},
                                                                             {"y", st.h / 2 - (j + 0.5) * ch}, {"z", amp * bump - cw * 0.3},
                                                                             {"rx", -dy * bump * 60}, {"ry", dx * bump * 60}, {"sx", cw * 0.97}, {"sy", ch * 0.97}, {"sz", cw * 0.6}}));
                  }
          });

    add3d(list, "portal", "3D Portal", "The picture in a round portal ringed by spinning blocks that flash and pulse on the beat.", {0.42, 0, Rectangle, 1, noShape},
          {num("speed", "Spin", -4, 4, 1, 2, " turns a bar"), fx::color("glow", "Glow colour", 0x8a3cff)},
          [](const Pip& q, Stage& st) {
              const int sq = squareOf(st);
              const double t = q.since, d = std::min(st.w, st.h), pulse = 1 + 0.12 * hit(t, 5), spin = 360 * q.num("speed") * t / 4;
              const QString portal = S("portal");
              st.objects = {empty(portal, M({{"x", st.x}, {"y", st.y}, {"ry", 14 * std::sin(kPi * t / 4)}, {"rx", 8 * std::cos(kPi * t / 4)}})),
                            O(S("glow"), "cylinder", {{"parent", portal}, {"color", q.p.color(QStringLiteral("glow")).name()}, {"unlit", true}, {"opacity", 0.4},
                                                      {"rx", 90}, {"z", -d * 0.06}, {"sx", d * 1.65 * pulse}, {"sy", d * 0.02}, {"sz", d * 1.65 * pulse}, {"segments", 16}}),
                            O(S("window"), "cylinder", {{"parent", portal}, {"texture", at(sq)}, {"unlit", true}, {"rx", 90}, {"sx", d}, {"sy", d * 0.04},
                                                        {"sz", d}, {"segments", 16}})};
              for (int i = 0; i < 12; ++i) {
                  const double a = (spin + i * 30) * kPi / 180, R = d * 0.62 * pulse;
                  st.objects.append(O(N("block", i), "cube", {{"parent", portal}, {"color", hue(i * 30 + t * 60)}, {"unlit", i % 2 == int(std::floor(t)) % 2},
                                                              {"x", R * std::cos(a)}, {"y", R * std::sin(a)}, {"rz", spin + i * 30}, {"rx", t * 90},
                                                              {"scale", d * 0.08}}));
              }
              for (int i = 0; i < 8; ++i) {
                  const double a = (-spin * 1.5 + i * 45) * kPi / 180, R = d * 0.8;
                  st.objects.append(O(N("shard", i), "pyramid", {{"parent", portal}, {"color", "#ffffff"}, {"unlit", true}, {"opacity", 0.8},
                                                                 {"x", R * std::cos(a)}, {"y", R * std::sin(a)}, {"rz", -spin * 1.5 + i * 45 - 90},
                                                                 {"sx", d * 0.05}, {"sy", d * 0.09}, {"sz", d * 0.03}}));
              }
          });

    add3d(list, "replay_cam", "3D Replay Cam", "The picture standing on a checked floor while the camera circles round it, like an action replay.",
          {0.42, 0, Rectangle, 1, noShape},
          {num("turn", "Circle", -360, 360, 90, 0, "° a bar"), num("height", "Camera height", -0.5, 1, 0.25, 2), fx::color("floor", "Floor colour", 0x30406a)},
          [](const Pip& q, Stage& st) {
              const double w = st.w, h = st.h, t = q.since, a = q.num("turn") * t / 4 * kPi / 180, R = kNear3d;
              const QString stand = S("stand");
              st.objects = {empty(stand, M({{"y", -h / 2}})),
                            O(S("floor"), "plane", {{"parent", stand}, {"texture", "checker"}, {"checks", 8}, {"color", "#ffffff"},
                                                    {"color2", q.p.color(QStringLiteral("floor")).name()}, {"floor", true}, {"scale", std::max(w, h) * 3}, {"segments", 8}})};
              twoSided(st, S("picture"), stand, 0, w, h, M({{"y", h / 2}}));
              for (int k = 0; k < 4; ++k) {
                  const double b = (k * 90 + 45) * kPi / 180, r = std::max(w, h) * 1.05;
                  st.objects.append(O(N("prop", k), k % 2 ? "cone" : "cube", {{"parent", stand}, {"color", hue(k * 90 + 20, 160, 230)},
                                                                              {"x", r * std::cos(b)}, {"z", r * std::sin(b)}, {"y", h * 0.12}, {"scale", h * 0.24}}));
              }
              // (the camera circles the picture; the view is shifted so the picture sits at Position X and Y)
              const QVector3D right(std::cos(a), 0, -std::sin(a));
              const QVector3D eye(R * std::sin(a), R * q.num("height"), R * std::cos(a));
              const QVector3D look = -right * float(st.x) - QVector3D(0, float(st.y), 0);
              st.more[S("camera")] = M({{"x", eye.x() + look.x()}, {"y", eye.y() + look.y()}, {"z", eye.z() + look.z()},
                                        {"look_x", look.x()}, {"look_y", look.y()}, {"look_z", look.z()}, {"fov", kFov3d}});
          });

    add3d(list, "crystal", "3D Crystal", "The picture on the faces of a floating crystal that turns and bobs over a glowing ring.", {0.4, 0, Rectangle, 1, noShape},
          {num("every", "A turn every", 0.25, 16, 4, 2, " beats"), fx::color("glow", "Ring colour", 0x40e0ff)},
          [](const Pip& q, Stage& st) {
              const int sq = squareOf(st);
              const double t = q.since, s = std::max(st.w, st.h) * 0.55, y = st.y + s * 0.12 * std::sin(kPi * t / 2), pulse = 1 + 0.15 * hit(t, 5);
              const QString gem = S("gem");
              st.objects = {empty(gem, M({{"x", st.x}, {"y", y}, {"ry", 360 * t / q.num("every")}})),
                            O(S("upper"), "pyramid", {{"parent", gem}, {"texture", at(sq)}, {"y", s / 2}, {"sx", s * 0.9}, {"sy", s}, {"sz", s * 0.9}}),
                            O(S("lower"), "pyramid", {{"parent", gem}, {"texture", at(sq)}, {"y", -s / 2}, {"rz", 180}, {"sx", s * 0.9}, {"sy", s}, {"sz", s * 0.9}}),
                            O(S("ring"), "cylinder", {{"color", q.p.color(QStringLiteral("glow")).name()}, {"unlit", true}, {"opacity", 0.5}, {"x", st.x},
                                                      {"y", st.y - s * 1.3}, {"ry", -t * 45}, {"sx", s * 1.6 * pulse}, {"sy", s * 0.03}, {"sz", s * 1.6 * pulse},
                                                      {"segments", 16}})};
              sparkles(st, 6, st.x, st.y, s * 0.9, t, S("#c8f6ff"), s * 0.08);
          });

    add3d(list, "bounce_pad", "3D Bounce Pad", "The picture bounces on a springy pad, landing on every beat with a squash.", {0.36, 0, Rectangle, 1, noShape},
          {num("every", "Bounce every", 0.25, 16, 1, 2, " beats"), num("height", "Height", 0, 2, 0.8, 2), fx::color("pad", "Pad colour", 0xe0342e)},
          [](const Pip& q, Stage& st) {
              const double w = st.w, h = st.h, t = q.since / q.num("every"), u = frac(t), sq = 0.22 * std::exp(-u * 12);
              const double base = st.y - h * 0.55, up = h * q.num("height") * 4 * u * (1 - u), squeeze = 0.5 * sq / 0.22;
              const double padTop = base + h * 0.1 * (1 - 0.5 * squeeze);
              st.objects = {O(S("base"), "cylinder", {{"color", "#3a3a40"}, {"x", st.x}, {"y", base}, {"sx", w * 1.1}, {"sy", h * 0.05}, {"sz", w * 0.6}, {"segments", 12}}),
                            O(S("spring"), "cylinder", {{"color", "#b8b8c0"}, {"x", st.x}, {"y", (base + padTop) / 2}, {"sx", w * 0.3},
                                                        {"sy", std::max(0.001, padTop - base)}, {"sz", w * 0.2}, {"segments", 8}}),
                            O(S("pad"), "cylinder", {{"color", q.p.color(QStringLiteral("pad")).name()}, {"x", st.x}, {"y", padTop}, {"sx", w * 1.0},
                                                     {"sy", h * 0.04}, {"sz", w * 0.55}, {"segments", 12}}),
                            card(S("picture"), 0, w * (1 + sq), h * (1 - sq), M({{"x", st.x}, {"y", padTop + h * 0.02 + up}, {"pivot_z", 0.5},
                                                                                 {"rx", 90 - 8 * std::sin(kPi * u)}, {"shadow", true}}))};
              st.more[S("ground")] = padTop;
          });

    add3d(list, "menu_grid", "3D Menu Grid", "Nine copies of the picture on a tilted menu; the highlight moves on to the next on the beat and it pops forward.",
          {0.2, 0, Rectangle, 1, noShape},
          {num("every", "Move every", 0.25, 16, 1, 2, " beats"), snap, fx::color("frame", "Highlight colour", 0xffd21e)},
          [](const Pip& q, Stage& st) {
              static const int path[9] = {0, 1, 2, 5, 4, 3, 6, 7, 8}; // (a snake through the grid, then back)
              const double w = st.w, h = st.h, gx = w * 1.12, gy = h * 1.14, t = q.since;
              const double cur = std::max(0.0, landed(t / q.num("every"), q.num("snap")));
              auto cell = [&](double c) {
                  const int m = int(std::floor(c)) % 16, n = m < 8 ? m : 16 - m, n2 = (m + 1) % 16 < 8 ? (m + 1) % 16 : 16 - (m + 1) % 16;
                  const double f = c - std::floor(c);
                  const QPointF a((path[n] % 3 - 1) * gx, (1 - path[n] / 3) * gy), b((path[n2] % 3 - 1) * gx, (1 - path[n2] / 3) * gy);
                  return a + (b - a) * f;
              };
              const QPointF sel = cell(cur);
              const QString grid = S("grid");
              st.objects = {empty(grid, M({{"x", st.x}, {"y", st.y}, {"ry", -18}, {"rx", 8}})),
                            O(S("frame"), "cube", {{"parent", grid}, {"color", q.p.color(QStringLiteral("frame")).lighter(100 + int(40 * hit(t, 4))).name()},
                                                   {"unlit", true}, {"x", sel.x()}, {"y", sel.y()}, {"z", h * 0.3 - 0.01}, {"sx", w * 1.1}, {"sy", h * 1.12}, {"sz", 0.005}})};
              for (int k = 0; k < 9; ++k) {
                  const QPointF c((k % 3 - 1) * gx, (1 - k / 3) * gy);
                  const double near = std::max(0.0, 1 - std::hypot((c.x() - sel.x()) / gx, (c.y() - sel.y()) / gy));
                  st.objects.append(card(N("tile", k), 0, w, h, M({{"parent", grid}, {"x", c.x()}, {"y", c.y()}, {"z", h * 0.3 * near}})));
              }
          });

    add3d(list, "sprite_world", "3D Sprite World", "Copies of the picture stand as flat sprites in a little low-poly field with trees; the camera circles round.",
          {0.35, 0, Rectangle, 0, fullFrame},
          {num("turn", "Circle", -360, 360, 45, 0, "° a bar"), fx::color("sky", "Sky colour", 0x7ab8ff), fx::color("grass", "Grass colour", 0x4c9a3c)},
          [](const Pip& q, Stage& st) {
              const double t = q.since, a = q.num("turn") * t / 4 * kPi / 180, w = st.w, h = st.h;
              const QString sky = q.p.color(QStringLiteral("sky")).name();
              st.objects = {O(S("sky"), "sphere", {{"color", sky}, {"unlit", true}, {"double_sided", true}, {"floor", true}, {"scale", 60}, {"segments", 8}}),
                            O(S("grass"), "plane", {{"texture", "checker"}, {"checks", 12}, {"color", q.p.color(QStringLiteral("grass")).name()}, {"color2", "#d8d8d8"},
                                                    {"floor", true}, {"y", -0.5}, {"scale", 14}, {"segments", 10}})};
              for (int k = 0; k < 9; ++k) {
                  const double b = 2 * kPi * (k + rnd(k, 1) * 0.6) / 9, r = 1.6 + rnd(k, 2) * 2.2, s = 0.5 + rnd(k, 3) * 0.5;
                  st.objects.append(O(N("trunk", k), "cylinder", {{"color", "#6b4423"}, {"x", r * std::cos(b)}, {"z", r * std::sin(b)}, {"y", -0.5 + 0.1 * s},
                                                                  {"sx", 0.08 * s}, {"sy", 0.2 * s}, {"sz", 0.08 * s}, {"segments", 5}}));
                  st.objects.append(O(N("leaves", k), "cone", {{"color", "#2f7a32"}, {"x", r * std::cos(b)}, {"z", r * std::sin(b)}, {"y", -0.5 + 0.55 * s},
                                                               {"sx", 0.45 * s}, {"sy", 0.75 * s}, {"sz", 0.45 * s}, {"segments", 6}, {"shadow", true}}));
              }
              for (int k = 0; k < 3; ++k) {
                  const double b = 2 * kPi * k / 3 + 0.4, r = k ? 0.9 : 0.0;
                  st.objects.append(O(N("sprite", k), "sprite", {{"texture", "@0"}, {"upright", true}, {"x", r * std::cos(b)}, {"z", r * std::sin(b)},
                                                                 {"y", -0.5 + h / 2 + h * 0.08 * std::abs(std::sin(kPi * (t + k * 0.33)))},
                                                                 {"sx", w}, {"sy", h}, {"shadow", true}, {"shadow_size", w * 0.8}}));
              }
              const double R = 2.4;
              st.more[S("camera")] = M({{"x", R * std::sin(a)}, {"y", 0.25}, {"z", R * std::cos(a)}, {"look_y", -0.2}, {"fov", 50}});
              st.more[S("ground")] = -0.5;
              st.more[S("fog")] = M({{"color", sky}, {"near", 4}, {"far", 9}});
          });

    add3d(list, "note_highway", "3D Note Highway", "The picture on a big screen over a rhythm-game note highway: gems slide down the lanes and hit the line on the beat.",
          {0.8, 0, Rectangle, 0, fullFrame},
          {num("speed", "Speed", 0.3, 3, 0.9, 2), num("busy", "Notes", 0, 1, 0.75, 2)},
          [](const Pip& q, Stage& st) {
              static const char* lanes[4] = {"#2ee86a", "#ff3b3b", "#ffd21e", "#3b8bff"};
              const double t = q.since, sp = q.num("speed"), y = -0.3, hitZ = 0.3, H = st.h * 1.8, W = st.w * 1.8;
              st.objects = {card(S("screen"), 0, W, H, M({{"y", 0.86}, {"z", -4.5}, {"unlit", true}})),
                            O(S("highway"), "plane", {{"color", "#1d1d28"}, {"floor", true}, {"y", y}, {"z", -3.1}, {"sx", 1.16}, {"sz", 8}, {"segments", 4}}),
                            O(S("hitline"), "cube", {{"color", "#ffffff"}, {"unlit", true}, {"y", y + 0.004}, {"z", hitZ}, {"sx", 1.16}, {"sy", 0.004}, {"sz", 0.02}})};
              for (int side = -1; side <= 1; side += 2)
                  st.objects.append(O(N("rail", side + 1), "cube", {{"color", "#38e0ff"}, {"unlit", true}, {"x", side * 0.59}, {"y", y + 0.01}, {"z", -3.1},
                                                                    {"sx", 0.025}, {"sy", 0.02}, {"sz", 8}}));
              for (int k = 1; k < 4; ++k)
                  st.objects.append(O(N("line", k), "cube", {{"color", "#55556a"}, {"unlit", true}, {"x", -0.58 + k * 0.29}, {"y", y + 0.002}, {"z", -3.1},
                                                             {"sx", 0.006}, {"sy", 0.002}, {"sz", 8}}));
              double flash[4] = {0, 0, 0, 0};
              int g = 0;
              for (int b = int(std::floor(t)) - 1; b <= int(std::floor(t)) + 7; ++b) {
                  if (b < 1 || rnd(b, 2) > q.num("busy"))
                      continue;
                  for (int c = 0; c < (rnd(b, 5) < 0.2 ? 2 : 1); ++c) {
                      const int lane = (int(rnd(b, 1) * 4) + c * 2) % 4;
                      if (t > b + 0.12) {
                          if (t < b + 1)
                              flash[lane] = std::max(flash[lane], std::exp(-(t - b) * 6));
                          continue;
                      }
                      st.objects.append(O(N("gem", g++), "cube", {{"color", lanes[lane]}, {"unlit", true}, {"x", -0.435 + lane * 0.29}, {"y", y + 0.03},
                                                                  {"z", hitZ - (b - t) * sp}, {"sx", 0.2}, {"sy", 0.05}, {"sz", 0.1}}));
                  }
              }
              for (int k = 0; k < 4; ++k)
                  st.objects.append(O(N("pad", k), "cube", {{"color", QColor(lanes[k]).darker(int(260 - 160 * flash[k])).name()}, {"unlit", true},
                                                            {"x", -0.435 + k * 0.29}, {"y", y + 0.012}, {"z", hitZ}, {"sx", 0.22}, {"sy", 0.02}, {"sz", 0.08}}));
              st.more[S("fog")] = M({{"color", "#000000"}, {"near", 5}, {"far", 11}});
          });

    for (size_t i = first; i < list.size(); ++i)
        list[i].category = QStringLiteral("PiP/3D Games");
}

} // namespace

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

    addMorePipEffects(add);
    addPip3dEffects(list);
    addPip3dGameEffects(list);
}

bool pip::shot3d(const QString& type, QSize frame, const Params& p, const RenderContext& ctx, retro3d::Shot& out, std::vector<Draw>& whole,
                 std::vector<Draw>& back)
{
    videoEffects(); // (registered)
    const auto it = builds3d().find(type);
    if (it == builds3d().end() || frame.isEmpty())
        return false;
    shot3dOf(it->second, frame, p, ctx, out, whole, back);
    return true;
}
