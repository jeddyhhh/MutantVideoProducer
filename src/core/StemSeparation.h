#pragma once

// Stem separation (Tools > AI Components > Stem Separation: Demucs, data/stems/worker.py): an audio event's sound split
// into voice and background, or vocals, drums, bass and other, each on its own track under the event.

#include "core/Project.h"

#include <QString>
#include <QStringList>
#include <functional>
#include <memory>
#include <set>
#include <vector>

namespace stems {

// The installed engine's Python ("" when it isn't installed) and the worker's arguments for it.
QString workerPath();
QStringList workerArguments(const QString& program);
// Writes the sound event `clip` plays (its file's span, as it is heard: 44.1 kHz stereo float) to `path`. Refused (with
// why) for events at another speed, reversed or ramped, and for events that aren't from a file.
bool writeEventWav(const ProjectSnapshot& snap, const Clip& clip, const QString& path, QString* why);
// Puts the stems (mediaIds, named names: "voice", "background"...) on new audio tracks right under the event's track,
// each where the event is and as long, grouped together; the event itself is muted (kept, to compare). Returns the new
// events, or none (and why) when the event isn't there.
std::vector<int> place(Timeline& tl, const MediaMap& media, int clipId, const std::vector<int>& mediaIds, const QStringList& names,
                       QString* why = nullptr);

// The drums of the sound event `clip` plays (vocals, drums, bass and other, the drums kept), for finding the beat and the
// hits in them alone (Options > Preferences > Analyse the Drums Alone). Kept in the cache by the file, its date and the
// span, so each is separated once; MVP_DRUM_STEM_DIR moves the cache. Waits for the engine; `progress` gets 0..1 (or -1:
// no news, every tenth of a second) and can stop it (return false). "" (and why, empty when stopped) when it can't be made.
QString drumStem(const ProjectSnapshot& snap, const Clip& clip, const std::function<bool(double)>& progress, QString* why);
// Whether the music analysis (Detect Beats, Tempo From the Music, Find Hits, and AI Control's) listens to the drums
// alone: Options > Preferences > Music analysis > Analyse the Drums Alone.
bool analyseDrumsAlone();
// `snap` as the music analysis hears it: with analyseDrumsAlone, each sound event on an audible audio track playing
// between from and to (of `only`, if any) heard as its drums (drumStem); else `snap` itself. `progress` as drumStem's,
// over them all. nullptr: stopped. `skipped`: the events heard as they are, and why.
std::shared_ptr<const ProjectSnapshot> analysisSnapshot(std::shared_ptr<const ProjectSnapshot> snap, TimeUs from, TimeUs to,
                                                        const std::set<int>& only, const std::function<bool(double)>& progress,
                                                        QStringList* skipped);

} // namespace stems
