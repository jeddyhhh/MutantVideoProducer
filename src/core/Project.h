#pragma once

#include "core/LiveSequence.h"
#include "core/Effects.h"
#include "core/Generators.h"
#include "core/MediaInfo.h"
#include "core/TempoMap.h"
#include "core/MusicHits.h"
#include "core/Time.h"

#include <QColor>
#include <QJsonArray>
#include <QObject>
#include <QSize>
#include <QString>
#include <QUndoStack>
#include "core/CowVector.h"
#include <functional>
#include <algorithm>
#include <array>
#include <map>
#include <memory>
#include <vector>

enum class TrackType { Video, Audio, Image };

inline bool isVisualTrack(TrackType type) { return type == TrackType::Video || type == TrackType::Image; }
inline bool sameTrackEffectKind(TrackType a, TrackType b) { return isVisualTrack(a) == isVisualTrack(b); }
inline QString trackTypeName(TrackType type)
{
    return type == TrackType::Image ? QStringLiteral("image")
         : type == TrackType::Audio ? QStringLiteral("audio") : QStringLiteral("video");
}

// Automation line ("envelope"): points in timeline time for track
// envelopes, event-local time for an event's velocity envelope.
// Inactive envelopes are hidden and have no effect.
struct Envelope {
    bool active = false;
    double value = 0.0;            // level when there are no points
    std::vector<Keyframe> points;  // sorted by time; Keyframe::interp = curve to the next point

    double at(TimeUs t) const;
    // Area under the line from 0 to t (us x value); negative for t < 0.
    double integral(double t) const;
    // Largest integral(x) for x in [0, t] (>= 0).
    double maxIntegral(double t) const;
    bool operator==(const Envelope&) const = default;
};

enum class EnvelopeKind { Volume, Pan, Composite, Velocity };

// Speed ramp (velocity envelope) values: -100% (backwards) .. 1000%.
constexpr double kMinVelocity = -1.0;
constexpr double kMaxVelocity = 10.0;

// Shape of a fade (or crossfade / transition progress), 0..1 -> 0..1.
enum class FadeCurve { Linear, Smooth, Fast, Slow, ConstantPower };
inline constexpr int kFadeCurves = 5;
double fadeShape(int curve, double x);
QString fadeCurveName(int curve);

struct Timeline;
// Immutable nested content: timeline copies and undo states share it safely.
struct NestedTimeline {
    std::shared_ptr<const Timeline> value;
    bool operator==(const NestedTimeline& other) const;
};

// A media event placed on a track (an "event").
// Colour labels for events (to sort an edit by eye: interviews, B-roll, music...), the same in every theme.
inline constexpr int kClipLabels = 8;
inline QColor clipLabelColor(int label)
{
    static const QRgb colours[kClipLabels] = {0xd94848, 0xe8892c, 0xd8c13a, 0x4fae4f, 0x2fa8a0, 0x3f7fe0, 0x8a5ad8, 0xd65aa6};
    return label >= 1 && label <= kClipLabels ? QColor(colours[label - 1]) : QColor();
}
QString clipLabelName(int label); // "Red", "Orange"...

struct Clip {
    int id = 0;
    int mediaId = 0;
    int streamIndex = -1;    // container stream used by this clip
    TimeUs start = 0;        // position on the timeline
    TimeUs length = 0;
    TimeUs sourceIn = 0;     // offset into the media
    TimeUs fadeIn = 0;
    TimeUs fadeOut = 0;
    int fadeInCurve = 0;     // FadeCurve of the fade in (also the crossfade into this event)
    int fadeOutCurve = 0;    // FadeCurve of the fade out (also the crossfade out of it)
    float gain = 1.0f;       // video: opacity, audio: linear volume
    int groupId = 0;         // 0 = not grouped
    bool muted = false;
    QString name;
    int label = 0;                // colour label on the timeline: 1..kClipLabels (clipLabelColor), 0 = none
    EffectChain effects;          // event FX, video or audio (keyframe times are event-local)
    TransitionSpec transitionIn;  // used over the fade-in / overlap with the previous event
    TransitionSpec transitionOut; // used over the fade-out when nothing overlaps
    GeneratorSpec generator;      // generated media (text, solid colour...); mediaId is 0
    ParamMap panCrop;             // Event Pan/Crop (see PanCrop.h); empty = default fit
    double speed = 1.0;           // playback rate (0.05 .. 20)
    bool reverse = false;         // play the source span backwards
    bool preservePitch = true;    // audio: time-stretch instead of tape-style pitch change
    bool frameBlend = false;      // video: blend neighbouring frames (smooth slow motion)
    bool opticalFlow = false;     // video: make in-between frames by following the motion (smoother still; see OpticalFlow.h)
    double stabilize = 0;         // video: shake smoothed over this many seconds (0 = off; see Stabilizer.h)
    bool stabilizeZoom = true;    // zoom in to hide the edges the correction moves into view
    double denoise = 0;           // video: noise reduction, 0 (off) .. 1 (strong; see flow::denoise)
    TimeUs loopLength = 0;        // > 0: the file repeats every loopLength (the event runs on past its end)
    TimeUs generatorSpan = 0;     // generated: how long the whole picture runs (a piece of a split one keeps it; 0 = sourceIn + length)
    Envelope velocity{false, 1.0, {}}; // speed ramp: rate multiplier over event-local time
                                       // (kMinVelocity .. kMaxVelocity), on top of `speed`

    NestedTimeline sequence;
    QJsonObject narration; // original script, alternate takes and caption ownership
    bool isSequence() const { return bool(sequence.value); }

    bool isGenerated() const { return !generator.isEmpty(); }
    // Generated: its picture's own time at timeline time t (from where its in-point is) and how long the picture runs, so a
    // piece of a split title, roll or scene carries on where the whole one was.
    TimeUs generatedTime(TimeUs t) const { return t - start + sourceIn; }
    TimeUs generatedLength() const { return generatorSpan > 0 ? generatorSpan : sourceIn + length; }
    bool hasRamp() const { return velocity.active; }
    // Playback rate at event-local time (negative plays backwards).
    double rateAt(TimeUs local) const { return speed * (velocity.active ? velocity.at(local) : 1.0); }
    // Media advanced from the event start to event-local time `local` (us,
    // before reverse; may be negative with a backwards ramp or local < 0).
    double rampOffset(double local) const { return speed * (velocity.active ? velocity.integral(local) : local); }
    // Length of media this event uses.
    TimeUs sourceSpan() const;
    // Media time shown at timeline time t (speed, ramp and direction applied;
    // a looping event's time wrapped back into the file).
    TimeUs sourceTimeAt(TimeUs t) const;
    // Looping: whether the event uses more than one pass through its file.
    bool loops() const { return loopLength > 0 && sourceIn + sourceSpan() > loopLength; }

    TimeUs end() const { return start + length; }
    bool operator==(const Clip&) const = default;
};

struct Track {
    int id = 0;
    TrackType type = TrackType::Video;
    QString name;
    bool muted = false;
    bool solo = false;
    bool locked = false;     // its events can't be selected or edited in the timeline, and ripples pass it by
    float level = 1.0f;      // video: composite opacity, audio: linear volume (0..2)
    float pan = 0.0f;        // audio only, -1..1
    CowVector<Clip> clips;   // sorted by start; shared between copies of the timeline until changed (CowVector.h)
    EffectChain effects;     // track FX, video or audio (timeline-time keyframes)
    Envelope volume{false, 1.0, {}};    // audio: linear gain multiplier (0 .. 2 = +6 dB)
    Envelope panEnvelope{false, 0.0, {}}; // audio: -1 (left) .. 1 (right), added to the pan slider
    Envelope composite{false, 1.0, {}}; // video: opacity multiplier 0 .. 1
    int blend = 0;           // video: compositing mode over the tracks below (BlendMode)
    int matte = 0;           // video: a track matte (TrackMatte) for the track below: not drawn, it decides where that one shows
    // Audio: auto ducking. While the track with id duckUnder (e.g. a voice)
    // has sound, this one (e.g. music) is turned down by duckAmount dB.
    int duckUnder = 0;
    float duckAmount = -12.0f;

    Envelope* envelope(EnvelopeKind k) { return k == EnvelopeKind::Volume ? &volume : (k == EnvelopeKind::Pan ? &panEnvelope : &composite); }
    const Envelope* envelope(EnvelopeKind k) const { return const_cast<Track*>(this)->envelope(k); }
    // Effective values at timeline time t (track control x envelope).
    double gainAt(TimeUs t) const { return double(level) * (volume.active ? std::max(0.0, volume.at(t)) : 1.0); }
    double panAt(TimeUs t) const { return std::clamp(double(panEnvelope.active ? panEnvelope.at(t) : 0.0) + double(pan), -1.0, 1.0); }
    double compositeAt(TimeUs t) const { return double(level) * (composite.active ? std::clamp(composite.at(t), 0.0, 1.0) : 1.0); }

    bool operator==(const Track&) const = default;
};

// A Live tab pad: an effect chain switched on and off while performing,
// applied after the Live FX chain.
struct LivePad {
    QString name;
    EffectChain effects;
    bool locked = false; // no edits (effects, name, clearing) until unlocked
    bool momentary = false; // on only while held (mouse, key or MIDI), on top of the active pad
    double mix = 1.0;       // how much of its chain shows over the picture under it (0..1, a dry / wet)
    bool isEmpty() const { return name.isEmpty() && effects.empty() && !locked && !momentary && mix == 1.0; }
    bool operator==(const LivePad&) const = default;
};
inline constexpr int kLivePads = 16; // a 4x4 grid
using LivePads = std::array<LivePad, kLivePads>;
// Pads as JSON (project files and saved pad sets).
QJsonArray livePadsToJson(const LivePads& pads);
LivePads livePadsFromJson(const QJsonArray& a);

// How a Live tab layer (another source) is laid over the main one.
struct LiveLayerSettings {
    enum class Mode { PictureInPicture, Full };
    Mode mode = Mode::PictureInPicture;
    int corner = 3;       // picture in picture: 0 top-left, 1 top-right, 2 bottom-left, 3 bottom-right, 4 centre, 5 at x, y
    double x = 0.5, y = 0.5; // corner 5 (dragged on the Live picture): its centre, as shares of the picture's width and height
    double size = 0.3;    // picture in picture: its width, as a share of the picture's
    double opacity = 1.0; // 0..1
    int blend = 0;        // BlendMode
    bool noEffects = false; // laid over after the Live FX and the pads, which leave it as it is (its own FX still apply)
    bool hidden = false;    // off air (the Layers row under the picture): open, but not laid over
    bool operator==(const LiveLayerSettings&) const = default;
};
inline constexpr int kLiveLayers = 4; // laid over in order: layer 1 lowest
// A layer as a scene keeps it: its source by name (empty: none), how it is laid over, its own FX.
struct LiveLayer {
    QString source;
    LiveLayerSettings settings;
    EffectChain effects;
    bool operator==(const LiveLayer&) const = default;
};

// Something drawn on top of the Live output: text, a picture (a logo), the
// tempo, the time, or the audio input as spectrum bars, a waveform or a ring.
struct LiveOverlay {
    enum class Kind { Text, Image, Bpm, Clock, Spectrum, Waveform, Circle };
    Kind kind = Kind::Text;
    bool enabled = true;
    QString text;          // Text
    QString image;         // Image: file path
    int anchor = 2;        // 0..8: top-left, top, top-right, left, centre, right, bottom-left, bottom, bottom-right
    double size = 8;       // % of the picture height (text height, or the picture height)
    double width = 60;     // spectrum / waveform: % of the picture width
    int color = 0xffffff;  // 0xRRGGBB (text)
    double opacity = 1;    // 0..1
    bool pulse = false;    // grows a little on each beat
    bool operator==(const LiveOverlay&) const = default;
};
QJsonArray liveOverlaysToJson(const std::vector<LiveOverlay>& overlays);
std::vector<LiveOverlay> liveOverlaysFromJson(const QJsonArray& a);

// A Live tab scene: the whole look at one moment (Live FX, the active pad, the
// layer and its FX, the overlays), recalled with one press (F1-F8, MIDI).
struct LiveScene {
    QString name;
    EffectChain liveEffects;
    int pad = -1;
    std::array<LiveLayer, kLiveLayers> layers;
    std::vector<LiveOverlay> overlays;
    bool used = false;
    bool operator==(const LiveScene&) const = default;
};
inline constexpr int kLiveScenes = 8;
using LiveScenes = std::array<LiveScene, kLiveScenes>;
QJsonArray liveScenesToJson(const LiveScenes& scenes);
// A Live layer's JSON / settings key: the name for layer 1 (as files had it with one layer), name2, name3... for the others.
QString liveLayerKey(const QString& name, int layer);
LiveScenes liveScenesFromJson(const QJsonArray& a);

// A Live tab setlist entry: what a song needs, recalled with one press
// (Page Down / Page Up, MIDI): its pad set, its tempo (locked, or listened
// for afresh) and a scene.
struct LiveSong {
    QString name;
    QString padSet;    // a saved pad set to load (empty: keep the pads)
    double bpm = 0;    // 0: find the tempo by listening
    bool lockBpm = true; // lock the tempo at bpm (or start from it and keep listening)
    int scene = -1;    // a scene to recall (0..7), -1: none
    QString notes;     // a reminder shown while it plays
    bool operator==(const LiveSong&) const = default;
};
QJsonArray liveSetlistToJson(const std::vector<LiveSong>& songs);
std::vector<LiveSong> liveSetlistFromJson(const QJsonArray& a);

// A timeline marker (M) or region (R): a named point or span, e.g. a beat
// to cut on or a section to render.
struct Marker {
    int id = 0;
    TimeUs time = 0;
    TimeUs length = 0; // > 0: a region
    QString name;      // empty: shown by its number
    int color = 0;     // index into the marker colours
    bool isRegion() const { return length > 0; }
    TimeUs end() const { return time + length; }
    bool operator==(const Marker&) const = default;
};
inline constexpr int kMarkerColors = 8;

struct Timeline {
    QJsonArray chapters;
    QJsonObject narrationSettings;
    QJsonObject multicam; // {track: the Multicam track id, angles: [the angles' event ids]} (see Multicam.h)
    std::vector<Track> tracks;
    std::vector<Marker> markers; // sorted by time
    EffectChain outputEffects; // video output FX, applied to the final picture
    EffectChain audioMasterEffects; // audio master bus FX
    float audioMasterLevel = 1.0f; // master volume (linear, 0..1), after the master FX
    EffectChain liveEffects; // Live tab FX, applied to the captured picture
    LivePads livePads; // Live tab pads, applied after liveEffects
    std::array<EffectChain, kLiveLayers> liveLayerEffects; // Live tab: FX on each layer before it is laid over
    std::vector<LiveOverlay> liveOverlays; // Live tab: drawn over the output
    std::map<QString, GeneratorSpec> liveGraphics; // Live tab: text and graphics a layer can show, by name
    LiveScenes liveScenes; // Live tab: saved looks
    std::vector<LiveSong> liveSetlist; // Live tab: the songs of a set, in order
    LiveSequence liveSequence; // Live tab: the pad sequencer (LiveSequence.h)
    TempoMap tempo; // the edit's tempo: bars and beats on the ruler, the beat grid (TempoMap.h); empty: none
    MusicHits hits; // the music's kicks, snares and hi-hats (Tools > Find Hits; MusicHits.h); empty: not found yet
    int nextId = 1;

    int allocId() { return nextId++; }
    TimeUs duration() const;
    TimeUs soundEnd() const; // the end of the last event on an audio track (0: none)
    Clip* findClip(int clipId, int* trackIndex = nullptr);
    const Clip* findClip(int clipId, int* trackIndex = nullptr) const;
    Marker* findMarker(int markerId);
    const Marker* findMarker(int markerId) const;
    int trackIndex(int trackId) const; // -1 if missing
    void sortClips();
    void sortMarkers();

    bool operator==(const Timeline&) const = default;
};

struct ProjectSettings {
    int width = 1920;
    int height = 1080;
    FrameRate fps{30, 1};
    int sampleRate = 48000;

    bool operator==(const ProjectSettings&) const = default;
};

struct MediaItem {
    int id = 0;
    QString path;
    MediaInfo info;
    int revision = 0; // bumped when relinked: decoders of the old file are not reused
    // Organising in Project Media (saved with the project): a folder ("Footage/Day 1"),
    // a rating (0..5 stars) and the part to use when placed (markOut 0: to the end).
    QString folder;
    QString origin; // "youtube": downloaded in Mutant Video Producer; independent of folder organisation
    int rating = 0;
    TimeUs markIn = 0, markOut = 0;
    QString displayName() const;
};

using MediaMap = std::map<int, std::shared_ptr<const MediaItem>>;

// Immutable copy of everything a render/mix thread needs.
struct ProjectSnapshot {
    // Runtime identity survives edits, but changes on load/new (never serialized).
    std::shared_ptr<const int> session;
    ProjectSettings settings;
    MediaMap media;
    Timeline timeline;
};

// Fade envelope helpers shared by the compositor, mixer and timeline view.
// Overlapping clips on the same track crossfade automatically.
struct ClipEnvelope {
    TimeUs fadeIn = 0;
    TimeUs fadeOut = 0;
};
ClipEnvelope effectiveEnvelope(const Track& track, size_t clipIndex);
double envelopeGain(const Clip& clip, const ClipEnvelope& env, TimeUs t);

// An adjustment layer: an event with no picture of its own, whose effects change everything on the tracks below it
// while it lasts (mixed in by its opacity and fades).
inline bool isAdjustment(const Clip& c) { return c.generator.type == QLatin1String("adjustment"); }
struct ProjectSnapshot;
// Everything in tl that can change the picture between from and to, as bytes for a cache key: every track's settings
// (not its events), the events on any track that overlap the stretch (whole, as saved), the output FX, the tempo map.
QByteArray renderKeyData(const Timeline& tl, TimeUs from, TimeUs to);
// The topmost visual track whose picture covers the whole frame at t, opaque (one plain event from a file, the
// project's shape, no alpha, no effects, fades, pan/crop or transparency on it or its track): everything below it is
// hidden, so the compositors start there. -1: none.
int coveringTrack(const ProjectSnapshot& snap, TimeUs t);
// Track mattes (Track::matte): how a matte track's picture lets the visual track below it show, where it is drawn
// (alpha) or where it is bright (luma), or the opposite.
enum TrackMatte { MatteNone, MatteAlpha, MatteAlphaInverted, MatteLuma, MatteLumaInverted };
// The matte over visual track ti: the next visual track above it, when that is an unmuted matte; else -1.
int matteAbove(const Timeline& tl, int ti);

struct PackedTimeline; // the undo history's form of a timeline (Project.cpp)

class Project : public QObject {
    Q_OBJECT
public:
    explicit Project(QObject* parent = nullptr);

    const ProjectSettings& settings() const { return m_settings; }
    void setSettings(const ProjectSettings& s);

    // An embedded editor shares immutable media references; new imports keep their own ids.
    void shareMediaPool(const MediaMap& media);
    const MediaMap& media() const { return m_media; }
    std::shared_ptr<const MediaItem> mediaItem(int id) const;
    // How long a media file runs (0: a still, which can be any length, or none).
    TimeUs mediaLength(int id) const
    {
        const auto m = mediaItem(id);
        return m && !m->info.isStill ? m->info.duration : 0;
    }
    // Adds probed media to the pool; returns its id.
    int addMedia(const MediaInfo& info);
    // While one of these lives, media changes are told (mediaChanged) once, when the last one ends: a hundred files
    // added at once rebuild the media bins and the profile library once, not a hundred times.
    class MediaBatch {
    public:
        explicit MediaBatch(Project* project) : m_project(project) { ++project->m_mediaBatch; }
        ~MediaBatch()
        {
            if (--m_project->m_mediaBatch == 0 && m_project->m_mediaPending) {
                m_project->m_mediaPending = false;
                emit m_project->mediaChanged();
            }
        }
        MediaBatch(const MediaBatch&) = delete;
        MediaBatch& operator=(const MediaBatch&) = delete;

    private:
        Project* m_project;
    };
    bool removeMedia(int id);   // fails if used on the timeline
    // Project Media's folder, rating and in / out marks of a file (see MediaItem).
    void setMediaDetails(int id, const QString& folder, int rating, TimeUs markIn, TimeUs markOut, const QString& origin = {});
    bool isMediaUsed(int id) const;
    // Media whose file can't be opened (moved, renamed, deleted).
    std::vector<int> offlineMedia() const;
    // Points media at another file; its events keep their places. Events
    // using a stream the new file lacks switch to its first stream of that
    // kind (one undo step). Fails if the file can't be opened.
    bool relinkMedia(int id, const QString& path, QString* error = nullptr);

    const Timeline& timeline() const { return m_timeline; }
    // Live update without an undo entry (used while dragging).
    void setTimelineLive(const Timeline& t);
    void setTimelineLive(Timeline&& t); // (a drag's new state, moved in: no copy of a big timeline each mouse move)
    // Records an undo step from `before` to the current timeline.
    void commitEdit(const Timeline& before, const QString& description);
    // Convenience: apply `after` as a single undoable edit.
    void applyEdit(const Timeline& after, const QString& description);

    QUndoStack* undoStack() { return &m_undo; }
    // The undo history up to now, as timelines: 0 the one before its first step, i the one after step i (named `name`),
    // historySteps() the current one. For a replay of how the edit was made.
    int historySteps() const { return m_undo.index(); }
    Timeline historyState(int i, QString* name = nullptr) const;

    std::shared_ptr<const ProjectSnapshot> snapshot() const;

    const QString& filePath() const { return m_filePath; }
    // Changes when the project is cleared or another is loaded (so state kept for "this project" can tell).
    const std::shared_ptr<const int>& session() const { return m_session; }
    bool isModified() const { return !m_undo.isClean() || m_dirtyExtra; }
    // The Deliver tab's choices for this project (outputs, folder, title, description, tags, loudness target): saved in
    // the project file, so they go wherever it goes, but not part of the undo history. `modified` false: a value brought
    // in from elsewhere (it is saved with the next save, but doesn't by itself ask to save).
    const QJsonObject& deliver() const { return m_deliver; }
    void setDeliver(const QJsonObject& deliver, bool modified = true);
    void clear(const ProjectSettings& settings = {}); // an empty, unmodified project of that size and rate
    bool save(const QString& path, QString* error);
    QJsonObject collectionDocument() const;
    bool load(const QString& path, QString* error, QStringList* missingMedia = nullptr);
    // Autosave: writes a copy that remembers the project's own file, without
    // changing the file name or the saved state.
    bool saveBackup(const QString& path, QString* error) const;
    // saveBackup in two halves: the project copied now (on this thread), written by the function returned (on any
    // thread, later), so the autosave doesn't stop the window while a big project is turned into text.
    std::function<bool(QString* error)> backupWriter(const QString& path) const;
    // save() in parts, for the window's Save on another thread: saveWriter copies the project now and returns its
    // writing; markSaved records it as saved (call it when copying: edits made while it writes are changes);
    // markUnsaved takes that back if the writing failed.
    std::function<bool(QString* error)> saveWriter(const QString& path) const;
    void markSaved(const QString& path);
    void markUnsaved();
    // Opens an autosaved copy: the project gets its original file name back
    // (if it had one) and counts as modified.
    bool recover(const QString& backupPath, QString* error, QStringList* missingMedia = nullptr);

    // Called by the undo command.
    void restoreTimeline(const Timeline& t);
    void restorePacked(const std::shared_ptr<const PackedTimeline>& t);

signals:
    void changed();        // timeline or settings changed (repaint, re-render)
    void mediaChanged();   // media pool changed
    void mediaRelinked(int id);
    void settingsChanged();

private:
    void touch();
    QByteArray toJson(const QString& baseDir, const QString& backupOf, bool backup) const;
    std::function<bool(QString*)> writer(const QString& path, const QString& baseDir, const QString& backupOf, bool backup) const;
    bool loadFile(const QString& path, QString* error, QStringList* missingMedia, QString* backupOf);

    std::shared_ptr<const int> m_session = std::make_shared<const int>(0);
    ProjectSettings m_settings;
    MediaMap m_media;
    // Media taken out of the project (that isn't undoable): it comes back when an undo or a paste uses it again.
    MediaMap m_removedMedia;
    int m_mediaBatch = 0;        // MediaBatch
    bool m_mediaPending = false; // a change told when the batch ends
    void mediaChangedNow() { if (m_mediaBatch) m_mediaPending = true; else emit mediaChanged(); }
    int m_nextMediaId = 1;
    Timeline m_timeline;
    QUndoStack m_undo;
    QString m_filePath;
    bool m_dirtyExtra = false;
    bool m_portablePaths = false;
    QJsonObject m_deliver;
    mutable std::shared_ptr<const ProjectSnapshot> m_snapshot;
    std::shared_ptr<const PackedTimeline> m_packed; // the last state put in the undo history (to share with)
};

// Creates a default empty timeline: one video track and one audio track.
// A picture `width` wide in the shape `shapeW` x `shapeH`, neither side over `maxSide` (so a very tall or very wide
// project or file still gives a picture of a sensible size).
inline QSize sizeForWidth(int width, int shapeW, int shapeH, int maxSide = 8192)
{
    QSize s(std::max(2, width), std::max(2, int(std::lround(double(width) * shapeH / std::max(1, shapeW)))));
    if (s.width() > maxSide || s.height() > maxSide)
        s = s.scaled(maxSide, maxSide, Qt::KeepAspectRatio);
    return s.expandedTo(QSize(2, 2));
}

Timeline defaultTimeline();

// What the rest of the program counts on in a timeline (events with a
// length, in order, ids unique and below nextId...): empty when sound,
// else what is wrong. For tests and checks.
QString timelineProblem(const Timeline& tl);

// Nested sequence serialization (same track/clip schema as a project).
QJsonObject nestedTimelineToJson(const Timeline& timeline);
Timeline nestedTimelineFromJson(const QJsonObject& object);

// Reuse an immutable child snapshot between frames/audio blocks.
struct SequenceSnapshotCache {
    std::shared_ptr<const Timeline> content;
    ProjectSnapshot snapshot;
    const ProjectSnapshot& get(const ProjectSnapshot& parent,const NestedTimeline& sequence) {
        if(content!=sequence.value) { content=sequence.value; snapshot.timeline=*content; }
        snapshot.session = parent.session;
        if(snapshot.settings!=parent.settings)snapshot.settings=parent.settings;
        if(snapshot.media!=parent.media)snapshot.media=parent.media;
        return snapshot;
    }
};
