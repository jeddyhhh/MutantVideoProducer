#pragma once
#include <QJsonObject>

class QWidget;

// The 3D editor for a scene3d animation layer: its objects picked and dragged in a view, their settings beside it.
// `scene` is the whole animation (for its bindings), `time` the event time to open at. Returns the edited layer;
// `changed` says whether it was applied (Cancel leaves it as it was).
QJsonObject editScene3d(QWidget* parent, const QJsonObject& layer, const QJsonObject& scene, double duration, double time, bool* changed);
