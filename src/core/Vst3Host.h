#pragma once

// VST3 audio effect plugins (Windows; built in when deps/vst3/pluginterfaces
// is present): finding, loading and running them, their saved state, and
// their own editor window. The "VST3 Plugin" audio effect (a_vst3) keeps the
// plugin's file, class and state (base64) as its settings; each mixer runs
// its own instance, following the saved state.

#include "core/AudioEffects.h"

#include <QByteArray>
#include <QSize>
#include <QStringList>
#include <functional>
#include <memory>

bool vst3Available();
// The standard VST3 folders (Common Files\VST3 and the user's): only plugins in them are ever loaded, so a path in a
// project, a plugin script or an AI Control call can't make the program load any other DLL.
QStringList vst3Folders();
// .vst3 plugins in the standard folders.
QStringList vst3InstalledPlugins();
// The audio effect classes in a plugin file (a shell such as Waves' has many).
QStringList vst3EffectClasses(const QString& path, QString* error = nullptr);

// Threads: VST3 plugins are made, started, given their state and shown on the main (GUI) thread; the audio threads
// only process. Processing, the state and the editor's edits share one lock: an audio thread only tries it (a block
// goes through unchanged while the main thread holds it), the main thread waits for it (a block at most).
class Vst3Plugin {
public:
    ~Vst3Plugin();
    // `className` empty = the first audio effect in the file.
    static std::unique_ptr<Vst3Plugin> open(const QString& path, const QString& className, QString* error = nullptr);
    QString name() const;
    // Ready to process stereo at `sampleRate` in blocks of up to `maxBlock`.
    bool prepare(double sampleRate, int maxBlock);
    // In place, interleaved stereo; edits made in the editor go in first.
    void process(float* stereo, int frames);
    int latency() const;
    QByteArray state() const;
    bool setState(const QByteArray& state);

    // The plugin's editor in a native window (GUI thread).
    bool hasEditor() const;
    QSize openEditor(void* parentWindow); // its size; empty = failed
    void closeEditor();
    void setEditorSize(QSize size);       // the host window was resized
    std::function<void(QSize)> onEditorResize; // the plugin asks for a new size
    // Delivers the editor's changes since the last call to the processor
    // (so state() has them); false if there were none.
    bool flushEdits();
    // The values the plugin reported while processing (its meters) to its editor (GUI thread).
    void deliverOutputs();
    // The state (base64) it was last given or saved with: the same one isn't set again. Thread-safe.
    QString knownState() const;
    void setKnownState(const QString& state);
    double preparedRate() const; // the sample rate of the last prepare(), 0 before

    struct Impl;

private:
    explicit Vst3Plugin(std::unique_ptr<Impl> impl);
    std::unique_ptr<Impl> d;
};

// The a_vst3 effect's processor (AudioEffects.cpp).
std::unique_ptr<AudioProcessor> createVst3Processor();

namespace vst3 {
// The thread that plays the editor's sound (the playback engine's) marks itself: its plugins are the ones the
// plugin windows show, and it never waits for one to load (the sound goes through until it's ready).
void setRealtimeThread(bool on);
bool isRealtimeThread();
// Runs `fn` on the main thread: at once when called there (or with no application), else queued.
void onMainThread(std::function<void()> fn);
// The plugin playing effect `effectId` of the editor's project `session` (made by the playback engine, or by its
// window first): its window shows that one, so its meters move and what is changed there is heard at once.
std::shared_ptr<Vst3Plugin> livePlugin(const void* session, int effectId, const QString& path, const QString& className);
// Made on the main thread, prepared and with `state` (base64) set: the editor's own one for that effect.
std::shared_ptr<Vst3Plugin> makeLivePlugin(const void* session, int effectId, const QString& path, const QString& className,
                                           const QString& state, QString* error = nullptr);
void setLivePlugin(const void* session, int effectId, const QString& path, const QString& className, std::shared_ptr<Vst3Plugin> p);
} // namespace vst3
