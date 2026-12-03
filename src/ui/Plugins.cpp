#include "ui/Plugins.h"

#include "core/Brand.h"
#include "core/Vst3Host.h"
#include "ui/McpServer.h"
#include "ui/Theme.h"

#include <QApplication>
#include <QCheckBox>
#include <QColorDialog>
#include <QComboBox>
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QDirIterator>
#include <QDoubleSpinBox>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QElapsedTimer>
#include <QFontDatabase>
#include <QImage>
#include <QKeyEvent>
#include <QPainter>
#include <QPainterPath>
#include <QTimer>
#include <QHBoxLayout>
#include <QJSEngine>
#include <QJsonDocument>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSettings>
#include <QVBoxLayout>
#include <QVersionNumber>

#include <algorithm>
#include <cmath>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <map>
#include <mutex>
#include <thread>

namespace plugins {

namespace {

constexpr qint64 kMostScriptBytes = 1024 * 1024;     // a script, plugin.json
constexpr qint64 kMostReadBytes = 16 * 1024 * 1024;  // mvp.readText
constexpr int kScriptSeconds = 20;                   // the script's own time (the commands it calls don't count)

QByteArray readSmall(const QString& path, qint64 most, QString* error)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) {
        *error = f.errorString();
        return {};
    }
    if (f.size() > most) {
        *error = QStringLiteral("too big (over %1 KB)").arg(most / 1024);
        return {};
    }
    return f.readAll();
}

// The script's own file, inside its plugin's folder.
QString scriptPath(const Plugin& p, const QString& script)
{
    const QString path = QFileInfo(QDir(p.folder).filePath(script)).canonicalFilePath();
    const QString root = QFileInfo(p.folder).canonicalFilePath();
    return !path.isEmpty() && path.startsWith(root + QLatin1Char('/')) ? path : QString();
}

#ifdef Q_OS_WIN
constexpr Qt::CaseSensitivity kPathCase = Qt::CaseInsensitive;
#else
constexpr Qt::CaseSensitivity kPathCase = Qt::CaseSensitive;
#endif

// \\server\share, //server or \\?\UNC\...: even looking to see whether one is there connects to another computer
// (and hands it the Windows sign-in), so these are compared as text only.
bool isNetworkPath(const QString& p)
{
    return p.size() > 1 && (p[0] == u'\\' || p[0] == u'/') && (p[1] == u'\\' || p[1] == u'/');
}

// A path as the sandbox compares it: the real file (links and ".." resolved; empty when it isn't there), or, for a
// network path, its text tidied.
QString realPath(const QString& p)
{
    const QString path = QDir::fromNativeSeparators(p);
    return isNetworkPath(p) ? QDir::cleanPath(path) : QFileInfo(path).canonicalFilePath();
}

// Where a file may be written (it needn't be there yet).
QString writePath(const QString& p)
{
    const QString path = QDir::fromNativeSeparators(p);
    return QDir::cleanPath(isNetworkPath(p) ? path : QFileInfo(path).absoluteFilePath());
}

bool samePath(const QString& a, const QString& b) { return !a.isEmpty() && a.compare(b, kPathCase) == 0; }

bool inside(const QString& path, const QString& folder)
{
    if (folder.isEmpty())
        return false;
    return path.startsWith(folder.endsWith(u'/') ? folder : folder + u'/', kPathCase);
}

// JSON as plain JavaScript objects and arrays (JSON.parse): every array method works on them, and the same object
// read twice is the same object (QJSEngine's own conversion of a QVariant gives wrappers that are neither).
QJSValue fromJson(QJSEngine& engine, const QJsonValue& value)
{
    const QByteArray text = value.isObject() ? QJsonDocument(value.toObject()).toJson(QJsonDocument::Compact)
                            : value.isArray() ? QJsonDocument(value.toArray()).toJson(QJsonDocument::Compact)
                                              : QJsonDocument(QJsonArray{value}).toJson(QJsonDocument::Compact);
    QJSValue parsed = engine.globalObject().property(QStringLiteral("JSON")).property(QStringLiteral("parse")).call({QString::fromUtf8(text)});
    return value.isObject() || value.isArray() ? parsed : parsed.property(0);
}

// What a script sees as `mvp` (its methods; the script never gets this object itself).
class Api : public QObject {
    Q_OBJECT
public:
    Api(QJSEngine& engine, McpServer& server, const Access& access, const QString& pluginFolder, std::function<void()> rollback,
        QStringList* log, std::function<void(bool)> scriptTime)
        : m_engine(engine), m_server(server), m_rollback(std::move(rollback)), m_log(log), m_scriptTime(std::move(scriptTime))
    {
        for (const QString& f : access.read)
            m_files << realPath(f);
        for (const QString& f : access.folders)
            m_folders << realPath(f);
        for (const QString& f : access.write)
            m_writes << writePath(f);
        m_own << realPath(QCoreApplication::applicationDirPath()) << realPath(pluginFolder);
        for (const QString& d : vst3Folders()) // (the installed VST3 plugins, for a_vst3: no other DLL is ever loaded)
            m_own << realPath(d);
    }

    // One of the program's commands (the AI Control tools), its answer as an object. Throws when it fails, or when
    // the command would go beyond what the form allows.
    Q_INVOKABLE QJSValue call(const QString& tool, const QJSValue& args = QJSValue())
    {
        const QJsonObject a = QJsonObject::fromVariantMap(args.toVariant().toMap());
        if (const QString no = refusal(tool, a); !no.isEmpty()) {
            m_engine.throwError(QJSValue::GenericError, no);
            return {};
        }
        QString error;
        const QJsonValue result = command(tool, a, &error);
        if (!error.isEmpty()) {
            m_engine.throwError(QJSValue::GenericError, QStringLiteral("%1: %2").arg(tool, error));
            return {};
        }
        return result.isString() ? QJSValue(result.toString()) : fromJson(m_engine, result);
    }

    // A text file the user chose in the form, or one in a folder chosen there (no others).
    Q_INVOKABLE QJSValue readText(const QString& path)
    {
        const QString real = realPath(path);
        if (isNetworkPath(path) || !chosen(real)) {
            m_engine.throwError(QJSValue::GenericError,
                                QStringLiteral("readText: only a file chosen in the form, or in a folder chosen there, can be read (%1)").arg(path));
            return {};
        }
        QString error;
        const QByteArray bytes = readSmall(real, kMostReadBytes, &error);
        if (!error.isEmpty()) {
            m_engine.throwError(QJSValue::GenericError, QStringLiteral("readText: %1: %2").arg(path, error));
            return {};
        }
        return QJSValue(QString::fromUtf8(bytes));
    }

    // The files in a folder chosen in the form (full paths, sorted by name), those matching the patterns
    // (["*.jpg", "*.png"]; none: all of them).
    Q_INVOKABLE QJSValue listFolder(const QString& path, const QStringList& patterns = {})
    {
        const QString real = realPath(path);
        if (isNetworkPath(path) || !std::any_of(m_folders.begin(), m_folders.end(), [&](const QString& d) { return samePath(real, d); })) {
            m_engine.throwError(QJSValue::GenericError, QStringLiteral("listFolder: only a folder chosen in the form can be listed (%1)").arg(path));
            return {};
        }
        QJsonArray out;
        for (const QFileInfo& f : QDir(real).entryInfoList(patterns, QDir::Files, QDir::Name | QDir::IgnoreCase))
            out.append(f.absoluteFilePath());
        return fromJson(m_engine, out);
    }

    // Writes a text file (UTF-8): only the one a save field of the form named.
    Q_INVOKABLE void writeText(const QString& path, const QString& text)
    {
        if (!mayWrite(path)) {
            m_engine.throwError(QJSValue::GenericError, QStringLiteral("writeText: only the file a save field names can be written (%1)").arg(path));
            return;
        }
        const QByteArray bytes = text.toUtf8();
        QSaveFile f(writePath(path));
        if (bytes.size() > kMostReadBytes || !f.open(QIODevice::WriteOnly) || f.write(bytes) != bytes.size() || !f.commit())
            m_engine.throwError(QJSValue::GenericError,
                                QStringLiteral("writeText: %1: %2").arg(path, bytes.size() > kMostReadBytes ? QStringLiteral("over 16 MB") : f.errorString()));
    }

    // Takes back everything this run has changed so far (e.g. after queueing a render of a changed copy).
    Q_INVOKABLE void rollback()
    {
        if (m_rollback)
            m_rollback();
    }

    // A line for the status bar (and the log shown if the script fails).
    Q_INVOKABLE void log(const QString& text)
    {
        if (m_log)
            *m_log << text;
    }

    // The commands mvp.call takes: [{name, description, inputSchema}].
    Q_INVOKABLE QJSValue tools() { return fromJson(m_engine, McpServer::toolList()); }

private:
    // A command's answer as JSON (or its text), or the error.
    QJsonValue command(const QString& tool, const QJsonObject& args, QString* error)
    {
        const QJsonObject message{{QStringLiteral("jsonrpc"), QStringLiteral("2.0")},
                                  {QStringLiteral("id"), 1},
                                  {QStringLiteral("method"), QStringLiteral("tools/call")},
                                  {QStringLiteral("params"), QJsonObject{{QStringLiteral("name"), tool}, {QStringLiteral("arguments"), args}}}};
        m_scriptTime(false);
        const QJsonObject response = m_server.handle(message);
        m_scriptTime(true);
        if (response.contains(QStringLiteral("error"))) {
            *error = response[QStringLiteral("error")][QStringLiteral("message")].toString();
            return {};
        }
        const QJsonObject result = response[QStringLiteral("result")].toObject();
        QString text;
        for (const QJsonValue c : result[QStringLiteral("content")].toArray())
            if (c[QStringLiteral("type")].toString() == QLatin1String("text"))
                text += c[QStringLiteral("text")].toString();
        if (result[QStringLiteral("isError")].toBool()) {
            *error = text;
            return {};
        }
        if (result.contains(QStringLiteral("structuredContent")))
            return result[QStringLiteral("structuredContent")];
        // A picture (get_frame, get_live_frame): what it says, and the picture as a small grid of pixels a script can
        // look at (64 across at most: brightness, colour, where things are), as {caption, width, height, rgb: [r, g, b, ...]}.
        for (const QJsonValue c : result[QStringLiteral("content")].toArray())
            if (c[QStringLiteral("type")].toString() == QLatin1String("image")) {
                QImage picture = QImage::fromData(QByteArray::fromBase64(c[QStringLiteral("data")].toString().toLatin1()));
                if (picture.isNull())
                    break;
                if (picture.width() > 64)
                    picture = picture.scaledToWidth(64, Qt::SmoothTransformation);
                picture = picture.convertToFormat(QImage::Format_RGB888);
                QJsonArray rgb;
                for (int y = 0; y < picture.height(); ++y) {
                    const uchar* line = picture.constScanLine(y);
                    for (int x = 0; x < picture.width() * 3; ++x)
                        rgb.append(int(line[x]));
                }
                return QJsonObject{{QStringLiteral("caption"), text},
                                   {QStringLiteral("width"), picture.width()},
                                   {QStringLiteral("height"), picture.height()},
                                   {QStringLiteral("rgb"), rgb}};
            }
        QJsonParseError err;
        const QJsonDocument doc = QJsonDocument::fromJson(text.toUtf8(), &err);
        if (err.error == QJsonParseError::NoError)
            return doc.isArray() ? QJsonValue(doc.array()) : QJsonValue(doc.object());
        return text;
    }

    // Why a command may not run with these arguments (empty: it may). A plugin is someone else's code: it works on
    // the open project, opens only what the form chose (or the program's and its own files, or media already in the
    // project), writes only a save field's file, and doesn't go online or turn on a camera or microphone.
    QString refusal(const QString& tool, const QJsonObject& a)
    {
        static const QStringList refused{
            QStringLiteral("new_project"), QStringLiteral("open_project"), QStringLiteral("undo"), QStringLiteral("redo"), // (the run is one undo step of the open project)
            QStringLiteral("youtube_clip"), QStringLiteral("ai_components"), // (they go online)
            QStringLiteral("collect_project"),                               // (copies all the media to any folder)
            QStringLiteral("set_live_source")};                              // (cameras, microphones, screens)
        const QString action = a[QStringLiteral("action")].toString();
        if (refused.contains(tool))
            return QStringLiteral("%1 isn't available to plugins").arg(tool);
        if (tool == QLatin1String("live_action")
            && QStringList{QStringLiteral("start"), QStringLiteral("record"), QStringLiteral("save_replay")}.contains(action))
            return QStringLiteral("live_action %1 isn't available to plugins (it turns on the camera, the microphone or a recording)").arg(action);
        if (tool == QLatin1String("live_switcher") && a.contains(QStringLiteral("inputs")))
            return QStringLiteral("live_switcher inputs isn't available to plugins (it opens cameras and screens)");
        if (tool == QLatin1String("render_queue") && a.contains(QStringLiteral("project_file")))
            return QStringLiteral("render_queue project_file isn't available to plugins (only the open project)");
        if (tool == QLatin1String("deliver") && a.contains(QStringLiteral("folder")))
            return QStringLiteral("deliver folder isn't available to plugins (the outputs go where the user set)");
        if (tool == QLatin1String("presets") && action == QLatin1String("remove"))
            return QStringLiteral("presets remove isn't available to plugins (undo can't bring a preset back)");
        // The one argument a command writes to.
        QString writes;
        if (QStringList{QStringLiteral("render"), QStringLiteral("render_queue"), QStringLiteral("save_project"), QStringLiteral("youtube_publish")}.contains(tool)
            || (tool == QLatin1String("captions") && action == QLatin1String("export"))
            || (tool == QLatin1String("graphics_overlay") && action == QLatin1String("export_template")))
            writes = QStringLiteral("path");
        else if (tool == QLatin1String("get_frame"))
            writes = QStringLiteral("save_to");
        const bool writesAFile = !writes.isEmpty() && a.contains(writes);
        if (writesAFile && !mayWrite(a[writes].toString()))
            return QStringLiteral("%1: only the file a save field names can be written (%2)").arg(tool, a[writes].toString());
        if (a[QStringLiteral("overwrite")].toBool() && !writesAFile)
            return QStringLiteral("%1: overwrite isn't available to plugins here (only the file a save field names can be replaced)").arg(tool);
        for (auto it = a.begin(); it != a.end(); ++it)
            if (it.key() != writes || !writesAFile)
                if (QString why = opens(tool, it.key(), *it); !why.isEmpty())
                    return why;
        return {};
    }

    // Every file path in an argument (at any depth: effect settings, scene layers) must be one the plugin may open.
    QString opens(const QString& tool, const QString& key, const QJsonValue& v)
    {
        if (v.isArray()) {
            for (const QJsonValue x : v.toArray())
                if (QString why = opens(tool, key, x); !why.isEmpty())
                    return why;
        } else if (v.isObject()) {
            const QJsonObject o = v.toObject();
            for (auto it = o.begin(); it != o.end(); ++it)
                if (QString why = opens(tool, it.key(), *it); !why.isEmpty())
                    return why;
        } else if (v.isString() && looksLikeAPath(key, v.toString()) && !mayRead(v.toString())) {
            return QStringLiteral("%1: %2 isn't a file this plugin may open (only files and folders chosen in its form, the program's "
                                  "and the plugin's own files, and media already in the project)")
                .arg(tool, v.toString());
        }
        return {};
    }

    static bool looksLikeAPath(const QString& key, const QString& s)
    {
        static const QStringList keys{QStringLiteral("path"),         QStringLiteral("paths"),   QStringLiteral("file"),
                                      QStringLiteral("files"),        QStringLiteral("destination"), QStringLiteral("save_to"),
                                      QStringLiteral("project_file"), QStringLiteral("plugin")};
        if (s.isEmpty())
            return false;
        if (keys.contains(key) || isNetworkPath(s) || s.startsWith(QLatin1String("file:"), Qt::CaseInsensitive))
            return true;
        // (any other words are a path when they name a file on this computer: "C:\...", "/...")
        static const QRegularExpression drive(QStringLiteral("^[A-Za-z]:[\\\\/]"));
        return (drive.match(s).hasMatch() || s.startsWith(u'/')) && QFileInfo::exists(s);
    }

    // Chosen in the form: the file, or inside the folder.
    bool chosen(const QString& real) const
    {
        return std::any_of(m_files.begin(), m_files.end(), [&](const QString& f) { return samePath(real, f); })
               || std::any_of(m_folders.begin(), m_folders.end(), [&](const QString& d) { return inside(real, d); });
    }

    bool mayRead(const QString& path)
    {
        if (path.startsWith(QLatin1String("file:"), Qt::CaseInsensitive))
            return false; // (paths are given as paths)
        const QString real = realPath(path);
        if (real.isEmpty())
            return false;
        if (chosen(real) || std::any_of(m_writes.begin(), m_writes.end(), [&](const QString& w) { return samePath(real, w); })
            || (!isNetworkPath(path) && std::any_of(m_own.begin(), m_own.end(), [&](const QString& d) { return inside(real, d); })))
            return true;
        if (!m_mediaRead) { // (the project's own media, looked up once a run)
            m_mediaRead = true;
            QString error;
            for (const QJsonValue m : command(QStringLiteral("get_project"), {}, &error)[QStringLiteral("media")].toArray())
                m_media << realPath(m[QStringLiteral("path")].toString());
        }
        return std::any_of(m_media.begin(), m_media.end(), [&](const QString& m) { return samePath(real, m); });
    }

    bool mayWrite(const QString& path) const
    {
        const QString w = writePath(path);
        return !path.startsWith(QLatin1String("file:"), Qt::CaseInsensitive)
               && std::any_of(m_writes.begin(), m_writes.end(), [&](const QString& x) { return samePath(w, x); });
    }

    QJSEngine& m_engine;
    McpServer& m_server;
    QStringList m_files, m_folders, m_writes, m_own, m_media;
    bool m_mediaRead = false;
    std::function<void()> m_rollback;
    QStringList* m_log;
    std::function<void(bool)> m_scriptTime;
};

// Stops a script that has run kScriptSeconds of its own time (a loop that never ends): only while it is running, not
// while one of its commands is.
class Watchdog {
public:
    explicit Watchdog(QJSEngine& engine, std::chrono::milliseconds budget = std::chrono::seconds(kScriptSeconds))
        : m_thread([this, &engine, budget] {
        std::unique_lock lock(m_mutex);
        auto since = std::chrono::steady_clock::now();
        while (!m_stop) {
            m_wake.wait_for(lock, std::chrono::milliseconds(50));
            const auto now = std::chrono::steady_clock::now();
            if (m_running)
                m_used += now - since;
            since = now;
            if (m_used > budget) {
                engine.setInterrupted(true); // (thread safe)
                return;
            }
        }
    }) {}
    ~Watchdog()
    {
        {
            std::lock_guard lock(m_mutex);
            m_stop = true;
        }
        m_wake.notify_all();
        m_thread.join();
    }
    void running(bool on)
    {
        std::lock_guard lock(m_mutex);
        m_running = on;
    }
    // A new call of a script that stays running (a canvas): its time starts again.
    void restart()
    {
        std::lock_guard lock(m_mutex);
        m_used = {};
        m_running = true;
    }

private:
    std::mutex m_mutex;
    std::condition_variable m_wake;
    std::chrono::steady_clock::duration m_used{};
    bool m_stop = false, m_running = true;
    std::thread m_thread; // (last: it starts once the rest is ready)
};

QString settingsKey(const Plugin& p, int command) { return QStringLiteral("plugins/values/%1/%2").arg(p.id).arg(command); }

} // namespace

bool enabled(const QString& id) { return QSettings().value(QStringLiteral("plugins/enabled/%1").arg(id), false).toBool(); }

void setEnabled(const QString& id, bool on) { QSettings().setValue(QStringLiteral("plugins/enabled/%1").arg(id), on); }

// (under the program's own name: not the old Montage folder that brand::storageLocation keeps for big data)
QString userFolder() { return QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + QStringLiteral("/plugins"); }

QString bundledFolder() { return QDir(QCoreApplication::applicationDirPath()).filePath(QStringLiteral("plugins")); }

bool read(const QString& folder, Plugin* out, QString* error)
{
    QString why;
    const QByteArray bytes = readSmall(QDir(folder).filePath(QStringLiteral("plugin.json")), kMostScriptBytes, &why);
    if (!why.isEmpty()) {
        *error = QStringLiteral("plugin.json: %1").arg(why);
        return false;
    }
    QJsonParseError err;
    const QJsonObject o = QJsonDocument::fromJson(bytes, &err).object();
    if (err.error != QJsonParseError::NoError) {
        *error = QStringLiteral("plugin.json: %1 (at character %2)").arg(err.errorString()).arg(err.offset);
        return false;
    }
    Plugin p;
    p.folder = QFileInfo(folder).absoluteFilePath();
    p.id = o[QStringLiteral("id")].toString();
    p.name = o[QStringLiteral("name")].toString(p.id);
    p.version = o[QStringLiteral("version")].toString();
    p.author = o[QStringLiteral("author")].toString();
    p.description = o[QStringLiteral("description")].toString();
    p.tab = o[QStringLiteral("tab")].toString().trimmed().left(40);
    static const QRegularExpression idShape(QStringLiteral("^[a-z0-9][a-z0-9._-]{0,63}$"));
    if (!idShape.match(p.id).hasMatch()) {
        *error = QStringLiteral("plugin.json: \"id\" must be lower-case letters, digits, '.', '-' or '_'");
        return false;
    }
    const QString needs = o[QStringLiteral("mvp")].toString();
    if (!needs.isEmpty() && QVersionNumber::fromString(QCoreApplication::applicationVersion()) < QVersionNumber::fromString(needs)) {
        *error = QStringLiteral("needs Mutant Video Producer %1 or later").arg(needs);
        return false;
    }
    static const QStringList types{QStringLiteral("file"),   QStringLiteral("files"),  QStringLiteral("folder"),
                                   QStringLiteral("save"),   QStringLiteral("choice"), QStringLiteral("number"),
                                   QStringLiteral("bool"),   QStringLiteral("text"),   QStringLiteral("color")};
    for (const QJsonValue cv : o[QStringLiteral("commands")].toArray()) {
        Command c;
        c.label = cv[QStringLiteral("label")].toString();
        c.script = cv[QStringLiteral("script")].toString();
        c.description = cv[QStringLiteral("description")].toString();
        c.onShow = cv[QStringLiteral("runOnShow")].toBool(false);
        if (c.label.isEmpty() || c.script.isEmpty()) {
            *error = QStringLiteral("plugin.json: every command needs a \"label\" and a \"script\"");
            return false;
        }
        if (scriptPath(p, c.script).isEmpty()) {
            *error = QStringLiteral("%1: not found in the plugin's folder").arg(c.script);
            return false;
        }
        for (const QJsonValue fv : cv[QStringLiteral("fields")].toArray()) {
            Field f;
            f.id = fv[QStringLiteral("id")].toString();
            f.label = fv[QStringLiteral("label")].toString(f.id);
            f.type = fv[QStringLiteral("type")].toString(QStringLiteral("text"));
            f.value = fv[QStringLiteral("default")];
            f.filter = fv[QStringLiteral("filter")].toString();
            f.min = fv[QStringLiteral("min")].toDouble(-1e9);
            f.max = fv[QStringLiteral("max")].toDouble(1e9);
            f.decimals = std::clamp(fv[QStringLiteral("decimals")].toInt(2), 0, 6);
            f.optional = fv[QStringLiteral("optional")].toBool(false);
            f.withFolder = fv[QStringLiteral("withFolder")].toBool(false);
            for (const QJsonValue v : fv[QStringLiteral("choices")].toArray())
                f.choices << v.toString();
            for (const QJsonValue v : fv[QStringLiteral("labels")].toArray())
                f.choiceLabels << v.toString();
            if (f.id.isEmpty() || !types.contains(f.type) || (f.type == QLatin1String("choice") && f.choices.isEmpty())) {
                *error = QStringLiteral("plugin.json: field \"%1\": needs an id, a type (%2) and, for a choice, its choices")
                             .arg(f.id, types.join(QStringLiteral(", ")));
                return false;
            }
            c.fields.push_back(f);
        }
        p.commands.push_back(c);
    }
    p.canvas = o[QStringLiteral("canvas")].toString();
    if (!p.canvas.isEmpty() && (p.tab.isEmpty() || scriptPath(p, p.canvas).isEmpty())) {
        *error = QStringLiteral("plugin.json: \"canvas\" needs a \"tab\" and a script in the plugin's folder");
        return false;
    }
    if (p.commands.empty() && p.canvas.isEmpty()) {
        *error = QStringLiteral("plugin.json: no commands");
        return false;
    }
    *out = p;
    return true;
}

std::vector<Plugin> load(QStringList* problems)
{
    std::vector<Plugin> out;
    std::map<QString, bool> seen;
    // (plugins put in the old Montage folder still load, after the user's folder and before the bundled ones)
    const QString legacy = brand::storageLocation(QStandardPaths::AppDataLocation) + QStringLiteral("/plugins");
    for (const auto& [root, bundled] : {std::pair{userFolder(), false}, std::pair{legacy == userFolder() ? QString() : legacy, false},
                                        std::pair{bundledFolder(), true}})
        for (const QFileInfo& dir : root.isEmpty() ? QFileInfoList() : QDir(root).entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name)) {
            if (!QFileInfo::exists(QDir(dir.filePath()).filePath(QStringLiteral("plugin.json"))))
                continue;
            Plugin p;
            QString error;
            if (!read(dir.filePath(), &p, &error)) {
                if (problems)
                    *problems << QStringLiteral("%1: %2").arg(dir.fileName(), error);
                continue;
            }
            if (seen[p.id])
                continue; // (the user's copy wins)
            seen[p.id] = true;
            p.bundled = bundled;
            out.push_back(p);
        }
    return out;
}

QString fingerprint(const Plugin& plugin)
{
    QCryptographicHash hash(QCryptographicHash::Sha256);
    QStringList files;
    QDirIterator it(plugin.folder, QDir::Files, QDirIterator::Subdirectories);
    while (it.hasNext())
        files << it.next();
    files.sort();
    const QDir root(plugin.folder);
    for (const QString& f : files) {
        hash.addData(root.relativeFilePath(f).toUtf8());
        QFile file(f);
        if (file.open(QIODevice::ReadOnly))
            hash.addData(&file);
    }
    return QString::fromLatin1(hash.result().toHex());
}

Form form(const Plugin& plugin, int command)
{
    const Command& c = plugin.commands[size_t(command)];
    const QJsonObject last = QJsonDocument::fromJson(QSettings().value(settingsKey(plugin, command)).toByteArray()).object();
    auto* box = new QWidget;
    auto* form = new QFormLayout(box);
    form->setContentsMargins(0, 0, 0, 0);
    std::vector<std::function<QJsonValue()>> values;
    std::vector<std::function<QString()>> problems;
    for (const Field& f : c.fields) {
        const QJsonValue start = last.contains(f.id) ? last[f.id] : f.value;
        const bool isPath = f.type == QLatin1String("file") || f.type == QLatin1String("files") || f.type == QLatin1String("folder")
                            || f.type == QLatin1String("save");
        if (isPath) {
            QStringList shown;
            if (start.isArray())
                for (const QJsonValue v : start.toArray())
                    shown << QDir::toNativeSeparators(v.toString());
            else if (!start.toString().isEmpty())
                shown << QDir::toNativeSeparators(start.toString());
            auto* row = new QWidget;
            auto* line = new QLineEdit(shown.join(QStringLiteral("; ")));
            if (f.optional)
                line->setPlaceholderText(QObject::tr("(optional)"));
            auto* browse = new QPushButton(QObject::tr("Browse..."));
            auto* h = new QHBoxLayout(row);
            h->setContentsMargins(0, 0, 0, 0);
            h->addWidget(line, 1);
            h->addWidget(browse);
            QObject::connect(browse, &QPushButton::clicked, box, [box, line, f] {
                const QString at = line->text().section(QLatin1Char(';'), 0, 0).trimmed();
                QStringList chosen;
                if (f.type == QLatin1String("file"))
                    chosen << QFileDialog::getOpenFileName(box, f.label, at, f.filter);
                else if (f.type == QLatin1String("files"))
                    chosen = QFileDialog::getOpenFileNames(box, f.label, at, f.filter);
                else if (f.type == QLatin1String("folder"))
                    chosen << QFileDialog::getExistingDirectory(box, f.label, at);
                else
                    chosen << QFileDialog::getSaveFileName(box, f.label, at, f.filter);
                chosen.removeAll(QString());
                if (!chosen.isEmpty()) {
                    for (QString& p : chosen)
                        p = QDir::toNativeSeparators(p);
                    line->setText(chosen.join(QStringLiteral("; ")));
                }
            });
            form->addRow(f.label, row);
            auto paths = [line] {
                QStringList out;
                for (const QString& p : line->text().split(QLatin1Char(';'), Qt::SkipEmptyParts))
                    if (!p.trimmed().isEmpty())
                        out << QDir::fromNativeSeparators(p.trimmed());
                return out;
            };
            if (f.type == QLatin1String("files"))
                values.push_back([paths] { return QJsonValue(QJsonArray::fromStringList(paths())); });
            else
                values.push_back([paths] { return QJsonValue(paths().value(0)); });
            problems.push_back([paths, f] {
                const QStringList p = paths();
                if (p.isEmpty())
                    return f.optional ? QString() : QObject::tr("%1: choose one").arg(f.label);
                for (const QString& one : p) {
                    const QFileInfo fi(one);
                    const bool ok = f.type == QLatin1String("folder") ? fi.isDir()
                                    : f.type == QLatin1String("save")  ? fi.absoluteDir().exists() && !fi.isDir()
                                                                       : fi.isFile();
                    if (!ok)
                        return QObject::tr("%1: %2 isn't there").arg(f.label, QDir::toNativeSeparators(one));
                }
                return QString();
            });
        } else if (f.type == QLatin1String("choice")) {
            auto* box = new QComboBox;
            for (int i = 0; i < f.choices.size(); ++i)
                box->addItem(i < f.choiceLabels.size() ? f.choiceLabels[i] : f.choices[i], f.choices[i]);
            box->setCurrentIndex(std::max(0, int(f.choices.indexOf(start.toString()))));
            form->addRow(f.label, box);
            values.push_back([box] { return QJsonValue(box->currentData().toString()); });
        } else if (f.type == QLatin1String("number")) {
            auto* spin = new QDoubleSpinBox;
            spin->setRange(f.min, f.max);
            spin->setDecimals(f.decimals);
            spin->setValue(start.toDouble());
            form->addRow(f.label, spin);
            values.push_back([spin] { return QJsonValue(spin->value()); });
        } else if (f.type == QLatin1String("bool")) {
            auto* box = new QCheckBox(f.label);
            box->setChecked(start.toBool());
            form->addRow(box);
            values.push_back([box] { return QJsonValue(box->isChecked()); });
        } else if (f.type == QLatin1String("color")) {
            auto* button = new QPushButton;
            auto show = [button](const QColor& colour) {
                button->setText(colour.name());
                button->setStyleSheet(QStringLiteral("QPushButton { background: %1; color: %2; }")
                                          .arg(colour.name(), colour.lightnessF() > 0.55 ? QStringLiteral("#000000") : QStringLiteral("#ffffff")));
            };
            const QColor first(start.toString());
            show(first.isValid() ? first : QColor(Qt::white));
            QObject::connect(button, &QPushButton::clicked, box, [box, button, show, label = f.label] {
                const QColor chosen = QColorDialog::getColor(QColor(button->text()), box, label);
                if (chosen.isValid())
                    show(chosen);
            });
            form->addRow(f.label, button);
            values.push_back([button] { return QJsonValue(button->text()); });
        } else {
            auto* line = new QLineEdit(start.toString());
            form->addRow(f.label, line);
            values.push_back([line] { return QJsonValue(line->text()); });
        }
        if (problems.size() < values.size())
            problems.push_back([] { return QString(); });
    }
    Form out;
    out.widget = box;
    out.check = [problems] {
        for (const auto& problem : problems)
            if (const QString p = problem(); !p.isEmpty())
                return p;
        return QString();
    };
    out.collect = [values, fields = c.fields, key = settingsKey(plugin, command)](QJsonObject* args, Access* access) {
        *args = {};
        *access = {};
        for (size_t i = 0; i < fields.size(); ++i) {
            const Field& f = fields[i];
            QJsonValue v = values[i]();
            // (a save path typed without an extension gets the filter's first, as the file dialog would give it)
            static const QRegularExpression firstExtension(QStringLiteral("\\*\\.(\\w+)"));
            if (const auto m = firstExtension.match(f.filter);
                f.type == QLatin1String("save") && m.hasMatch() && !v.toString().isEmpty() && QFileInfo(v.toString()).suffix().isEmpty())
                v = v.toString() + QLatin1Char('.') + m.captured(1);
            (*args)[f.id] = v;
            if (f.type == QLatin1String("file") && !v.toString().isEmpty())
                access->read << v.toString();
            else if (f.type == QLatin1String("files"))
                for (const QJsonValue p : v.toArray())
                    access->read << p.toString();
            else if (f.type == QLatin1String("folder") && !v.toString().isEmpty())
                access->folders << v.toString();
            else if (f.type == QLatin1String("save") && !v.toString().isEmpty())
                access->write << v.toString();
        }
        QSettings().setValue(key, QJsonDocument(*args).toJson(QJsonDocument::Compact));
    };
    return out;
}

bool ask(QWidget* parent, const Plugin& plugin, int command, QJsonObject* args, Access* access)
{
    const Command& c = plugin.commands[size_t(command)];
    QDialog dlg(parent);
    dlg.setObjectName(QStringLiteral("pluginForm"));
    dlg.setWindowTitle(QString(c.label).remove(QStringLiteral("...")));
    dlg.setMinimumWidth(480);
    auto* layout = new QVBoxLayout(&dlg);
    if (!c.description.isEmpty() || !plugin.description.isEmpty()) {
        auto* about = new QLabel(c.description.isEmpty() ? plugin.description : c.description);
        about->setWordWrap(true);
        layout->addWidget(about);
    }
    const Form f = form(plugin, command);
    layout->addWidget(f.widget);
    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    layout->addWidget(buttons);
    QObject::connect(buttons, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
    QObject::connect(buttons, &QDialogButtonBox::accepted, &dlg, [&] {
        if (const QString p = f.check(); !p.isEmpty()) {
            QMessageBox::warning(&dlg, dlg.windowTitle(), p);
            return;
        }
        dlg.accept();
    });
    if (dlg.exec() != QDialog::Accepted)
        return false;
    f.collect(args, access);
    return true;
}

QString run(McpServer& server, const Plugin& plugin, int command, const QJsonObject& args, const Access& access,
            const std::function<void()>& rollback, QStringList* log)
{
    const Command& c = plugin.commands[size_t(command)];
    const QString path = scriptPath(plugin, c.script);
    QString error;
    const QByteArray code = path.isEmpty() ? QByteArray() : readSmall(path, kMostScriptBytes, &error);
    if (path.isEmpty() || !error.isEmpty())
        return QStringLiteral("%1: %2").arg(c.script, path.isEmpty() ? QStringLiteral("not found") : error);
    // A file field with withFolder lets the script read the files beside the chosen one too.
    Access allowed = access;
    for (const Field& f : c.fields)
        if (f.withFolder)
            for (const QJsonValue v : args[f.id].isArray() ? args[f.id].toArray() : QJsonArray{args[f.id]})
                if (!v.toString().isEmpty())
                    allowed.folders << QFileInfo(v.toString()).absolutePath();
    QJSEngine engine;
    engine.installExtensions(QJSEngine::ConsoleExtension);
    Watchdog watchdog(engine);
    Api api(engine, server, allowed, plugin.folder, rollback, log, [&watchdog](bool on) { watchdog.running(on); });
    QJSEngine::setObjectOwnership(&api, QJSEngine::CppOwnership);
    // `mvp` is a plain object holding the methods (bound to the Api), not the QObject itself: a script can't reach
    // QObject's own deleteLater, destroyed or objectName.
    const QJSValue wrapped = engine.newQObject(&api);
    QJSValue mvp = engine.newObject();
    for (const char* name : {"call", "readText", "listFolder", "writeText", "rollback", "log", "tools"}) {
        const QJSValue method = wrapped.property(QLatin1String(name));
        mvp.setProperty(QLatin1String(name), method.property(QStringLiteral("bind")).callWithInstance(method, {wrapped}));
    }
    mvp.setProperty(QStringLiteral("args"), fromJson(engine, args));
    mvp.setProperty(QStringLiteral("plugin"), fromJson(engine, QJsonObject{{QStringLiteral("id"), plugin.id},
                                                                           {QStringLiteral("version"), plugin.version},
                                                                           {QStringLiteral("folder"), plugin.folder}}));
    engine.globalObject().setProperty(QStringLiteral("mvp"), mvp);
    const QJSValue result = engine.evaluate(QString::fromUtf8(code), QFileInfo(path).fileName(), 1);
    if (engine.isInterrupted())
        return QStringLiteral("%1: stopped after %2 seconds of running (a loop that never ends?)").arg(c.script).arg(kScriptSeconds);
    if (result.isError())
        return QStringLiteral("%1:%2: %3")
            .arg(QFileInfo(path).fileName())
            .arg(result.property(QStringLiteral("lineNumber")).toInt())
            .arg(result.toString());
    return {};
}

// ---- A plugin's canvas: a script that stays running while its tab is open, drawing it and getting its mouse ----

namespace {

constexpr int kCanvasCallMs = 2000;  // one call of a canvas script (a draw, a click) may run this long
constexpr int kCanvasStoreBytes = 1024 * 1024;

// What a canvas script draws with (mvp.canvas). It draws onto the frame being made, during draw() (and only then).
class DrawApi : public QObject {
    Q_OBJECT
public:
    QPainter* painter = nullptr;
    QJSEngine* engine = nullptr;
    QSize size;
    std::function<QImage()> source; // (the Live output)
    std::function<QImage(double, int)> frameSource;
    std::function<std::vector<std::pair<float, float>>(int, double, double, int, bool*)> peaks;
    QHash<QString, QImage> frames; // (rendered project pictures, by time, width and key)
    int frameBudget = 0;           // (how many more may be rendered in this draw)
    QString cursorName = QStringLiteral("default");

    Q_INVOKABLE double width() const { return size.width(); }
    Q_INVOKABLE double height() const { return size.height(); }
    // A colour: "#rrggbb", "#aarrggbb" or a name ("white"); anything else is white.
    static QColor colour(const QString& text)
    {
        const QColor c(text);
        return c.isValid() ? c : QColor(Qt::white);
    }
    Q_INVOKABLE void clear(const QString& fill)
    {
        if (painter)
            painter->fillRect(QRect(QPoint(), size), colour(fill));
    }
    // A rectangle: filled (fill not empty), outlined (stroke not empty), with rounded corners (radius).
    Q_INVOKABLE void rect(double x, double y, double w, double h, const QString& fill, const QString& stroke = {}, double width = 1,
                          double radius = 0)
    {
        if (!painter)
            return;
        style(fill, stroke, width);
        if (radius > 0)
            painter->drawRoundedRect(QRectF(x, y, w, h), radius, radius);
        else
            painter->drawRect(QRectF(x, y, w, h));
    }
    Q_INVOKABLE void line(double x1, double y1, double x2, double y2, const QString& stroke, double width = 1)
    {
        if (!painter)
            return;
        style({}, stroke, width);
        painter->drawLine(QPointF(x1, y1), QPointF(x2, y2));
    }
    // A cubic curve from (x1, y1) to (x2, y2), pulled towards the two control points: a patch cable, say.
    Q_INVOKABLE void curve(double x1, double y1, double cx1, double cy1, double cx2, double cy2, double x2, double y2, const QString& stroke,
                           double width = 1)
    {
        if (!painter)
            return;
        style({}, stroke, width);
        QPainterPath path(QPointF(x1, y1));
        path.cubicTo(QPointF(cx1, cy1), QPointF(cx2, cy2), QPointF(x2, y2));
        painter->drawPath(path);
    }
    Q_INVOKABLE void circle(double x, double y, double r, const QString& fill, const QString& stroke = {}, double width = 1)
    {
        if (!painter)
            return;
        style(fill, stroke, width);
        painter->drawEllipse(QPointF(x, y), r, r);
    }
    // Part of a circle's outline: from `start` degrees (0 = right, clockwise) through `span` degrees.
    Q_INVOKABLE void arc(double x, double y, double r, double start, double span, const QString& stroke, double width = 1)
    {
        if (!painter)
            return;
        style({}, stroke, width);
        painter->drawArc(QRectF(x - r, y - r, 2 * r, 2 * r), int(-start * 16), int(-span * 16));
    }
    // A shape through the points [x1, y1, x2, y2, ...].
    Q_INVOKABLE void polygon(const QVariantList& points, const QString& fill, const QString& stroke = {}, double width = 1)
    {
        if (!painter || points.size() < 6)
            return;
        QPolygonF poly;
        for (int i = 0; i + 1 < points.size(); i += 2)
            poly << QPointF(points[i].toDouble(), points[i + 1].toDouble());
        style(fill, stroke, width);
        painter->drawPolygon(poly);
    }
    // A line through the points [x1, y1, x2, y2, ...] (a scope's trace: one call for the lot).
    Q_INVOKABLE void polyline(const QVariantList& points, const QString& stroke, double width = 1)
    {
        if (!painter || points.size() < 4)
            return;
        QPolygonF poly;
        for (int i = 0; i + 1 < points.size(); i += 2)
            poly << QPointF(points[i].toDouble(), points[i + 1].toDouble());
        style({}, stroke, width);
        painter->drawPolyline(poly);
    }
    // Words with their top-left at (x, y) (align "center" or "right": x is their middle or right end).
    Q_INVOKABLE void text(double x, double y, const QString& words, const QString& fill, double px = 14, const QString& align = {},
                          bool bold = false)
    {
        if (!painter)
            return;
        painter->setFont(font(px, bold));
        const QFontMetricsF m(painter->font());
        const double w = m.horizontalAdvance(words);
        if (align == QLatin1String("center"))
            x -= w / 2;
        else if (align == QLatin1String("right"))
            x -= w;
        painter->setPen(colour(fill));
        painter->drawText(QPointF(x, y + m.ascent()), words);
    }
    Q_INVOKABLE double textWidth(const QString& words, double px = 14, bool bold = false) const
    {
        return QFontMetricsF(font(px, bold)).horizontalAdvance(words);
    }
    // The Live output (with its effects), fitted into the box; false when there's none (Live isn't capturing).
    Q_INVOKABLE bool hasVideo() const { return source && !source().isNull(); }
    Q_INVOKABLE bool video(double x, double y, double w, double h)
    {
        const QImage frame = source ? source() : QImage();
        if (!painter || frame.isNull())
            return false;
        const QSizeF fitted = QSizeF(frame.size()).scaled(w, h, Qt::KeepAspectRatio);
        painter->drawImage(QRectF(x + (w - fitted.width()) / 2, y + (h - fitted.height()) / 2, fitted.width(), fitted.height()), frame);
        return true;
    }
    // The project's picture at `time` (seconds), fitted into the box. Each is rendered once and kept, under `key` too
    // (a new key renders it again: say the edit there changed); a couple are rendered a frame, so false means "not yet"
    // (it's there on a later frame).
    Q_INVOKABLE bool frame(double time, double x, double y, double w, double h, const QString& key = {})
    {
        if (!painter || !frameSource || w < 1 || h < 1)
            return false;
        // (its size from the box's height and the larger of 16:9 and its width: tiles of a strip, narrower at the end, share it)
        const int width = std::clamp(int(std::ceil(std::max(w, h * 16 / 9) * painter->device()->devicePixelRatioF() / 32.0) * 32), 32, 1920);
        const QString id = QStringLiteral("%1|%2|%3").arg(time, 0, 'f', 3).arg(width).arg(key);
        auto it = frames.find(id);
        if (it == frames.end()) {
            if (frameBudget <= 0)
                return false;
            --frameBudget;
            if (frames.size() > 400)
                frames.clear();
            it = frames.insert(id, frameSource(time, width));
        }
        if (it->isNull())
            return false;
        const QSizeF fitted = QSizeF(it->size()).scaled(w, h, Qt::KeepAspectRatioByExpanding);
        painter->save();
        painter->setClipRect(QRectF(x, y, w, h), Qt::IntersectClip);
        painter->drawImage(QRectF(x + (w - fitted.width()) / 2, y + (h - fitted.height()) / 2, fitted.width(), fitted.height()), *it);
        painter->restore();
        return true;
    }
    // Track `track`'s sound from `from` to `to` (seconds) as a waveform filling the box; false while a file's waveform
    // is still being read (draw it again later).
    Q_INVOKABLE bool wave(int track, double from, double to, double x, double y, double w, double h, const QString& stroke)
    {
        if (!painter || !peaks || w < 1)
            return false;
        bool ready = true;
        const auto cols = peaks(track, from, to, int(w), &ready);
        std::vector<QLineF> lines;
        lines.reserve(cols.size());
        const double mid = y + h / 2, half = h / 2;
        for (size_t i = 0; i < cols.size(); ++i)
            if (cols[i].second > cols[i].first)
                lines.emplace_back(x + i + 0.5, mid - cols[i].second * half, x + i + 0.5, mid - cols[i].first * half + 1);
        painter->setPen(QPen(colour(stroke), 1));
        painter->drawLines(lines.data(), int(lines.size()));
        return ready;
    }
    // How see-through what follows is (0 to 1), and how it mixes with what's under it: normal, add, screen, multiply.
    Q_INVOKABLE void alpha(double a)
    {
        if (painter)
            painter->setOpacity(std::clamp(a, 0.0, 1.0));
    }
    Q_INVOKABLE void blend(const QString& mode)
    {
        if (!painter)
            return;
        painter->setCompositionMode(mode == QLatin1String("add")        ? QPainter::CompositionMode_Plus
                                    : mode == QLatin1String("screen")   ? QPainter::CompositionMode_Screen
                                    : mode == QLatin1String("multiply") ? QPainter::CompositionMode_Multiply
                                                                        : QPainter::CompositionMode_SourceOver);
    }
    // Only the box is drawn on until unclip().
    Q_INVOKABLE void clip(double x, double y, double w, double h)
    {
        if (painter)
            painter->setClipRect(QRectF(x, y, w, h));
    }
    Q_INVOKABLE void unclip()
    {
        if (painter)
            painter->setClipping(false);
    }
    // The mouse pointer over the canvas: default, pointer, grab, grabbing, cross, move, resize.
    Q_INVOKABLE void cursor(const QString& name) { cursorName = name; }
    // The program's theme, as colours ("#rrggbb"), so a canvas can look like the rest of the window: window, panel,
    // base, raised, hover, line, text, bright, dim, faint, accent, onAccent, good, warn, bad, info, cue, key, plus
    // the timeline's (timelineBg, trackBg, trackBgAlt, ruler, videoClip, audioClip, clipText, cursor, playhead,
    // region, waveform), and dark (true on a dark theme).
    Q_INVOKABLE QVariantMap theme() const
    {
        const theme::Colors& t = theme::c();
        QVariantMap out;
        const std::pair<const char*, QColor> colours[] = {
            {"window", t.window}, {"panel", t.panel}, {"base", t.base}, {"raised", t.raised}, {"hover", t.hover}, {"checked", t.checked},
            {"deep", t.deep}, {"line", t.line}, {"text", t.text}, {"bright", t.bright}, {"dim", t.dim}, {"faint", t.faint},
            {"accent", t.accent}, {"onAccent", t.onAccent}, {"good", t.good}, {"warn", t.warn}, {"bad", t.bad}, {"info", t.info},
            {"cue", t.cue}, {"key", t.key}, {"timelineBg", t.timelineBg}, {"trackBg", t.trackBg}, {"trackBgAlt", t.trackBgAlt},
            {"ruler", t.ruler}, {"videoClip", t.videoClip}, {"audioClip", t.audioClip}, {"clipText", t.clipText}, {"cursor", t.cursor},
            {"playhead", t.playhead}, {"region", t.region}, {"waveform", t.waveform}, {"field", t.field}};
        for (const auto& [name, colour] : colours)
            out.insert(QString::fromLatin1(name), colour.name(QColor::HexRgb));
        out.insert(QStringLiteral("dark"), t.dark);
        return out;
    }
    // The type text() draws in: "mono" (fixed width, the default) or "ui" (the program's own).
    Q_INVOKABLE void font(const QString& which) { uiFont = which == QLatin1String("ui"); }
    bool uiFont = false;
    // A layer: what `fn` draws is kept as a picture and drawn again as it is, until `version` changes (or the canvas's
    // size does). For the parts that don't move every frame: a frame then costs only what does. With a box (x, y, w, h)
    // the layer is only that big (cheaper to draw again each frame than the whole canvas).
    Q_INVOKABLE void layer(const QString& name, const QJSValue& version, QJSValue fn, double x = 0, double y = 0, double w = -1, double h = -1)
    {
        if (!painter || !fn.isCallable())
            return;
        const QRectF box = w < 0 || h < 0 ? QRectF(QPointF(), QSizeF(size)) : QRectF(x, y, std::max(1.0, w), std::max(1.0, h));
        Layer& l = layers[name];
        const QString v = version.toString() + QStringLiteral("|%1,%2,%3,%4").arg(box.x()).arg(box.y()).arg(box.width()).arg(box.height());
        const qreal dpr = painter->device()->devicePixelRatioF();
        const QSize pixels = (box.size() * dpr).toSize();
        if (l.image.isNull() || l.version != v || l.image.size() != pixels) {
            l.version = v;
            l.image = QImage(pixels, QImage::Format_ARGB32_Premultiplied);
            l.image.setDevicePixelRatio(dpr);
            l.image.fill(Qt::transparent);
            QPainter inner(&l.image);
            inner.setRenderHint(QPainter::Antialiasing);
            inner.setRenderHint(QPainter::SmoothPixmapTransform);
            inner.translate(-box.topLeft());
            QPainter* outer = painter;
            painter = &inner;
            const QJSValue result = fn.call();
            painter = outer;
            if (result.isError()) {
                l.version.clear();
                engine->throwError(result);
                return;
            }
        }
        painter->drawImage(box.topLeft(), l.image);
    }
    struct Layer {
        QString version;
        QImage image;
    };
    QHash<QString, Layer> layers;

private:
    void style(const QString& fill, const QString& stroke, double width)
    {
        painter->setBrush(fill.isEmpty() ? QBrush(Qt::NoBrush) : QBrush(colour(fill)));
        painter->setPen(stroke.isEmpty() ? QPen(Qt::NoPen) : QPen(colour(stroke), std::clamp(width, 0.0, 200.0), Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    }
    QFont font(double px, bool bold) const
    {
        QFont f = uiFont ? QApplication::font() : QFontDatabase::systemFont(QFontDatabase::FixedFont);
        f.setPixelSize(std::clamp(int(px), 4, 400));
        f.setBold(bold);
        return f;
    }
};

// mvp.save / mvp.load: small values a canvas keeps between sessions (a patch, a layout), by plugin.
class StoreApi : public QObject {
    Q_OBJECT
public:
    QJSEngine* engine = nullptr;
    QString id;
    Q_INVOKABLE void save(const QString& key, const QJSValue& value)
    {
        const QJSValue json = engine->globalObject().property(QStringLiteral("JSON")).property(QStringLiteral("stringify")).call({value});
        if (json.toString().size() > kCanvasStoreBytes) {
            engine->throwError(QJSValue::RangeError, QStringLiteral("save: over 1 MB"));
            return;
        }
        QSettings().setValue(QStringLiteral("plugins/data/%1/%2").arg(id, key), json.toString());
    }
    Q_INVOKABLE QJSValue load(const QString& key)
    {
        const QString json = QSettings().value(QStringLiteral("plugins/data/%1/%2").arg(id, key)).toString();
        if (json.isEmpty())
            return QJSValue(QJSValue::UndefinedValue);
        return engine->globalObject().property(QStringLiteral("JSON")).property(QStringLiteral("parse")).call({json});
    }
};

class CanvasView : public QWidget {
public:
    CanvasView(McpServer& server, Plugin plugin, CanvasHost host)
        : m_server(server), m_plugin(std::move(plugin)), m_step(std::move(host.step)), m_rollback(std::move(host.rollback)),
          m_allowed(std::move(host.allowed))
    {
        m_draw.source = std::move(host.liveFrame);
        m_draw.frameSource = std::move(host.frame);
        m_draw.peaks = std::move(host.peaks);
        setMouseTracking(true);
        setFocusPolicy(Qt::StrongFocus);
        setAttribute(Qt::WA_OpaquePaintEvent);
        m_timer.setInterval(33);
        m_timer.setTimerType(Qt::PreciseTimer);
        QObject::connect(&m_timer, &QTimer::timeout, this, [this] { frame(); });
    }
    ~CanvasView() override { stop(); }

protected:
    void showEvent(QShowEvent*) override
    {
        if (!m_engine && m_error.isEmpty())
            start();
        handler("onShow", {});
        m_clock.start();
        m_timer.start();
        frame();
    }
    void hideEvent(QHideEvent*) override
    {
        m_timer.stop();
        handler("onHide", {});
    }
    void resizeEvent(QResizeEvent*) override
    {
        handler("onResize", {width(), height()});
        redraw();
    }
    void paintEvent(QPaintEvent*) override
    {
        QPainter p(this);
        if (m_frame.isNull())
            p.fillRect(rect(), QColor(10, 6, 20));
        else
            p.drawImage(rect(), m_frame);
        if (!m_error.isEmpty()) {
            p.fillRect(QRect(0, height() - 90, width(), 90), QColor(40, 0, 10, 230));
            p.setPen(QColor(255, 90, 120));
            QFont f = QFontDatabase::systemFont(QFontDatabase::FixedFont);
            f.setPixelSize(14);
            p.setFont(f);
            p.drawText(QRect(16, height() - 84, width() - 32, 78), Qt::TextWordWrap,
                       m_error + QStringLiteral("\n(click to start it again)"));
        }
    }
    void mousePressEvent(QMouseEvent* e) override
    {
        if (!m_error.isEmpty()) { // (a click starts a stopped script again)
            m_error.clear();
            setProperty("canvasError", QString());
            stop();
            start();
            redraw();
            return;
        }
        if (m_busy)
            return;
        if (!m_gesture) {
            beginStep(); // (press to release: one undo step)
            m_gesture = true;
        }
        handler("onMouseDown", {e->position().x(), e->position().y(), button(e->button()), modifiers(e->modifiers())});
        redraw();
    }
    void mouseMoveEvent(QMouseEvent* e) override
    {
        handler("onMouseMove", {e->position().x(), e->position().y(), bool(e->buttons()), modifiers(e->modifiers())});
        redraw();
    }
    void mouseReleaseEvent(QMouseEvent* e) override
    {
        handler("onMouseUp", {e->position().x(), e->position().y(), button(e->button()), modifiers(e->modifiers())});
        if (m_gesture && !e->buttons() && !m_busy) {
            m_gesture = false;
            endStep();
        }
        redraw();
    }
    void mouseDoubleClickEvent(QMouseEvent* e) override
    {
        handler("onDoubleClick", {e->position().x(), e->position().y(), button(e->button()), modifiers(e->modifiers())});
        redraw();
    }
    void wheelEvent(QWheelEvent* e) override
    {
        handler("onWheel", {e->position().x(), e->position().y(), e->angleDelta().y() / 120.0, modifiers(e->modifiers())});
        redraw();
    }
    void keyPressEvent(QKeyEvent* e) override
    {
        const QString name = QKeySequence(e->key()).toString(QKeySequence::PortableText);
        handler("onKey", {name, e->text(), modifiers(e->modifiers())});
        redraw();
    }

private:
    static QString button(Qt::MouseButton b)
    {
        return b == Qt::RightButton ? QStringLiteral("right") : b == Qt::MiddleButton ? QStringLiteral("middle") : QStringLiteral("left");
    }
    QJSValue modifiers(Qt::KeyboardModifiers m)
    {
        if (!m_engine)
            return {};
        QJSValue o = m_engine->newObject();
        o.setProperty(QStringLiteral("shift"), bool(m & Qt::ShiftModifier));
        o.setProperty(QStringLiteral("ctrl"), bool(m & Qt::ControlModifier));
        o.setProperty(QStringLiteral("alt"), bool(m & Qt::AltModifier));
        return o;
    }

    void start()
    {
        if (!m_allowed()) {
            m_error = QStringLiteral("%1 isn't allowed to run.").arg(m_plugin.name);
            return;
        }
        const QString path = scriptPath(m_plugin, m_plugin.canvas);
        QString why;
        const QByteArray code = path.isEmpty() ? QByteArray() : readSmall(path, kMostScriptBytes, &why);
        if (path.isEmpty() || !why.isEmpty()) {
            m_error = QStringLiteral("%1: %2").arg(m_plugin.canvas, path.isEmpty() ? QStringLiteral("not found") : why);
            return;
        }
        m_engine = std::make_unique<QJSEngine>();
        m_engine->installExtensions(QJSEngine::ConsoleExtension);
        m_watchdog = std::make_unique<Watchdog>(*m_engine, std::chrono::milliseconds(kCanvasCallMs));
        m_watchdog->running(false);
        m_api = std::make_unique<Api>(*m_engine, m_server, Access{}, m_plugin.folder,
                                      [this] {
                                          if (m_stepOpen && m_rollback)
                                              m_rollback();
                                      },
                                      &m_log,
                                      [this](bool on) {
                                          // (the undo step opens with the script's first command: a tick or a draw that
                                          // changes nothing leaves the undo history alone)
                                          if (!on && m_stepWanted && !m_stepOpen) {
                                              m_step(true);
                                              m_stepOpen = true;
                                          }
                                          m_watchdog->running(on);
                                      });
        m_store.engine = m_engine.get();
        m_draw.engine = m_engine.get();
        m_draw.layers.clear();
        m_store.id = m_plugin.id;
        for (QObject* o : std::initializer_list<QObject*>{m_api.get(), &m_draw, &m_store})
            QJSEngine::setObjectOwnership(o, QJSEngine::CppOwnership);
        auto bound = [this](QObject* object, std::initializer_list<const char*> names) {
            const QJSValue wrapped = m_engine->newQObject(object);
            QJSValue out = m_engine->newObject();
            for (const char* name : names) {
                const QJSValue method = wrapped.property(QLatin1String(name));
                out.setProperty(QLatin1String(name), method.property(QStringLiteral("bind")).callWithInstance(method, {wrapped}));
            }
            return out;
        };
        QJSValue mvp = bound(m_api.get(), {"call", "log", "tools", "rollback"});
        const QJSValue store = bound(&m_store, {"save", "load"});
        mvp.setProperty(QStringLiteral("save"), store.property(QStringLiteral("save")));
        mvp.setProperty(QStringLiteral("load"), store.property(QStringLiteral("load")));
        mvp.setProperty(QStringLiteral("canvas"), bound(&m_draw, {"width", "height", "clear", "rect", "line", "curve", "circle", "arc",
                                                                   "polygon", "polyline", "text", "textWidth", "hasVideo", "video", "alpha",
                                                                   "blend", "clip", "unclip", "cursor", "layer", "frame", "wave", "theme",
                                                                   "font"}));
        mvp.setProperty(QStringLiteral("plugin"), fromJson(*m_engine, QJsonObject{{QStringLiteral("id"), m_plugin.id},
                                                                                 {QStringLiteral("version"), m_plugin.version},
                                                                                 {QStringLiteral("folder"), m_plugin.folder}}));
        m_engine->globalObject().setProperty(QStringLiteral("mvp"), mvp);
        m_draw.size = size();
        beginStep();
        m_watchdog->restart();
        m_busy = true;
        const QJSValue result = m_engine->evaluate(QString::fromUtf8(code), QFileInfo(path).fileName(), 1);
        m_busy = false;
        m_watchdog->running(false);
        endStep();
        failed(result);
    }
    void beginStep() { m_stepWanted = true; }
    void endStep()
    {
        if (m_stepOpen)
            m_step(false);
        m_stepOpen = m_stepWanted = false;
    }
    void stop()
    {
        m_timer.stop();
        m_api.reset();
        m_watchdog.reset();
        m_engine.reset();
    }
    // Calls one of the script's functions, if it has it; a mistake (or one that runs too long) stops the script.
    void handler(const char* name, const QJSValueList& args)
    {
        // (not while one of its calls is still running: a command with a progress window runs the event loop, and the
        // frame timer would call the script again in the middle of it)
        if (!m_engine || !m_error.isEmpty() || m_busy)
            return;
        QJSValue fn = m_engine->globalObject().property(QLatin1String(name));
        if (!fn.isCallable())
            return;
        const bool own = !m_gesture; // (outside a mouse gesture, each call is its own undo step)
        if (own)
            beginStep();
        m_watchdog->restart();
        m_server.setOwnGesture(true); // (the mouse button that may be down is this canvas's own)
        m_busy = true;
        const QJSValue result = fn.call(args);
        m_busy = false;
        m_server.setOwnGesture(false);
        m_watchdog->running(false);
        if (own)
            endStep();
        failed(result, name);
    }
    void failed(const QJSValue& result, const char* where = nullptr)
    {
        if (m_engine && m_engine->isInterrupted())
            m_error = QStringLiteral("%1 stopped: %2 ran over %3 seconds").arg(m_plugin.canvas, where ? QString::fromLatin1(where) : QStringLiteral("starting"))
                          .arg(kCanvasCallMs / 1000);
        else if (result.isError())
            m_error = QStringLiteral("%1:%2: %3").arg(m_plugin.canvas).arg(result.property(QStringLiteral("lineNumber")).toInt()).arg(result.toString());
        else
            return;
        m_timer.stop();
        setProperty("canvasError", m_error); // (for tests)
        if (m_gesture) {
            m_gesture = false;
            endStep();
        }
        update();
    }
    void frame()
    {
        const double dt = m_clock.isValid() ? std::min(0.25, m_clock.restart() / 1000.0) : 0.033;
        QElapsedTimer cost;
        cost.start();
        handler("tick", {dt});
        redraw();
        // (what a frame costs, smoothed: for tests, and to tell a slow script from a slow computer)
        m_frameMs = m_frameMs * 0.9 + cost.nsecsElapsed() / 1e6 * 0.1;
        setProperty("frameMs", m_frameMs);
    }
    // draw() onto a fresh frame (at the screen's pixel density), then show it.
    void redraw()
    {
        if (!m_engine || !m_error.isEmpty() || m_busy || width() <= 0 || height() <= 0) {
            update();
            return;
        }
        const qreal dpr = devicePixelRatioF();
        if (m_frame.size() != size() * dpr) {
            m_frame = QImage(size() * dpr, QImage::Format_ARGB32_Premultiplied);
            m_frame.setDevicePixelRatio(dpr);
        }
        m_frame.fill(QColor(10, 6, 20));
        QPainter p(&m_frame);
        p.setRenderHint(QPainter::Antialiasing);
        p.setRenderHint(QPainter::SmoothPixmapTransform);
        m_draw.painter = &p;
        m_draw.size = size();
        m_draw.frameBudget = 2;
        handler("draw", {});
        m_draw.painter = nullptr;
        p.end();
        static const QHash<QString, Qt::CursorShape> shapes{
            {QStringLiteral("pointer"), Qt::PointingHandCursor}, {QStringLiteral("grab"), Qt::OpenHandCursor},
            {QStringLiteral("grabbing"), Qt::ClosedHandCursor},  {QStringLiteral("cross"), Qt::CrossCursor},
            {QStringLiteral("move"), Qt::SizeAllCursor},          {QStringLiteral("resize"), Qt::SizeVerCursor}};
        setCursor(shapes.value(m_draw.cursorName, Qt::ArrowCursor));
        update();
    }

    McpServer& m_server;
    Plugin m_plugin;
    std::function<void(bool)> m_step;
    std::function<void()> m_rollback;
    std::function<bool()> m_allowed;
    std::unique_ptr<QJSEngine> m_engine;
    std::unique_ptr<Watchdog> m_watchdog;
    std::unique_ptr<Api> m_api;
    DrawApi m_draw;
    StoreApi m_store;
    QStringList m_log;
    QTimer m_timer;
    QElapsedTimer m_clock;
    QImage m_frame;
    QString m_error;
    bool m_gesture = false, m_stepWanted = false, m_stepOpen = false;
    double m_frameMs = 0;
    bool m_busy = false;
};

} // namespace

QWidget* canvas(McpServer& server, const Plugin& plugin, CanvasHost host)
{
    return new CanvasView(server, plugin, std::move(host));
}

} // namespace plugins

#include "Plugins.moc"
