#include "core/Vst3Host.h"

#include <QCoreApplication>
#include <QDir>
#include <QDirIterator>
#include <QFileInfo>
#include <QStandardPaths>
#include <QThread>
#include <chrono>
#include <thread>
#include <algorithm>
#include <atomic>
#include <map>
#include <mutex>
#include <string>
#include <variant>
#include <vector>

QStringList vst3Folders()
{
    return {QStringLiteral("C:/Program Files/Common Files/VST3"),
            QDir(QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation)).filePath(QStringLiteral("Programs/Common/VST3"))};
}

#if defined(MVP_VST3) && defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include "pluginterfaces/base/ibstream.h"
#include "pluginterfaces/base/ipluginbase.h"
#include "pluginterfaces/gui/iplugview.h"
#include "pluginterfaces/vst/ivstaudioprocessor.h"
#include "pluginterfaces/vst/ivstcomponent.h"
#include "pluginterfaces/vst/ivsteditcontroller.h"
#include "pluginterfaces/vst/ivsthostapplication.h"
#include "pluginterfaces/vst/ivstmessage.h"
#include "pluginterfaces/vst/ivstparameterchanges.h"

using namespace Steinberg;

namespace {

bool same(const TUID a, const TUID b)
{
    return FUnknownPrivate::iidEqual(a, b);
}

// FUnknown for the host's objects. Owned ones live as long as the plugin
// instance and are never deleted through release().
#define MVP_QUERY(Iface)                                                                    \
    tresult PLUGIN_API queryInterface(const TUID queried, void** obj) override                     \
    {                                                                                           \
        if (same(queried, FUnknown_iid) || same(queried, Iface##_iid)) {                               \
            addRef();                                                                           \
            *obj = static_cast<Iface*>(this);                                                   \
            return kResultOk;                                                                   \
        }                                                                                       \
        *obj = nullptr;                                                                         \
        return kNoInterface;                                                                    \
    }                                                                                           \
    uint32 PLUGIN_API addRef() override { return ++m_refs; }                                    \
    std::atomic<uint32> m_refs{1};
#define MVP_FUNKNOWN(Iface)                                                                 \
    MVP_QUERY(Iface)                                                                        \
    uint32 PLUGIN_API release() override { return --m_refs; }
// The plugin's own (made by createInstance): deleted on the last release.
#define MVP_FUNKNOWN_SHARED(Iface)                                                          \
    MVP_QUERY(Iface)                                                                        \
    uint32 PLUGIN_API release() override                                                    \
    {                                                                                       \
        const uint32 n = --m_refs;                                                          \
        if (!n)                                                                             \
            delete this;                                                                    \
        return n;                                                                           \
    }

// A message's values, for messages between a plugin's processor and its editor.
class HostAttributes : public Vst::IAttributeList {
public:
    MVP_FUNKNOWN_SHARED(Vst::IAttributeList)
    std::map<std::string, std::variant<int64, double, std::u16string, std::string>> values; // (std::string: binary)
    template <class T>
    tresult put(AttrID id, T v)
    {
        if (!id)
            return kInvalidArgument;
        values[id] = std::move(v);
        return kResultOk;
    }
    template <class T>
    const T* find(AttrID id) const
    {
        const auto it = id ? values.find(id) : values.end();
        return it == values.end() ? nullptr : std::get_if<T>(&it->second);
    }
    tresult PLUGIN_API setInt(AttrID id, int64 v) override { return put(id, v); }
    tresult PLUGIN_API getInt(AttrID id, int64& v) override { return find<int64>(id) ? (v = *find<int64>(id), kResultOk) : kResultFalse; }
    tresult PLUGIN_API setFloat(AttrID id, double v) override { return put(id, v); }
    tresult PLUGIN_API getFloat(AttrID id, double& v) override { return find<double>(id) ? (v = *find<double>(id), kResultOk) : kResultFalse; }
    tresult PLUGIN_API setString(AttrID id, const Vst::TChar* s) override
    {
        return s ? put(id, std::u16string(reinterpret_cast<const char16_t*>(s))) : kInvalidArgument;
    }
    tresult PLUGIN_API getString(AttrID id, Vst::TChar* s, uint32 sizeInBytes) override
    {
        const std::u16string* v = find<std::u16string>(id);
        if (!v || !s || sizeInBytes < sizeof(Vst::TChar))
            return kResultFalse;
        const size_t n = std::min<size_t>(v->size(), sizeInBytes / sizeof(Vst::TChar) - 1);
        std::copy_n(v->data(), n, reinterpret_cast<char16_t*>(s));
        s[n] = 0;
        return kResultOk;
    }
    tresult PLUGIN_API setBinary(AttrID id, const void* data, uint32 sizeInBytes) override
    {
        return data || !sizeInBytes ? put(id, std::string(static_cast<const char*>(data), sizeInBytes)) : kInvalidArgument;
    }
    tresult PLUGIN_API getBinary(AttrID id, const void*& data, uint32& sizeInBytes) override
    {
        const std::string* v = find<std::string>(id);
        if (!v)
            return kResultFalse;
        data = v->data();
        sizeInBytes = uint32(v->size());
        return kResultOk;
    }
};

class HostMessage : public Vst::IMessage {
public:
    MVP_FUNKNOWN_SHARED(Vst::IMessage)
    ~HostMessage() { attributes->release(); }
    std::string id;
    HostAttributes* attributes = new HostAttributes;
    FIDString PLUGIN_API getMessageID() override { return id.c_str(); }
    void PLUGIN_API setMessageID(FIDString to) override { id = to ? to : ""; }
    Vst::IAttributeList* PLUGIN_API getAttributes() override { return attributes; }
};

class HostApp : public Vst::IHostApplication {
public:
    MVP_FUNKNOWN(Vst::IHostApplication)
    tresult PLUGIN_API getName(Vst::String128 name) override
    {
        const char16_t text[] = u"Mutant Video Producer";
        std::copy(std::begin(text), std::end(text), name);
        return kResultOk;
    }
    // Messages and their values, which plugins send between their processor and editor (DPF's do).
    tresult PLUGIN_API createInstance(TUID cid, TUID iid, void** obj) override
    {
        FUnknown* made = same(cid, Vst::IMessage_iid)         ? static_cast<FUnknown*>(new HostMessage)
                         : same(cid, Vst::IAttributeList_iid) ? static_cast<FUnknown*>(new HostAttributes)
                                                              : nullptr;
        *obj = nullptr;
        if (!made)
            return kResultFalse;
        const tresult r = made->queryInterface(iid, obj);
        made->release(); // (the caller's reference is the one queryInterface added)
        return r;
    }
};
HostApp& hostApp()
{
    static HostApp app;
    return app;
}

class MemoryStream : public IBStream {
public:
    MVP_FUNKNOWN(IBStream)
    QByteArray data;
    int64 pos = 0;
    tresult PLUGIN_API read(void* buffer, int32 numBytes, int32* numBytesRead) override
    {
        const int32 n = int32(std::clamp<int64>(int64(data.size()) - pos, 0, numBytes));
        memcpy(buffer, data.constData() + pos, size_t(n));
        pos += n;
        if (numBytesRead)
            *numBytesRead = n;
        return kResultOk;
    }
    tresult PLUGIN_API write(void* buffer, int32 numBytes, int32* numBytesWritten) override
    {
        if (pos + numBytes > data.size())
            data.resize(qsizetype(pos + numBytes));
        memcpy(data.data() + pos, buffer, size_t(numBytes));
        pos += numBytes;
        if (numBytesWritten)
            *numBytesWritten = numBytes;
        return kResultOk;
    }
    tresult PLUGIN_API seek(int64 to, int32 mode, int64* result) override
    {
        const int64 base = mode == kIBSeekSet ? 0 : (mode == kIBSeekCur ? pos : data.size());
        pos = std::clamp<int64>(base + to, 0, data.size());
        if (result)
            *result = pos;
        return kResultOk;
    }
    tresult PLUGIN_API tell(int64* p) override
    {
        if (p)
            *p = pos;
        return kResultOk;
    }
};

class ParamQueue : public Vst::IParamValueQueue {
public:
    MVP_FUNKNOWN(Vst::IParamValueQueue)
    Vst::ParamID id = 0;
    std::vector<std::pair<int32, Vst::ParamValue>> points;
    Vst::ParamID PLUGIN_API getParameterId() override { return id; }
    int32 PLUGIN_API getPointCount() override { return int32(points.size()); }
    tresult PLUGIN_API getPoint(int32 index, int32& offset, Vst::ParamValue& value) override
    {
        if (index < 0 || index >= int32(points.size()))
            return kResultFalse;
        offset = points[size_t(index)].first;
        value = points[size_t(index)].second;
        return kResultOk;
    }
    tresult PLUGIN_API addPoint(int32 offset, Vst::ParamValue value, int32& index) override
    {
        index = int32(points.size());
        points.emplace_back(offset, value);
        return kResultOk;
    }
};

// Parameter changes for one process call: the last value of each edited parameter.
class ParamChanges : public Vst::IParameterChanges {
public:
    MVP_FUNKNOWN(Vst::IParameterChanges)
    std::vector<std::unique_ptr<ParamQueue>> queues;
    int used = 0;
    int32 PLUGIN_API getParameterCount() override { return used; }
    Vst::IParamValueQueue* PLUGIN_API getParameterData(int32 index) override
    {
        return index >= 0 && index < used ? queues[size_t(index)].get() : nullptr;
    }
    Vst::IParamValueQueue* PLUGIN_API addParameterData(const Vst::ParamID& id, int32& index) override
    {
        for (int i = 0; i < used; ++i)
            if (queues[size_t(i)]->id == id) {
                index = i;
                return queues[size_t(i)].get();
            }
        if (used == int(queues.size()))
            queues.push_back(std::make_unique<ParamQueue>());
        ParamQueue* q = queues[size_t(used)].get();
        q->id = id;
        q->points.clear();
        index = used++;
        return q;
    }
    void clear() { used = 0; }
};

// The plugin's DLL, loaded once and kept (unloading plugins is unreliable).
struct Module {
    HMODULE dll = nullptr;
    IPluginFactory* factory = nullptr;
};

QString binaryPath(const QString& path)
{
    const QFileInfo info(path);
    if (info.isDir()) // a bundle: Name.vst3/Contents/x86_64-win/Name.vst3
        return QDir(path).filePath(QStringLiteral("Contents/x86_64-win/") + info.fileName());
    return path;
}

Module* module(const QString& path, QString* error)
{
    static std::mutex mutex;
    static std::map<QString, Module> modules;
    std::lock_guard lock(mutex);
    // (only what's installed in the VST3 folders: checked as text, before anything opens the path, so a network
    // path or any other DLL is never touched)
    const QString given = QDir::cleanPath(QFileInfo(QDir::fromNativeSeparators(path)).absoluteFilePath());
    const QStringList folders = vst3Folders();
    if (given.startsWith(QLatin1String("//")) || !std::any_of(folders.begin(), folders.end(), [&](const QString& d) {
            return given.startsWith(QDir::cleanPath(d) + QLatin1Char('/'), Qt::CaseInsensitive);
        })) {
        if (error)
            *error = QStringLiteral("%1 isn't in a VST3 folder (%2)").arg(QDir::toNativeSeparators(path), folders.join(QStringLiteral(", ")));
        return nullptr;
    }
    const QString file = QFileInfo(binaryPath(given)).absoluteFilePath();
    if (auto it = modules.find(file); it != modules.end())
        return &it->second;
    Module m;
    m.dll = LoadLibraryW(reinterpret_cast<const wchar_t*>(QDir::toNativeSeparators(file).utf16()));
    if (!m.dll) {
        if (error)
            *error = QStringLiteral("could not load %1").arg(file);
        return nullptr;
    }
    if (auto init = reinterpret_cast<bool (*)()>(GetProcAddress(m.dll, "InitDll")))
        init();
    auto getFactory = reinterpret_cast<IPluginFactory* (*)()>(GetProcAddress(m.dll, "GetPluginFactory"));
    m.factory = getFactory ? getFactory() : nullptr;
    if (!m.factory) {
        if (error)
            *error = QStringLiteral("%1 is not a VST3 plugin").arg(QFileInfo(path).fileName());
        return nullptr; // (the DLL stays loaded)
    }
    return &modules.emplace(file, m).first->second;
}

std::vector<PClassInfo> effectClasses(IPluginFactory* f)
{
    std::vector<PClassInfo> list;
    for (int32 i = 0; i < f->countClasses(); ++i) {
        PClassInfo info{};
        if (f->getClassInfo(i, &info) == kResultOk && strcmp(info.category, kVstAudioEffectClass) == 0)
            list.push_back(info);
    }
    return list;
}

template <class T>
void releaseInto(T*& p)
{
    if (p)
        p->release();
    p = nullptr;
}

} // namespace

struct Vst3Plugin::Impl : public Vst::IComponentHandler, public IPlugFrame {
    // IComponentHandler / IPlugFrame (one object, both interfaces).
    tresult PLUGIN_API queryInterface(const TUID iid, void** obj) override
    {
        if (same(iid, FUnknown_iid) || same(iid, Vst::IComponentHandler_iid)) {
            *obj = static_cast<Vst::IComponentHandler*>(this);
            return kResultOk;
        }
        if (same(iid, IPlugFrame_iid)) {
            *obj = static_cast<IPlugFrame*>(this);
            return kResultOk;
        }
        *obj = nullptr;
        return kNoInterface;
    }
    uint32 PLUGIN_API addRef() override { return 1; }
    uint32 PLUGIN_API release() override { return 1; }
    tresult PLUGIN_API beginEdit(Vst::ParamID) override { return kResultOk; }
    tresult PLUGIN_API performEdit(Vst::ParamID id, Vst::ParamValue value) override
    {
        std::lock_guard lock(editMutex);
        edits[id] = value;
        touched = true;
        return kResultOk;
    }
    tresult PLUGIN_API endEdit(Vst::ParamID) override { return kResultOk; }
    tresult PLUGIN_API restartComponent(int32) override { return kResultOk; }
    tresult PLUGIN_API resizeView(IPlugView* v, ViewRect* r) override
    {
        if (!v || !r)
            return kInvalidArgument;
        v->onSize(r);
        if (owner && owner->onEditorResize)
            owner->onEditorResize(QSize(r->getWidth(), r->getHeight()));
        return kResultOk;
    }

    Vst3Plugin* owner = nullptr;
    QString name;
    Vst::IComponent* component = nullptr;
    Vst::IAudioProcessor* processor = nullptr;
    Vst::IEditController* controller = nullptr;
    bool controllerIsComponent = false;
    Vst::IConnectionPoint* componentPoint = nullptr;
    Vst::IConnectionPoint* controllerPoint = nullptr;
    IPlugView* view = nullptr;
    bool active = false;
    int maxBlock = 0;
    int inChannels = 0, outChannels = 2;
    std::vector<float> inBuf, outBuf;
    std::mutex editMutex;
    std::map<Vst::ParamID, Vst::ParamValue> edits;
    std::map<Vst::ParamID, Vst::ParamValue> outValues; // what the processor reported (meters), for the editor
    std::atomic<bool> touched{false};                  // edited in the editor since the last flushEdits()
    QString knownState;                                // (under editMutex)
    std::atomic<double> rate{0};
    std::mutex procMutex;                              // processing, the state and preparing (see Vst3Host.h)
    ParamChanges changes, outChanges;

    void takeEdits()
    {
        changes.clear();
        std::lock_guard lock(editMutex);
        for (const auto& [id, value] : edits) {
            int32 index = 0, point = 0;
            changes.addParameterData(id, index)->addPoint(0, value, point);
        }
        edits.clear();
    }

    void run(int frames, bool withInput)
    {
        std::vector<float*> ins(static_cast<size_t>(inChannels)), outs(static_cast<size_t>(outChannels));
        for (int c = 0; c < inChannels; ++c)
            ins[size_t(c)] = inBuf.data() + size_t(c) * maxBlock;
        for (int c = 0; c < outChannels; ++c)
            outs[size_t(c)] = outBuf.data() + size_t(c) * maxBlock;
        Vst::AudioBusBuffers in{}, out{};
        in.numChannels = inChannels;
        in.channelBuffers32 = ins.data();
        out.numChannels = outChannels;
        out.channelBuffers32 = outs.data();
        Vst::ProcessData data{};
        data.processMode = Vst::kRealtime;
        data.symbolicSampleSize = Vst::kSample32;
        data.numSamples = frames;
        data.numInputs = withInput && inChannels > 0 ? 1 : 0;
        data.inputs = &in;
        data.numOutputs = outChannels > 0 ? 1 : 0;
        data.outputs = &out;
        takeEdits();
        outChanges.clear();
        data.inputParameterChanges = &changes; // (both always given: plugins may expect them)
        data.outputParameterChanges = &outChanges;
        processor->process(data);
        if (outChanges.used > 0 && controller) {
            std::lock_guard lock(editMutex);
            for (int i = 0; i < outChanges.used; ++i)
                if (const auto& q = outChanges.queues[size_t(i)]; !q->points.empty())
                    outValues[q->id] = q->points.back().second;
        }
    }

    ~Impl()
    {
        if (view) {
            view->removed();
            releaseInto(view);
        }
        if (active) {
            processor->setProcessing(false);
            component->setActive(false);
        }
        if (componentPoint && controllerPoint) {
            componentPoint->disconnect(controllerPoint);
            controllerPoint->disconnect(componentPoint);
        }
        releaseInto(componentPoint);
        releaseInto(controllerPoint);
        if (controller) {
            controller->setComponentHandler(nullptr);
            if (!controllerIsComponent)
                controller->terminate();
            releaseInto(controller);
        }
        releaseInto(processor);
        if (component) {
            component->terminate();
            releaseInto(component);
        }
    }
};

Vst3Plugin::Vst3Plugin(std::unique_ptr<Impl> impl) : d(std::move(impl))
{
    d->owner = this;
}

Vst3Plugin::~Vst3Plugin() = default;

bool vst3Available()
{
    return true;
}

QStringList vst3InstalledPlugins()
{
    const QStringList dirs = vst3Folders();
    QStringList found;
    for (const QString& dir : dirs) {
        QDirIterator it(dir, {QStringLiteral("*.vst3")}, QDir::Files | QDir::Dirs | QDir::NoDotAndDotDot, QDirIterator::Subdirectories);
        while (it.hasNext()) {
            const QString p = it.next();
            if (!p.contains(QLatin1String(".vst3/"), Qt::CaseInsensitive)) // not the binary inside a bundle
                found << p;
        }
    }
    found.sort(Qt::CaseInsensitive);
    return found;
}

QStringList vst3EffectClasses(const QString& path, QString* error)
{
    QStringList names;
    if (Module* m = module(path, error))
        for (const PClassInfo& info : effectClasses(m->factory))
            names << QString::fromUtf8(info.name);
    return names;
}

std::unique_ptr<Vst3Plugin> Vst3Plugin::open(const QString& path, const QString& className, QString* error)
{
    Module* m = module(path, error);
    if (!m)
        return nullptr;
    const std::vector<PClassInfo> classes = effectClasses(m->factory);
    auto cls = std::find_if(classes.begin(), classes.end(), [&](const PClassInfo& c) {
        return className.isEmpty() || QString::fromUtf8(c.name) == className;
    });
    if (cls == classes.end()) {
        if (error)
            *error = className.isEmpty() ? QStringLiteral("%1 has no audio effect").arg(QFileInfo(path).fileName())
                                         : QStringLiteral("%1 is not in %2").arg(className, QFileInfo(path).fileName());
        return nullptr;
    }
    auto d = std::make_unique<Impl>();
    d->name = QString::fromUtf8(cls->name);
    if (m->factory->createInstance(cls->cid, Vst::IComponent_iid, reinterpret_cast<void**>(&d->component)) != kResultOk || !d->component
        || d->component->initialize(&hostApp()) != kResultOk) {
        releaseInto(d->component);
        if (error)
            *error = QStringLiteral("%1 could not be started").arg(d->name);
        return nullptr;
    }
    if (d->component->queryInterface(Vst::IAudioProcessor_iid, reinterpret_cast<void**>(&d->processor)) != kResultOk) {
        if (error)
            *error = QStringLiteral("%1 does not process audio").arg(d->name);
        return nullptr;
    }
    // The edit controller: a separate class, or the component itself.
    TUID controllerId{};
    if (d->component->getControllerClassId(controllerId) == kResultOk
        && m->factory->createInstance(controllerId, Vst::IEditController_iid, reinterpret_cast<void**>(&d->controller)) == kResultOk && d->controller) {
        if (d->controller->initialize(&hostApp()) != kResultOk)
            releaseInto(d->controller);
    } else if (d->component->queryInterface(Vst::IEditController_iid, reinterpret_cast<void**>(&d->controller)) == kResultOk) {
        d->controllerIsComponent = true;
    }
    if (d->controller) {
        if (!d->controllerIsComponent) {
            d->component->queryInterface(Vst::IConnectionPoint_iid, reinterpret_cast<void**>(&d->componentPoint));
            d->controller->queryInterface(Vst::IConnectionPoint_iid, reinterpret_cast<void**>(&d->controllerPoint));
            if (d->componentPoint && d->controllerPoint) {
                d->componentPoint->connect(d->controllerPoint);
                d->controllerPoint->connect(d->componentPoint);
            }
            MemoryStream s;
            if (d->component->getState(&s) == kResultOk) {
                s.pos = 0;
                d->controller->setComponentState(&s);
            }
        }
        d->controller->setComponentHandler(d.get());
    }
    return std::unique_ptr<Vst3Plugin>(new Vst3Plugin(std::move(d)));
}

QString Vst3Plugin::name() const
{
    return d->name;
}

bool Vst3Plugin::prepare(double sampleRate, int maxBlock)
{
    std::lock_guard lock(d->procMutex);
    if (d->active) {
        d->processor->setProcessing(false);
        d->component->setActive(false);
        d->active = false;
    }
    Vst::SpeakerArrangement stereo = Vst::SpeakerArr::kStereo;
    const int32 inputs = d->component->getBusCount(Vst::kAudio, Vst::kInput), outputs = d->component->getBusCount(Vst::kAudio, Vst::kOutput);
    if (outputs < 1)
        return false;
    d->processor->setBusArrangements(&stereo, inputs > 0 ? 1 : 0, &stereo, 1); // (a plugin may refuse: its own layout then)
    for (int32 i = 0; i < inputs; ++i)
        d->component->activateBus(Vst::kAudio, Vst::kInput, i, i == 0);
    for (int32 i = 0; i < outputs; ++i)
        d->component->activateBus(Vst::kAudio, Vst::kOutput, i, i == 0);
    Vst::BusInfo info{};
    d->inChannels = inputs > 0 && d->component->getBusInfo(Vst::kAudio, Vst::kInput, 0, info) == kResultOk ? info.channelCount : 0;
    d->outChannels = d->component->getBusInfo(Vst::kAudio, Vst::kOutput, 0, info) == kResultOk ? info.channelCount : 2;
    d->maxBlock = std::max(1, maxBlock);
    d->inBuf.assign(size_t(std::max(1, d->inChannels)) * d->maxBlock, 0.0f);
    d->outBuf.assign(size_t(std::max(1, d->outChannels)) * d->maxBlock, 0.0f);
    d->rate = sampleRate;
    Vst::ProcessSetup setup{Vst::kRealtime, Vst::kSample32, d->maxBlock, sampleRate};
    if (d->processor->setupProcessing(setup) != kResultOk)
        return false;
    d->component->setActive(true);
    d->processor->setProcessing(true);
    d->active = true;
    return true;
}

void Vst3Plugin::process(float* stereo, int frames)
{
    std::unique_lock lock(d->procMutex, std::try_to_lock); // (the main thread has it: this block goes through as it is)
    if (!lock.owns_lock() || !d->active)
        return;
    for (int done = 0; done < frames;) {
        const int n = std::min(frames - done, d->maxBlock);
        float* io = stereo + size_t(done) * 2;
        for (int c = 0; c < d->inChannels; ++c) // stereo to the plugin's channels (mono: both mixed)
            for (int i = 0; i < n; ++i)
                d->inBuf[size_t(c) * d->maxBlock + i] = d->inChannels == 1 ? 0.5f * (io[i * 2] + io[i * 2 + 1]) : io[i * 2 + std::min(c, 1)];
        d->run(n, true);
        if (d->outChannels > 0)
            for (int i = 0; i < n; ++i) {
                io[i * 2] = d->outBuf[size_t(i)];
                io[i * 2 + 1] = d->outBuf[size_t(std::min(d->outChannels - 1, 1)) * d->maxBlock + i];
            }
        done += n;
    }
}

int Vst3Plugin::latency() const
{
    return d->active ? int(d->processor->getLatencySamples()) : 0;
}

QByteArray Vst3Plugin::state() const
{
    std::lock_guard lock(d->procMutex);
    MemoryStream s;
    return d->component->getState(&s) == kResultOk ? s.data : QByteArray();
}

bool Vst3Plugin::setState(const QByteArray& state)
{
    std::lock_guard lock(d->procMutex);
    MemoryStream s;
    s.data = state;
    if (d->component->setState(&s) != kResultOk)
        return false;
    if (d->controller && !d->controllerIsComponent) {
        s.pos = 0;
        d->controller->setComponentState(&s);
    }
    return true;
}

bool Vst3Plugin::hasEditor() const
{
    return d->controller != nullptr;
}

QSize Vst3Plugin::openEditor(void* parentWindow)
{
    closeEditor();
    if (!d->controller)
        return {};
    d->view = d->controller->createView(Vst::ViewType::kEditor);
    if (!d->view || d->view->isPlatformTypeSupported(kPlatformTypeHWND) != kResultTrue) {
        releaseInto(d->view);
        return {};
    }
    d->view->setFrame(d.get());
    if (d->view->attached(parentWindow, kPlatformTypeHWND) != kResultOk) {
        releaseInto(d->view);
        return {};
    }
    ViewRect r{};
    d->view->getSize(&r);
    return QSize(r.getWidth(), r.getHeight());
}

void Vst3Plugin::closeEditor()
{
    if (!d->view)
        return;
    d->view->setFrame(nullptr);
    d->view->removed();
    releaseInto(d->view);
}

void Vst3Plugin::setEditorSize(QSize size)
{
    if (!d->view)
        return;
    ViewRect r(0, 0, size.width(), size.height());
    if (d->view->canResize() == kResultTrue && d->view->checkSizeConstraint(&r) == kResultTrue)
        d->view->onSize(&r);
}

bool Vst3Plugin::flushEdits()
{
    bool pending;
    {
        std::lock_guard lock(d->editMutex);
        pending = !d->edits.empty();
    }
    if (pending) { // (what the audio thread hasn't taken yet)
        std::lock_guard lock(d->procMutex);
        if (d->active)
            d->run(0, false); // (a call with no audio delivers parameter changes)
        else
            d->takeEdits();
    }
    return d->touched.exchange(false) || pending;
}

QString Vst3Plugin::knownState() const
{
    std::lock_guard lock(d->editMutex);
    return d->knownState;
}

void Vst3Plugin::setKnownState(const QString& state)
{
    std::lock_guard lock(d->editMutex);
    d->knownState = state;
}

double Vst3Plugin::preparedRate() const
{
    return d->rate;
}

void Vst3Plugin::deliverOutputs()
{
    std::map<Vst::ParamID, Vst::ParamValue> values;
    {
        std::lock_guard lock(d->editMutex);
        values.swap(d->outValues);
    }
    if (d->controller)
        for (const auto& [id, value] : values)
            d->controller->setParamNormalized(id, value);
}

#else // no VST3 in this build

struct Vst3Plugin::Impl {};
Vst3Plugin::Vst3Plugin(std::unique_ptr<Impl> impl) : d(std::move(impl)) {}
Vst3Plugin::~Vst3Plugin() = default;
bool vst3Available() { return false; }
QStringList vst3InstalledPlugins() { return {}; }
QStringList vst3EffectClasses(const QString&, QString* error)
{
    if (error)
        *error = QStringLiteral("this build has no VST3 support");
    return {};
}
std::unique_ptr<Vst3Plugin> Vst3Plugin::open(const QString&, const QString&, QString* error)
{
    if (error)
        *error = QStringLiteral("this build has no VST3 support");
    return nullptr;
}
QString Vst3Plugin::name() const { return {}; }
bool Vst3Plugin::prepare(double, int) { return false; }
void Vst3Plugin::process(float*, int) {}
int Vst3Plugin::latency() const { return 0; }
QByteArray Vst3Plugin::state() const { return {}; }
bool Vst3Plugin::setState(const QByteArray&) { return false; }
bool Vst3Plugin::hasEditor() const { return false; }
QSize Vst3Plugin::openEditor(void*) { return {}; }
void Vst3Plugin::closeEditor() {}
void Vst3Plugin::setEditorSize(QSize) {}
bool Vst3Plugin::flushEdits() { return false; }
void Vst3Plugin::deliverOutputs() {}
QString Vst3Plugin::knownState() const { return {}; }
void Vst3Plugin::setKnownState(const QString&) {}
double Vst3Plugin::preparedRate() const { return 0; }

#endif

namespace vst3 {
namespace {
thread_local bool t_realtime = false;
struct Live {
    QString path, className;
    std::weak_ptr<Vst3Plugin> plugin;
};
std::mutex g_liveMutex;
std::map<std::pair<const void*, int>, Live> g_live;
} // namespace

void setRealtimeThread(bool on) { t_realtime = on; }
bool isRealtimeThread() { return t_realtime; }

void onMainThread(std::function<void()> fn)
{
    QCoreApplication* app = QCoreApplication::instance();
    if (!app || QThread::currentThread() == app->thread()) {
        fn();
        return;
    }
    QMetaObject::invokeMethod(app, std::move(fn), Qt::QueuedConnection);
}

// A plugin made here is deleted on the main thread too, whichever thread lets go of it last.
std::shared_ptr<Vst3Plugin> shared(std::unique_ptr<Vst3Plugin> p)
{
    return std::shared_ptr<Vst3Plugin>(p.release(), [](Vst3Plugin* raw) { onMainThread([raw] { delete raw; }); });
}

std::shared_ptr<Vst3Plugin> livePlugin(const void* session, int effectId, const QString& path, const QString& className)
{
    std::lock_guard lock(g_liveMutex);
    const auto it = g_live.find({session, effectId});
    if (it == g_live.end() || it->second.path != path || it->second.className != className)
        return nullptr;
    return it->second.plugin.lock();
}

void setLivePlugin(const void* session, int effectId, const QString& path, const QString& className, std::shared_ptr<Vst3Plugin> p)
{
    std::lock_guard lock(g_liveMutex);
    for (auto it = g_live.begin(); it != g_live.end();) // (those nothing holds any more)
        it = it->second.plugin.expired() ? g_live.erase(it) : std::next(it);
    g_live[{session, effectId}] = Live{path, className, p};
}

// Made, prepared and given its state: on the main thread (the caller's job).
std::shared_ptr<Vst3Plugin> make(const QString& path, const QString& className, const QString& state, double rate, QString* error)
{
    std::unique_ptr<Vst3Plugin> p = Vst3Plugin::open(path, className, error);
    if (!p)
        return nullptr;
    p->prepare(rate, 1024);
    if (!state.isEmpty())
        p->setState(QByteArray::fromBase64(state.toLatin1()));
    p->setKnownState(state);
    return shared(std::move(p));
}

std::shared_ptr<Vst3Plugin> makeLivePlugin(const void* session, int effectId, const QString& path, const QString& className,
                                           const QString& state, QString* error)
{
    if (auto p = livePlugin(session, effectId, path, className))
        return p;
    auto p = make(path, className, state, 48000, error);
    if (p)
        setLivePlugin(session, effectId, path, className, p);
    return p;
}

namespace {
// Work for the main thread that another thread waits for, or (realtime) only checks on.
struct Job {
    std::mutex mutex;
    bool started = false, done = false, cancelled = false;
    std::shared_ptr<Vst3Plugin> plugin;
};

// Waits for a job given to the main thread; false if the main thread didn't take it up within two seconds (it is
// busy, perhaps waiting for this thread): the job is called off, and the caller does the work itself.
bool waitFor(const std::shared_ptr<Job>& job)
{
    using namespace std::chrono;
    const auto from = steady_clock::now();
    for (;;) {
        {
            std::lock_guard lock(job->mutex);
            if (job->done)
                return true;
            if (!job->started && steady_clock::now() - from > seconds(2)) {
                job->cancelled = true;
                return false;
            }
        }
        std::this_thread::sleep_for(milliseconds(2));
    }
}

// Runs fn on the main thread and waits for it (with waitFor's way out); true if it ran there.
bool onMainThreadAndWait(const std::function<void()>& fn)
{
    QCoreApplication* app = QCoreApplication::instance();
    if (!app || QThread::currentThread() == app->thread()) {
        fn();
        return true;
    }
    auto job = std::make_shared<Job>();
    QMetaObject::invokeMethod(app, [job, fn] {
        {
            std::lock_guard lock(job->mutex);
            if (job->cancelled)
                return;
            job->started = true;
        }
        fn();
        std::lock_guard lock(job->mutex);
        job->done = true;
    }, Qt::QueuedConnection);
    return waitFor(job);
}
} // namespace
} // namespace vst3

namespace {

// The a_vst3 effect: the plugin named in its settings (again when they change), made and given its state on the main
// thread. The playback engine's is the editor's live one (its window shows it); there the sound goes through until it
// is ready, elsewhere (renders, measuring) it is waited for.
class Vst3Processor : public AudioProcessor {
public:
    ~Vst3Processor() override
    {
        cancel();
    }
    void bind(int effectId, const void* session) override
    {
        m_effectId = effectId;
        m_session = session;
    }
    void reset(int sampleRate) override
    {
        const bool changed = sampleRate != m_rate;
        m_rate = sampleRate;
        if (!m_plugin || !changed)
            return; // (a seek: not started again, which takes some plugins a while)
        auto again = [p = m_plugin, rate = m_rate] { p->prepare(rate, 1024); };
        if (vst3::isRealtimeThread())
            vst3::onMainThread(again);
        else if (!vst3::onMainThreadAndWait(again))
            again();
    }
    void process(float* stereo, int frames, const Params& p) override
    {
        const QString path = p.text(QStringLiteral("plugin")), cls = p.text(QStringLiteral("class"));
        const QString state = p.text(QStringLiteral("state"));
        if (path != m_path || cls != m_class) {
            m_path = path;
            m_class = cls;
            m_state = state;
            m_plugin.reset();
            cancel();
            if (!path.isEmpty())
                load(state);
        }
        if (m_job && !adopt())
            return; // (not ready yet: the sound goes through)
        if (!m_plugin)
            return;
        if (state != m_state) { // (undo, a preset, another project's state: not one its window just saved)
            m_state = state;
            if (state != m_plugin->knownState()) {
                m_plugin->setKnownState(state);
                auto set = [p = m_plugin, state] {
                    if (!state.isEmpty())
                        p->setState(QByteArray::fromBase64(state.toLatin1()));
                };
                if (vst3::isRealtimeThread())
                    vst3::onMainThread(set);
                else if (!vst3::onMainThreadAndWait(set))
                    set();
            }
        }
        const float mix = float(std::clamp(p.num(QStringLiteral("mix")), 0.0, 1.0));
        if (mix < 1.0f)
            m_dry.assign(stereo, stereo + size_t(frames) * 2);
        m_plugin->process(stereo, frames);
        if (mix < 1.0f)
            for (size_t i = 0; i < size_t(frames) * 2; ++i)
                stereo[i] = m_dry[i] + (stereo[i] - m_dry[i]) * mix;
    }
    int latency(const Params&) override { return m_plugin ? m_plugin->latency() : 0; }

private:
    void cancel()
    {
        if (m_job) {
            std::lock_guard lock(m_job->mutex);
            m_job->cancelled = true;
        }
        m_job.reset();
    }
    // Asks the main thread for the plugin: the editor's live one when this is the playback engine's.
    void load(const QString& state)
    {
        auto job = std::make_shared<vst3::Job>();
        const bool live = vst3::isRealtimeThread() && m_session;
        auto work = [job, live, session = m_session, id = m_effectId, path = m_path, cls = m_class, state, rate = m_rate] {
            {
                std::lock_guard lock(job->mutex);
                if (job->cancelled)
                    return;
                job->started = true;
            }
            std::shared_ptr<Vst3Plugin> p = live ? vst3::livePlugin(session, id, path, cls) : nullptr;
            if (p && p->preparedRate() != rate)
                p->prepare(rate, 1024);
            if (!p) {
                p = vst3::make(path, cls, state, rate, nullptr);
                if (p && live)
                    vst3::setLivePlugin(session, id, path, cls, p);
            }
            std::lock_guard lock(job->mutex);
            job->plugin = p;
            job->done = true;
        };
        m_job = job;
        QCoreApplication* app = QCoreApplication::instance();
        if (!app || QThread::currentThread() == app->thread()) {
            work();
            return;
        }
        QMetaObject::invokeMethod(app, work, Qt::QueuedConnection);
        if (!vst3::isRealtimeThread() && !vst3::waitFor(job)) { // (the main thread is busy: made here)
            m_job.reset();
            m_plugin = vst3::make(m_path, m_class, state, m_rate, nullptr);
        }
    }
    // The plugin the main thread made, once it's ready; false until then.
    bool adopt()
    {
        const std::shared_ptr<vst3::Job> job = m_job; // (kept until the lock is let go)
        std::lock_guard lock(job->mutex);
        if (!job->done)
            return false;
        m_plugin = job->plugin;
        if (m_plugin)
            m_state = m_plugin->knownState();
        m_job.reset();
        return true;
    }

    int m_rate = 48000;
    int m_effectId = 0;
    const void* m_session = nullptr;
    QString m_path, m_class, m_state;
    std::shared_ptr<Vst3Plugin> m_plugin;
    std::shared_ptr<vst3::Job> m_job;
    std::vector<float> m_dry;
};

} // namespace

std::unique_ptr<AudioProcessor> createVst3Processor()
{
    return std::make_unique<Vst3Processor>();
}
