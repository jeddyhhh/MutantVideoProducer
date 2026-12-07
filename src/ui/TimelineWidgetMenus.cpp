// TimelineWidget: right-click menus.
#include "ui/TimelineWidget.h"
#include "ui/OpenInExplorer.h"
#include "ui/TimelineLayout.h"
#include "core/AudioFinishing.h"
#include "core/YouTubeUpload.h"
#include "core/AudioMixer.h"
#include "core/PanCrop.h"
#include "core/Presets.h"
#include "core/Profiles.h"
#include "core/TimelineOps.h"
#include "engine/MediaCache.h"
#include "ui/EffectsBrowser.h"
#include "ui/AudioLevels.h"
#include "ui/MediaBin.h"
#include "ui/Theme.h"
#include <QClipboard>
#include <QColorDialog>
#include <QSettings>
#include <QContextMenuEvent>
#include <QCursor>
#include <QPixmap>
#include <QInputDialog>
#include <QMenu>
#include <QMessageBox>
#include <QMimeData>
#include <QPainter>
#include <QApplication>
#include <QPainterPath>
#include <QToolTip>
#include <QWheelEvent>
#include <QTemporaryDir>
#include <QScrollBar>
#include <algorithm>
#include <cmath>
#include <limits>
#include <tuple>
#include <utility>

using namespace timeline_layout;

void TimelineWidget::markerMenu(QMenu& menu, QPoint p)
{
    const int id = markerAt(p);
    const TimeUs at = quantize(xToTime(p.x()));
    if (const Marker* m = id ? m_project->timeline().findMarker(id) : nullptr) {
        const bool region = m->isRegion();
        const TimeUs t0 = m->time, t1 = m->end();
        auto go = [this](TimeUs t) {
            setCursorTime(t);
            emit cursorMoved(t);
        };
        menu.addAction(region ? tr("Rename Region...") : tr("Rename Marker..."), this, [this, id] { renameMarker(id); });
        if (region) {
            menu.addAction(tr("Select Region (to loop or render it)"), this, [this, t0, t1] { setRegion(t0, t1); });
            menu.addAction(tr("Go to Region Start"), this, [go, t0] { go(t0); });
            menu.addAction(tr("Go to Region End"), this, [go, t1] { go(t1); });
        } else {
            menu.addAction(tr("Go to Marker"), this, [go, t0] { go(t0); });
        }
        QMenu* colors = menu.addMenu(tr("Colour"));
        for (int i = 0; i < kMarkerColors; ++i) {
            QPixmap swatch(12, 12);
            swatch.fill(markerColor(i));
            QAction* a = colors->addAction(QIcon(swatch), markerColorName(i), this, [this, id, i] {
                Timeline tl = m_project->timeline();
                if (Marker* mm = tl.findMarker(id)) {
                    mm->color = i;
                    m_project->applyEdit(tl, tr("Marker Colour"));
                }
            });
            a->setCheckable(true);
            a->setChecked(m->color == i);
        }
        menu.addSeparator();
        menu.addAction(region ? tr("Delete Region") : tr("Delete Marker"), this, [this, id] { removeMarker(id); });
        menu.addSeparator();
    }
    menu.addAction(tr("Insert Marker Here"), this, [this, at] { addMarker(at); });
    if (m_project->timeline().tempo.active()) { // (on a marker: at it)
        const Marker* m = id ? m_project->timeline().findMarker(id) : nullptr;
        Timeline tl = m_project->timeline();
        const bool moves = tl.tempo.barStartsAt(m ? m->time : at);
        QAction* bar = menu.addAction(tr("A Bar Starts Here (Its Downbeat)"), this, [this, tl] { m_project->applyEdit(tl, tr("A Bar Starts Here")); });
        bar->setObjectName(QStringLiteral("barStartsHere"));
        bar->setEnabled(moves);
        bar->setToolTip(tr("The tempo map's bars counted from here: the beat nearest is a 1. The beats and the tempo don't move"));
    }
    menu.addAction(tr("Insert Region from Time Selection\tR"), this, [this] { addRegionFromSelection(); })->setEnabled(hasRegion());
    if (!m_project->timeline().markers.empty())
        menu.addAction(tr("Delete All Markers and Regions"), this, [this] {
            Timeline tl = m_project->timeline();
            tl.markers.clear();
            m_project->applyEdit(tl, tr("Delete All Markers"));
        });
}

QString TimelineWidget::clockStyleName(int style)
{
    switch (style) {
    case ClockSegment: return tr("7-Segment");
    case ClockDotMatrix: return tr("Dot Matrix");
    case ClockMono: return tr("Monospace");
    case ClockTypewriter: return tr("Typewriter");
    case ClockCondensed: return tr("Condensed");
    default: return tr("Standard");
    }
}

void TimelineWidget::setClockStyle(int style)
{
    m_clockStyle = (style % ClockStyles + ClockStyles) % ClockStyles;
    QSettings().setValue(Profiles::instance().settingsKey(QStringLiteral("timeline/clockStyle")), m_clockStyle);
    viewport()->update(0, 0, kHeaderWidth, kTopH);
}

void TimelineWidget::setClockColor(const QColor& color)
{
    m_clockColor = color;
    QSettings().setValue(Profiles::instance().settingsKey(QStringLiteral("timeline/clockColor")), color.isValid() ? color.name() : QString());
    viewport()->update(0, 0, kHeaderWidth, kTopH);
}

void TimelineWidget::contextMenuEvent(QContextMenuEvent* e)
{
    const QPoint p = e->pos();
    QMenu menu(this);
    menu.setToolTipsVisible(true);
    if (p.x() < kHeaderWidth && p.y() < kTopH) {
        // The timecode: its colour, and its font.
        static const std::pair<const char*, QColor> colours[] = {
            {QT_TR_NOOP("Theme Colour"), QColor()},     {QT_TR_NOOP("Neon Green"), QColor(0x39ff14)}, {QT_TR_NOOP("Amber"), QColor(0xffb000)},
            {QT_TR_NOOP("LED Red"), QColor(0xff2a2a)},  {QT_TR_NOOP("Ice Blue"), QColor(0x6fd8ff)},   {QT_TR_NOOP("Hot Pink"), QColor(0xff3fbf)},
            {QT_TR_NOOP("Tube Cyan"), QColor(0x2af5d0)}, {QT_TR_NOOP("White"), QColor(0xffffff)}};
        bool known = false;
        for (const auto& [name, colour] : colours) {
            QAction* a = menu.addAction(tr(name), this, [this, colour] { setClockColor(colour); });
            a->setCheckable(true);
            a->setChecked(colour == m_clockColor);
            known = known || colour == m_clockColor;
        }
        QAction* custom = menu.addAction(tr("Custom Colour..."), this, [this] {
            const QColor c = QColorDialog::getColor(m_clockColor.isValid() ? m_clockColor : theme::c().timecode, this, tr("Timecode Colour"));
            if (c.isValid())
                setClockColor(c);
        });
        custom->setCheckable(true);
        custom->setChecked(!known);
        menu.addSeparator();
        QMenu* fonts = menu.addMenu(tr("Font"));
        for (int s = 0; s < ClockStyles; ++s) {
            QAction* a = fonts->addAction(clockStyleName(s), this, [this, s] { setClockStyle(s); });
            a->setCheckable(true);
            a->setChecked(s == m_clockStyle);
        }
        menu.exec(e->globalPos());
        return;
    }
    if (p.x() < kHeaderWidth && p.y() >= kTopH) {
        const int ti = trackAt(p.y());
        // (by the track's id: while the menu is open an edit, a job's, can add or remove tracks above it)
        const int trackId = ti >= 0 ? m_project->timeline().tracks[size_t(ti)].id : 0;
        auto now = [this, trackId] { return m_project->timeline().trackIndex(trackId); };
        menu.addAction(tr("Insert Video Track"), this, [this] { insertTrack(TrackType::Video); });
        menu.addAction(tr("Insert Audio Track"), this, [this] { insertTrack(TrackType::Audio); });
        if (ti >= 0) {
            m_selectedTrack = ti;
            const Track& trk = m_project->timeline().tracks[size_t(ti)];
            menu.addSeparator();
            auto envAction = [&](const QString& label, EnvelopeKind k) {
                QAction* a = menu.addAction(label, this, [this, k, now] {
                    m_selectedTrack = now();
                    toggleEnvelope(k);
                });
                a->setCheckable(true);
                a->setChecked(trk.envelope(k)->active);
            };
            if (trk.type == TrackType::Audio) {
                envAction(tr("Volume Envelope\tV"), EnvelopeKind::Volume);
                envAction(tr("Pan Envelope\tP"), EnvelopeKind::Pan);
                menu.addAction(tr("Track Listing for YouTube..."), this, [this, now] {
                    const QString listing = upload::trackListing(*m_project, now());
                    if (listing.isEmpty()) {
                        emit message(tr("This track has no events to list."));
                        return;
                    }
                    bool ok = false;
                    const QString text = QInputDialog::getMultiLineText(
                        this, tr("Track Listing"), tr("Each event on this track with its start time. Edit the names, then OK copies the list."),
                        listing, &ok);
                    if (ok) {
                        QApplication::clipboard()->setText(text);
                        emit message(tr("Track listing copied for the video description."));
                    }
                });
                QMenu* duck = menu.addMenu(tr("Auto Duck Under"));
                duck->setToolTipsVisible(true);
                const float amount = trk.duckAmount;
                QAction* off = duck->addAction(tr("Off"), this, [this, now, amount] { setTrackDuck(now(), 0, amount); });
                off->setCheckable(true);
                off->setChecked(trk.duckUnder == 0);
                for (const Track& other : m_project->timeline().tracks)
                    if (other.type == TrackType::Audio && other.id != trk.id) {
                        QAction* a = duck->addAction(other.name.isEmpty() ? tr("Audio") : other.name, this,
                                                     [this, now, id = other.id, amount] { setTrackDuck(now(), id, amount); });
                        a->setToolTip(tr("Turn this track down while that one has sound (e.g. music under a voice)"));
                        a->setCheckable(true);
                        a->setChecked(trk.duckUnder == other.id);
                    }
                duck->addSeparator();
                QMenu* by = duck->addMenu(tr("Duck By"));
                for (float db : {-6.0f, -9.0f, -12.0f, -18.0f, -24.0f, -36.0f}) {
                    QAction* a = by->addAction(tr("%1 dB").arg(double(db)), this, [this, now, db, under = trk.duckUnder] { setTrackDuck(now(), under, db); });
                    a->setCheckable(true);
                    a->setChecked(std::abs(trk.duckAmount - db) < 0.01f);
                }
            } else {
                envAction(tr("Composite Level Envelope\tV"), EnvelopeKind::Composite);
            }
            menu.addSeparator();
        }
        if (ti >= 0) {
            const Track& tr0 = m_project->timeline().tracks[ti];
            menu.addAction(tr0.type == TrackType::Image ? tr("Image Track FX...")
                         : isVisualTrack(tr0.type) ? tr("Video Track FX...") : tr("Audio Track FX..."), this,
                           [this, trackId] { emit trackEffectsRequested(trackId); });
            if (isVisualTrack(tr0.type))
                addCompositingMenus(&menu, ti);
            menu.addSeparator();
            QAction* lock = menu.addAction(tr("Lock Track"), this, [this, now] { toggleTrackLock(now()); });
            lock->setCheckable(true);
            lock->setChecked(tr0.locked);
            lock->setToolTip(tr("Protect its events from edits: they can't be selected, moved or dropped onto, and ripples leave them in place"));
            const int n = int(m_project->timeline().tracks.size());
            menu.addAction(tr("Move Track Up"), this, [this, now] { if (const int i = now(); i >= 0) moveTrack(i, i - 1); })->setEnabled(ti > 0);
            menu.addAction(tr("Move Track Down"), this, [this, now] { if (const int i = now(); i >= 0) moveTrack(i, i + 1); })->setEnabled(ti + 1 < n);
        }
        if (ti >= 0) {
            menu.addSeparator();
            menu.addAction(tr("Delete Track"), this, [this, trackId] {
                Timeline tl = m_project->timeline();
                const int ti = tl.trackIndex(trackId);
                if (ti < 0)
                    return;
                ops::removeTrack(tl, ti);
                m_project->applyEdit(tl, tr("Delete Track"));
            });
        }
    } else if (p.x() >= kHeaderWidth && p.y() < kRegionBarH) {
        // The time selection bar.
        if (m_loopAction)
            menu.addAction(m_loopAction);
        menu.addAction(tr("Clear Time Selection"), this, [this] { setRegion(0, 0); })->setEnabled(hasRegion());
    } else if (p.x() >= kHeaderWidth && p.y() >= kRegionBarH && p.y() < kRulerTop) {
        markerMenu(menu, p);
    } else if (overRuler(p)) {
        // The ruler, where the hits show.
        menu.addAction(tr("Find Hits (Kick, Snare, Hi-Hat)"), this, [this] { emit hitsRequested(); });
        menu.addAction(tr("Clear Hits"), this, [this] {
            Timeline tl = m_project->timeline();
            tl.hits = {};
            m_project->applyEdit(tl, tr("Clear Hits"));
        })->setEnabled(!m_project->timeline().hits.empty());
        QAction* onBeat = menu.addAction(tr("Hits on the Beat"), this, [this](bool on) { setHitsOnBeat(on); });
        onBeat->setCheckable(true);
        onBeat->setChecked(m_project->timeline().hits.onBeat);
        onBeat->setEnabled(!m_project->timeline().hits.empty() && m_project->timeline().tempo.active());
        onBeat->setToolTip(tr("Hits within 35 ms of the tempo map's 16ths or triplets sit exactly on them; off: where they were heard"));
    } else if (const EnvHit eh = p.y() >= kTopH ? envelopeHit(p) : EnvHit{}; eh.track >= 0) {
        envelopeMenu(menu, eh);
    } else if (p.y() >= kTopH) {
        const Hit hit = hitTest(p);
        if (hit.clipId) {
            // The event's menu: the everyday commands, then the rest in submenus (Edit, Effects, Audio, Transitions
            // and Fades, Speed) so it opens short.
            const Timeline& ctl = m_project->timeline();
            const int cid = hit.clipId;
            const Clip* hc = ctl.findClip(cid);
            const Track& ht = ctl.tracks[size_t(hit.track)];
            const int tid = ht.id;
            const bool audio = ht.type == TrackType::Audio, visual = isVisualTrack(ht.type);
            const auto media = hc && !hc->isGenerated() ? m_project->mediaItem(hc->mediaId) : nullptr;
            if (media && !media->info.ok()) {
                const int mid = hc->mediaId;
                menu.addAction(tr("Relink Media..."), this, [this, mid] { emit relinkRequested(mid); });
                menu.addSeparator();
            }
            menu.addAction(tr("Split at Cursor\tS"), this, &TimelineWidget::splitAtCursor);
            menu.addAction(tr("Cut\tCtrl+X"), this, &TimelineWidget::cutSelection);
            menu.addAction(tr("Copy\tCtrl+C"), this, &TimelineWidget::copySelection);
            menu.addAction(tr("Delete\tDel"), this, [this] { deleteSelection(false); });
            menu.addAction(tr("Ripple Delete\tCtrl+Del"), this, [this] { deleteSelection(true); });
            menu.addSeparator();

            // ---- Edit ----
            QMenu* edit = menu.addMenu(tr("Edit"));
            edit->setToolTipsVisible(true);
            edit->addAction(tr("Paste Event Attributes\tCtrl+Shift+V"), this, [this] { pasteAttributes(ops::AttrAll); })
                ->setEnabled(canPasteAttributes());
            edit->addAction(tr("Selectively Paste Event Attributes..."), this, &TimelineWidget::selectivelyPasteAttributes)
                ->setEnabled(canPasteAttributes());
            if (hc && !hc->isGenerated() && !hc->isSequence())
                edit->addAction(tr("Replace Media..."), this, [this] { emit replaceMediaRequested(); })
                    ->setToolTip(tr("Show another file in this event, keeping its place, trims and effects (the file selected in "
                                    "Project Media, or one you choose)"));
            if (visual && hc && hc->isGenerated())
                edit->addAction(tr("Edit Generated Media..."), this, [this, cid] { emit generatorRequested(cid); });
            edit->addSeparator();
            {
                // Grouped events (a video file's picture and sound) move, trim,
                // fade and get transitions together; ungroup to edit them apart.
                bool hasVideo = false, hasAudio = false;
                for (int id : ops::expandToGroups(ctl, {cid})) {
                    int gti = -1;
                    if (ctl.findClip(id, &gti))
                        (isVisualTrack(ctl.tracks[size_t(gti)].type) ? hasVideo : hasAudio) = true;
                }
                if (hc && hc->groupId)
                    edit->addAction(hasVideo && hasAudio ? tr("Ungroup Video and Audio\tU") : tr("Ungroup\tU"), this,
                                    &TimelineWidget::ungroupSelection);
                edit->addAction(tr("Group Selected Events\tG"), this, &TimelineWidget::groupSelection)->setEnabled(m_selection.size() > 1);
            }
            edit->addAction(tr("Mute / Unmute Event"), this, &TimelineWidget::toggleMuteSelection);
            {
                // A colour label on the selected events (and their groups).
                QMenu* labels = edit->addMenu(tr("Colour Label"));
                for (int l = 0; l <= kClipLabels; ++l) {
                    QPixmap swatch(12, 12);
                    swatch.fill(l ? clipLabelColor(l) : Qt::transparent);
                    QAction* a = labels->addAction(l ? QIcon(swatch) : QIcon(), l ? clipLabelName(l) : tr("None"), this, [this, l] { setLabelOnSelection(l); });
                    a->setCheckable(true);
                    a->setChecked(hc && hc->label == l);
                }
            }
            edit->addAction(tr("Reset Event Level"), this, [this] {
                Timeline tl = m_project->timeline();
                for (int id : m_selection)
                    if (Clip* c = tl.findClip(id))
                        c->gain = 1.0f;
                m_project->applyEdit(tl, tr("Reset Event Level"));
            });

            // ---- Effects ----
            QMenu* fx = menu.addMenu(tr("Effects"));
            fx->setToolTipsVisible(true);
            if (audio) {
                fx->addAction(tr("Audio Event FX..."), this, [this, cid] { emit clipEffectsRequested(cid); });
                fx->addAction(tr("Audio Track FX (whole track)..."), this, [this, tid] { emit trackEffectsRequested(tid); });
                fx->addAction(tr("Normalize"), this, &TimelineWidget::normalizeSelection);
            }
            if (visual) {
                fx->addAction(tr("Video Event FX..."), this, [this, cid] { emit clipEffectsRequested(cid); });
                fx->addAction(tr("Video Track FX (whole track)..."), this, [this, tid] { emit trackEffectsRequested(tid); });
                fx->addAction(tr("Event Pan/Crop..."), this, [this, cid] { emit panCropRequested(cid); });
                if (hc && !hc->isGenerated()) {
                    fx->addSeparator();
                    fx->addAction(hc->stabilize > 0 ? tr("Stabilize (on)...") : tr("Stabilize..."), this, [this, cid] { emit stabilizeRequested(cid); });
                    QMenu* noise = fx->addMenu(hc->denoise > 0 ? tr("Reduce Noise (on)") : tr("Reduce Noise"));
                    noise->setToolTipsVisible(true);
                    static const std::pair<const char*, double> amounts[] = {
                        {QT_TR_NOOP("Off"), 0.0}, {QT_TR_NOOP("Light"), 0.35}, {QT_TR_NOOP("Medium"), 0.65}, {QT_TR_NOOP("Strong"), 1.0}};
                    for (const auto& [name, amount] : amounts) {
                        QAction* a = noise->addAction(tr(name), this, [this, amount] { setDenoise(amount); });
                        a->setCheckable(true);
                        a->setChecked(std::abs(hc->denoise - amount) < 0.01);
                        a->setToolTip(tr("Takes the grain out of dark or phone footage, by comparing each frame with the ones either side "
                                         "(slower to preview: Render Selection to New Track plays it smoothly)"));
                    }
                    fx->addAction(tr("Match Colour to the Cursor Frame"), this, [this] { emit matchColourRequested(); })
                        ->setToolTip(tr("Gives the selected events the colours of the shot under the cursor"));
                    fx->addAction(tr("Auto Colour"), this, [this] { emit autoColourRequested(); })
                        ->setToolTip(tr("Stretches the selected events' darkest and brightest parts to black and white and makes "
                                        "what should be grey grey (a White Balance effect on each, to adjust)"));
                }
            }

            // ---- Audio (an audio event's tools) ----
            if (audio) {
                QMenu* tools = menu.addMenu(tr("Audio"));
                tools->setToolTipsVisible(true);
                tools->addAction(tr("Tempo From This Music"), this, [this, cid] { emit tempoFromEventRequested(cid); })
                    ->setToolTip(tr("The project's tempo map from this event's beat: bar 1 on its first beat, a new tempo wherever "
                                    "it speeds up or slows down"));
                tools->addAction(tr("Detect Beats (Markers)..."), this, [this] { emit beatsRequested(); });
                tools->addAction(tr("Find Hits (Kick, Snare, Hi-Hat)"), this, [this] { emit hitsRequested(); });
                tools->addAction(tr("Spectrogram..."), this, [this, cid] { emit spectrogramRequested(cid); })
                    ->setToolTip(tr("The event's sound as a picture: hum shows as flat lines, clicks as thin upright ones"));
                tools->addAction(tr("Separate Stems..."), this, [this, cid] { emit stemsRequested(cid); })
                    ->setToolTip(tr("Split the sound into voice and background, or vocals, drums, bass and other, each on its own "
                                    "track under it (the Stem Separation engine, Tools > AI Components)"));
            }

            // ---- Transitions and fades ----
            QMenu* ends = menu.addMenu(visual ? tr("Transitions && Fades") : tr("Fades"));
            ends->setToolTipsVisible(true);
            if (visual && hc) {
                const size_t vi = size_t(hc - ht.clips.data());
                bool anyTransition = false;
                for (bool in : {true, false}) {
                    const EndTransition end = endTransition(ht, vi, in);
                    anyTransition |= end.spec != nullptr;
                    const QString current = end.spec ? endTransitionName(end, in) : tr("none");
                    QMenu* sub = ends->addMenu((in ? tr("Transition In (%1)") : tr("Transition Out (%1)")).arg(current));
                    QAction* none = sub->addAction(tr("None (hard cut)"), this, [this, cid, in] { removeTransitionAt(cid, in); });
                    none->setCheckable(true);
                    none->setChecked(!end.spec);
                    sub->addSeparator();
                    const QString type = end.spec ? (end.spec->isPlainFade() ? QStringLiteral("dissolve") : end.spec->type) : QString();
                    for (const TransitionDef& t : transitions()) {
                        QAction* a = sub->addAction(t.name, this, [this, cid, in, id = t.id] {
                            Timeline tl = m_project->timeline();
                            const auto [holder, isIn] = setTransition(tl, cid, in, id);
                            m_project->applyEdit(tl, tr("Set Transition"));
                            if (holder)
                                emit transitionRequested(holder, isIn);
                        });
                        a->setCheckable(true);
                        a->setChecked(t.id == type);
                    }
                    sub->addSeparator();
                    const int holder = end.holder;
                    const bool holderIn = end.holderIn;
                    sub->addAction(tr("Properties..."), this, [this, holder, holderIn] { emit transitionRequested(holder, holderIn); })
                        ->setEnabled(end.spec != nullptr);
                }
                ends->addAction(tr("Remove Transitions (both ends)"), this, &TimelineWidget::removeTransitionsFromSelection)
                    ->setEnabled(anyTransition || m_selection.size() > 1);
                ends->addSeparator();
            }
            if (hc) {
                for (bool in : {true, false}) {
                    QMenu* curves = ends->addMenu(in ? tr("Fade In Curve") : tr("Fade Out Curve"));
                    const int now = in ? hc->fadeInCurve : hc->fadeOutCurve;
                    for (int k = 0; k < kFadeCurves; ++k) {
                        QAction* a = curves->addAction(tr(qPrintable(fadeCurveName(k))), this, [this, in, k] { setFadeCurveOnSelection(in, k); });
                        a->setCheckable(true);
                        a->setChecked(now == k);
                    }
                    curves->setToolTip(tr("Constant Power keeps the loudness even through an audio crossfade"));
                }
            }
            ends->addAction(tr("Remove Fades"), this, [this] {
                Timeline tl = m_project->timeline();
                for (int id : m_selection)
                    if (Clip* c = tl.findClip(id))
                        c->fadeIn = c->fadeOut = 0;
                m_project->applyEdit(tl, tr("Remove Fades"));
            });
            if (audio)
                ends->addAction(tr("Remove Fades / Transitions (both ends)"), this, &TimelineWidget::removeTransitionsFromSelection);

            // ---- Speed ----
            QMenu* speed = menu.addMenu(tr("Speed"));
            {
                QMenu* speedMenu = speed->addMenu(tr("Playback Speed"));
                for (double sp : {0.25, 0.5, 0.75, 1.0, 1.5, 2.0, 4.0, 8.0})
                    speedMenu->addAction(QStringLiteral("%1%").arg(sp * 100), this, [this, sp] { setSpeedOnSelection(sp); });
                speedMenu->addSeparator();
                speedMenu->addAction(tr("Custom..."), this, [this, cid] { emit propertiesRequested(cid); });
            }
            speed->addAction(tr("Reverse"), this, &TimelineWidget::toggleReverseOnSelection);
            if (hc && !hc->isGenerated()) {
                QMenu* rampMenu = speed->addMenu(tr("Speed Ramp"));
                QAction* va = rampMenu->addAction(tr("Velocity Envelope\tShift+V"), this, &TimelineWidget::toggleVelocityEnvelope);
                va->setCheckable(true);
                va->setChecked(hc->hasRamp());
                rampMenu->addSeparator();
                for (auto preset : {ops::RampPreset::SpeedUp, ops::RampPreset::SlowDown, ops::RampPreset::SlowMiddle,
                                    ops::RampPreset::FastMiddle, ops::RampPreset::FreezeMiddle})
                    rampMenu->addAction(ops::rampPresetName(preset), this, [this, preset] { applyRampPresetToSelection(preset); });
            }
            if (visual)
                speed->addAction(tr("Freeze Frame at Cursor (2 s)\tShift+F"), this, [this] { insertFreezeFrame(2 * kUsPerSecond); });

            menu.addSeparator();
            addOpenInExplorer(menu, media ? media->path : QString());
            menu.addAction(tr("Event Properties..."), this, [this, cid] { emit propertiesRequested(cid); });
            menu.addAction(tr("Media Properties..."), this, [this, cid] {
                if (const Clip* c = m_project->timeline().findClip(cid))
                    if (auto m = m_project->mediaItem(c->mediaId))
                        QMessageBox::information(this, tr("Media Properties"), m->info.summary());
            });
        } else {
            QAction* pasteAct = menu.addAction(tr("Paste\tCtrl+V"), this, &TimelineWidget::paste);
            pasteAct->setEnabled(!m_clipboard.empty());
            menu.addSeparator();
            const TimeUs at = quantize(xToTime(p.x()));
            menu.addAction(tr("Insert Marker Here"), this, [this, at] { addMarker(at); });
            menu.addAction(tr("Insert Video Track"), this, [this] { insertTrack(TrackType::Video); });
            menu.addAction(tr("Insert Audio Track"), this, [this] { insertTrack(TrackType::Audio); });
            menu.addAction(tr("Select All\tCtrl+A"), this, &TimelineWidget::selectAll);
        }
    } else {
        return;
    }
    menu.exec(e->globalPos());
}

void TimelineWidget::envelopeMenu(QMenu& menu, const EnvHit& hit)
{
    const EnvelopeKind k = hit.kind;
    auto edit = [this, hit](const QString& label, std::function<void(Envelope&)> fn) {
        Timeline tl = m_project->timeline();
        if (Envelope* e = findEnvelope(tl, hit)) {
            fn(*e);
            if (hit.clipId)
                ops::syncGroupRamps(tl, hit.clipId);
            m_project->applyEdit(tl, label);
        }
    };
    const Envelope* current = findEnvelope(m_project->timeline(), hit);
    if (!current)
        return;
    if (hit.point >= 0 && hit.point < int(current->points.size())) {
        const int i = hit.point;
        menu.addAction(tr("Delete Point"), this, [edit, i] {
            edit(QObject::tr("Delete Envelope Point"), [i](Envelope& e) {
                if (i < int(e.points.size())) {
                    // Keep the level the line had there when it was the only point.
                    if (e.points.size() == 1)
                        e.value = e.points.front().value;
                    e.points.erase(e.points.begin() + i);
                }
            });
        });
        QMenu* curve = menu.addMenu(tr("Curve to Next Point"));
        const Keyframe::Interp interpNow = current->points[size_t(i)].interp;
        for (int n = 0; n < kKeyInterps; ++n) {
            const auto interp = Keyframe::Interp(n);
            if (interp == Keyframe::Interp::Bezier) // (its handles are drawn in the Keyframe Editor only)
                continue;
            QAction* a = curve->addAction(keyInterpName(interp), this, [edit, i, interp] {
                edit(QObject::tr("Envelope Curve"), [i, interp](Envelope& e) {
                    if (i < int(e.points.size()))
                        e.points[size_t(i)].interp = interp;
                });
            });
            a->setCheckable(true);
            a->setChecked(interp == interpNow);
        }
        menu.addSeparator();
    }
    if (hit.clipId) {
        menu.addAction(tr("Reset to 100%"), this, [edit] {
            edit(QObject::tr("Reset Speed Ramp"), [](Envelope& e) {
                e.points.clear();
                e.value = 1.0;
            });
        });
        QMenu* presets = menu.addMenu(tr("Speed Ramp Presets"));
        for (auto preset : {ops::RampPreset::SpeedUp, ops::RampPreset::SlowDown, ops::RampPreset::SlowMiddle,
                            ops::RampPreset::FastMiddle, ops::RampPreset::FreezeMiddle})
            presets->addAction(ops::rampPresetName(preset), this, [this, preset] { applyRampPresetToSelection(preset); });
        menu.addAction(tr("Remove Speed Ramp"), this, [edit] {
            edit(QObject::tr("Remove Speed Ramp"), [](Envelope& e) { e = Envelope{false, 1.0, {}}; });
        });
        return;
    }
    menu.addAction(tr("Reset Envelope (remove all points)"), this, [edit, k] {
        edit(QObject::tr("Reset Envelope"), [k](Envelope& e) {
            e.points.clear();
            e.value = k == EnvelopeKind::Pan ? 0.0 : 1.0;
        });
    });
    menu.addAction(tr("Hide Envelope"), this, [edit] { edit(QObject::tr("Hide Envelope"), [](Envelope& e) { e.active = false; }); });
}
