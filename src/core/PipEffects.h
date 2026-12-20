#pragma once

// PiP effects (PipEffects.cpp): picture-in-picture moves timed in beats. Each frame a PiP effect is a list of copies of
// its event's picture: a part of it (an outline in source pixels) through a transform (perhaps in perspective) into
// the frame, with a border outside it. The CPU draws them with QPainter, the GPU with one shader (GpuCompositor).

#include "core/Effects.h"
#include "core/Retro3D.h"

#include <QPolygonF>
#include <QRectF>
#include <QTransform>
#include <vector>

namespace pip {

// A shape in source pixels: a polygon (up to kMaxPoints corners), an ellipse in `box`, a box with round corners
// (`radius`), or a heart in `box`.
struct Outline {
    enum Kind { Polygon, Ellipse, RoundBox, Heart };
    int kind = Polygon;
    QRectF box;
    double radius = 0;
    QPolygonF points;
    QRectF bounds() const { return kind == Polygon ? points.boundingRect() : box; }
};
inline constexpr int kMaxPoints = 24;

struct Draw {
    QRectF src;             // the picture's part this copy shows from (source pixels)
    QTransform T;           // source pixels -> frame pixels
    Outline outline;        // what of it shows
    double opacity = 1;
    double border = 0;      // frame pixels, outside the outline
    QColor borderColor = Qt::white;
    double shade = 0;       // darkened by this much (a face turned away)
    QColor solid;           // valid: filled with this colour, not the picture (a rope)
    double blur = 0;        // > 0: the picture blurred this much (frame pixels), for the backdrop behind a PiP
};

// The copies PiP effect `type` draws at one frame of size `frame` (the picture where ctx.contentRect says). False: not a PiP
// effect.
bool draws(const QString& type, QSize frame, const Params& p, const RenderContext& ctx, std::vector<Draw>& out);

// The 3D PiPs (PiP/3D), for the GPU renderer: what `type` shows at one frame. The 3D (its layer empty: none yet) is
// drawn over the frame, then that picture through `whole` (the PiP's opacity and Leave) over `back` (its own picture
// blurred behind it, or nothing). False: not a 3D PiP.
bool shot3d(const QString& type, QSize frame, const Params& p, const RenderContext& ctx, retro3d::Shot& out, std::vector<Draw>& whole,
            std::vector<Draw>& back);

} // namespace pip
