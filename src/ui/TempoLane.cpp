#include "ui/TempoLane.h"

#include "core/Project.h"
#include "core/TimelineOps.h"
#include "ui/Theme.h"
#include "ui/TimelineWidget.h"

#include <QInputDialog>
#include <QMenu>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <cmath>

namespace {
constexpr int kPad = 6; // above and below the line
}

TempoLane::TempoLane(Project* project, TimelineWidget* timeline, QWidget* parent)
    : QWidget(parent), m_project(project), m_timeline(timeline)
{
    setObjectName(QStringLiteral("tempoLane"));
    setMouseTracking(true);
    setMinimumHeight(48);
    setMaximumHeight(48);
    connect(m_project, &Project::changed, this, qOverload<>(&QWidget::update));
    // (drawn again whenever the timeline is: it scrolls and zooms with it)
    m_timeline->viewport()->installEventFilter(this);
}

bool TempoLane::eventFilter(QObject* watched, QEvent* e)
{
    if (e->type() == QEvent::Paint && isVisible())
        update();
    return QWidget::eventFilter(watched, e);
}

const TempoMap& TempoLane::tempo() const { return m_drag >= 0 ? m_dragged : m_project->timeline().tempo; }

void TempoLane::range(double* lo, double* hi) const
{
    const TempoMap& t = tempo();
    if (m_drag >= 0) {
        *lo = m_lo;
        *hi = m_hi;
        return;
    }
    double a = 1e9, b = 0;
    for (const TempoPoint& p : t.points) {
        a = std::min(a, p.bpm);
        b = std::max(b, p.bpm);
    }
    if (t.points.empty())
        a = b = 120;
    // (at least 40 BPM top to bottom, a little room each side)
    const double mid = (a + b) / 2, half = std::max(20.0, (b - a) / 2 + 8);
    *lo = std::max(20.0, mid - half);
    *hi = std::min(400.0, mid + half);
}

double TempoLane::yForBpm(double bpm) const
{
    double lo, hi;
    range(&lo, &hi);
    return kPad + (height() - 2 * kPad) * (1 - (bpm - lo) / std::max(1.0, hi - lo));
}

double TempoLane::bpmForY(double y) const
{
    double lo, hi;
    range(&lo, &hi);
    return lo + (1 - (y - kPad) / std::max(1.0, double(height() - 2 * kPad))) * (hi - lo);
}

int TempoLane::pointAt(const QPointF& at) const
{
    const TempoMap& t = tempo();
    for (int i = int(t.points.size()) - 1; i >= 0; --i) {
        const QPointF p(m_timeline->xForTime(t.points[size_t(i)].time), yForBpm(t.points[size_t(i)].bpm));
        if (std::abs(p.x() - at.x()) <= 6 && std::abs(p.y() - at.y()) <= 8)
            return i;
    }
    return -1;
}

void TempoLane::edit(const std::function<void(TempoMap&)>& change, const QString& what)
{
    Timeline tl = m_project->timeline();
    const TempoMap before = tl.tempo;
    change(tl.tempo);
    tl.tempo.tidy();
    if (tl.tempo.follow) // (Events Follow Tempo Changes: the events keep their beats)
        ops::followTempo(tl, before, [this](int id) { return m_project->mediaLength(id); });
    if (tl.tempo != m_project->timeline().tempo)
        m_project->applyEdit(tl, what);
}

void TempoLane::paintEvent(QPaintEvent*)
{
    QPainter p(this);
    const theme::Colors& c = theme::c();
    const int head = TimelineWidget::headerWidth();
    p.fillRect(rect(), c.trackBg);
    p.fillRect(QRect(0, 0, head, height()), c.headerBg);
    p.setPen(c.line);
    p.drawLine(0, height() - 1, width(), height() - 1);
    p.drawLine(head - 1, 0, head - 1, height());
    const TempoMap& t = tempo();
    QFont f = font();
    f.setPointSizeF(f.pointSizeF() * 0.9);
    p.setFont(f);
    p.setPen(c.text);
    p.drawText(QRect(8, 0, head - 16, height() / 2 + 4), Qt::AlignLeft | Qt::AlignBottom, tr("Tempo"));
    p.setPen(c.dim);
    const TimeUs cursor = m_timeline->cursorTime();
    p.drawText(QRect(8, height() / 2 + 4, head - 16, height() / 2 - 4), Qt::AlignLeft | Qt::AlignTop,
               t.empty() ? tr("none") : tr("%1 BPM at %2  ·  %3/4").arg(t.bpmAt(cursor), 0, 'f', 1).arg(t.barBeat(cursor)).arg(t.beatsPerBar));
    p.setClipRect(QRect(head, 0, width() - head, height()));
    if (t.empty()) {
        p.setPen(c.dim);
        p.drawText(QRect(head + 10, 0, width() - head - 20, height()), Qt::AlignVCenter | Qt::AlignLeft,
                   tr("No tempo map: double-click here to start one at 120 BPM, or Options > Grid > Tempo Map > Tempo From the Music"));
        return;
    }
    p.setRenderHint(QPainter::Antialiasing);
    // The tempo as a line, sampled across the view (ramps slope, held tempi are flat, a change is a step).
    QPainterPath line;
    for (int x = head; x <= width(); x += 2) {
        const QPointF pt(x, yForBpm(t.bpmAt(m_timeline->timeForX(x))));
        if (x == head)
            line.moveTo(pt);
        else
            line.lineTo(pt);
    }
    QPainterPath fill = line;
    fill.lineTo(width(), height());
    fill.lineTo(head, height());
    fill.closeSubpath();
    QColor wash = c.accent;
    wash.setAlpha(36);
    p.fillPath(fill, wash);
    p.setPen(QPen(c.accent, 1.5));
    p.drawPath(line);
    double labelled = -1e9; // (where the last tempo was written: one too close to it isn't, the square says it)
    for (size_t i = 0; i < t.points.size(); ++i) {
        const TempoPoint& pt = t.points[i];
        const QPointF at(m_timeline->xForTime(pt.time), yForBpm(pt.bpm));
        p.setPen(QPen(c.bright, 1));
        p.setBrush(int(i) == m_drag ? c.bright : c.accent);
        p.drawRect(QRectF(at.x() - 4, at.y() - 4, 8, 8));
        if (at.x() - labelled < 44 && int(i) != m_drag)
            continue;
        labelled = at.x();
        p.setPen(c.text);
        p.drawText(QPointF(at.x() + 7, at.y() < height() / 2 ? at.y() + 14 : at.y() - 5),
                   QStringLiteral("%1%2").arg(pt.bpm, 0, 'f', std::abs(pt.bpm - std::round(pt.bpm)) < 0.05 ? 0 : 1).arg(pt.ramp ? QStringLiteral(" ↗") : QString()));
    }
}

void TempoLane::mousePressEvent(QMouseEvent* e)
{
    const int i = pointAt(e->position());
    if (e->button() == Qt::RightButton) {
        if (i < 0)
            return;
        const TempoPoint pt = m_project->timeline().tempo.points[size_t(i)];
        QMenu menu(this);
        QAction* ramp = menu.addAction(tr("Ramp to the Next Point"));
        ramp->setCheckable(true);
        ramp->setChecked(pt.ramp);
        connect(ramp, &QAction::toggled, this, [this, i](bool on) { edit([i, on](TempoMap& t) { t.points[size_t(i)].ramp = on; }, tr("Tempo Ramp")); });
        menu.addAction(tr("Set Tempo..."), this, [this, i, pt] {
            bool ok = false;
            const double bpm = QInputDialog::getDouble(this, tr("Tempo"), tr("BPM from here"), pt.bpm, 20, 400, 2, &ok);
            if (ok)
                edit([i, bpm](TempoMap& t) { t.points[size_t(i)].bpm = bpm; }, tr("Tempo"));
        });
        QAction* remove = menu.addAction(tr("Delete Point"), this, [this, i] {
            edit([i](TempoMap& t) { t.points.erase(t.points.begin() + i); }, tr("Delete Tempo Point"));
        });
        remove->setEnabled(m_project->timeline().tempo.points.size() > 1);
        menu.exec(e->globalPosition().toPoint());
        return;
    }
    if (e->button() == Qt::LeftButton && i >= 0) {
        m_dragged = m_project->timeline().tempo;
        range(&m_lo, &m_hi);
        m_drag = i;
        m_dragFrom = e->position();
        update();
    }
}

void TempoLane::mouseMoveEvent(QMouseEvent* e)
{
    if (m_drag < 0) {
        setCursor(pointAt(e->position()) >= 0 ? Qt::SizeAllCursor : Qt::ArrowCursor);
        return;
    }
    TempoPoint& pt = m_dragged.points[size_t(m_drag)];
    // Up and down: its tempo (to a tenth; Shift: whole BPM). Along: its time, between its neighbours.
    double bpm = std::clamp(bpmForY(e->position().y()), 20.0, 400.0);
    bpm = e->modifiers() & Qt::ShiftModifier ? std::round(bpm) : std::round(bpm * 10) / 10;
    pt.bpm = bpm;
    if (std::abs(e->position().x() - m_dragFrom.x()) > 3) {
        TimeUs t = std::max<TimeUs>(0, m_timeline->timeForX(e->position().x()));
        const TimeUs gap = kUsPerSecond / 20;
        if (m_drag > 0)
            t = std::max(t, m_dragged.points[size_t(m_drag) - 1].time + gap);
        if (size_t(m_drag) + 1 < m_dragged.points.size())
            t = std::min(t, m_dragged.points[size_t(m_drag) + 1].time - gap);
        pt.time = t;
    }
    update();
    m_timeline->viewport()->update();
}

void TempoLane::mouseReleaseEvent(QMouseEvent*)
{
    if (m_drag < 0)
        return;
    const TempoMap dragged = m_dragged;
    m_drag = -1;
    edit([dragged](TempoMap& t) { t = dragged; }, tr("Tempo"));
    update();
}

void TempoLane::mouseDoubleClickEvent(QMouseEvent* e)
{
    if (e->button() != Qt::LeftButton || e->position().x() < TimelineWidget::headerWidth())
        return;
    if (const int i = pointAt(e->position()); i >= 0) {
        const double was = m_project->timeline().tempo.points[size_t(i)].bpm;
        bool ok = false;
        const double bpm = QInputDialog::getDouble(this, tr("Tempo"), tr("BPM from here"), was, 20, 400, 2, &ok);
        if (ok)
            edit([i, bpm](TempoMap& t) { t.points[size_t(i)].bpm = bpm; }, tr("Tempo"));
        return;
    }
    const TimeUs at = std::max<TimeUs>(0, m_timeline->timeForX(e->position().x()));
    edit([at](TempoMap& t) {
        // (a new point keeps the tempo there, so nothing moves until it's dragged; the first one starts a map at 120)
        bool ramping = false; // (inside a ramp, the new point carries it on: the line keeps its shape)
        for (const TempoPoint& p : t.points)
            if (p.time <= at)
                ramping = p.ramp;
        t.points.push_back({at, t.empty() ? 120.0 : t.bpmAt(at), ramping});
    }, tr("Add Tempo Point"));
}
