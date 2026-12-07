#pragma once

#include "core/Effects.h"

#include <QSizeF>
#include <QTransform>

// Event Pan/Crop: how an event's picture is framed in the output.
// Parameters (all keyframable except the mode, times event-local):
//   cropLeft/Right/Top/Bottom  edges of the source cut away first (0..0.49 of its width/height): bars, a watermark,
//            blurred sides; the framing below then works on what is left
//   mode     0 Fit (letterbox), 1 Fill (crop to fill), 2 Stretch: the cropped picture to the frame
//   centerX/centerY  point of the cropped picture (0..1) shown at the frame centre
//   zoom     1 = whole picture as fitted, 2 = twice as close
//   rotation degrees clockwise, flipH/flipV
const std::vector<ParamDef>& panCropParams();

// True when the map leaves the picture exactly as the default fit.
bool isDefaultPanCrop(const ParamMap& params);

// Maps source display coordinates (0..sourceSize, after SAR and rotation
// metadata) to output canvas pixels.
QTransform panCropTransform(const Params& p, QSizeF sourceSize, QSizeF canvas);

// What is left of the source after the crop edges, in source display coordinates (the whole source when uncropped).
QRectF panCropRect(const Params& p, QSizeF sourceSize);
// True when the crop edges cut anything away (then the picture must be clipped to panCropRect).
bool panCropCrops(const Params& p);
