#pragma once

#include "core/TempoMap.h"

#include <QWidget>
#include <functional>

class Project;
class TimelineWidget;

// The tempo lane above the timeline's tracks: the project's tempo map (core/TempoMap.h) as a line of BPM over time,
// lined up with the tracks. Double-click to add a point (on a point: type its tempo), drag a point (up and down: its
// tempo; along: its time), right-click a point to ramp it to the next or take it out. Each change is one undo step.
class TempoLane : public QWidget {
    Q_OBJECT
public:
    TempoLane(Project* project, TimelineWidget* timeline, QWidget* parent = nullptr);
    QSize sizeHint() const override { return {400, 48}; }

protected:
    void paintEvent(QPaintEvent*) override;
    void mousePressEvent(QMouseEvent*) override;
    void mouseMoveEvent(QMouseEvent*) override;
    void mouseReleaseEvent(QMouseEvent*) override;
    void mouseDoubleClickEvent(QMouseEvent*) override;
    bool eventFilter(QObject* watched, QEvent* e) override;

private:
    int pointAt(const QPointF& at) const;
    double yForBpm(double bpm) const;
    double bpmForY(double y) const;
    void range(double* lo, double* hi) const;
    const TempoMap& tempo() const; // (the one being dragged, or the project's)
    void edit(const std::function<void(TempoMap&)>& change, const QString& what);

    Project* m_project;
    TimelineWidget* m_timeline;
    int m_drag = -1;    // the point being dragged
    TempoMap m_dragged; // the map as the drag has it (put into the project when it ends)
    QPointF m_dragFrom;
    double m_lo = 60, m_hi = 180; // the BPM range shown while dragging (kept still until the drag ends)
};
