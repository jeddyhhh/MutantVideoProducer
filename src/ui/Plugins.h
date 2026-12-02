#pragma once
// Script plugins (Tools > Plugins): a folder with a plugin.json and JavaScript files. Each command in it gets a menu
// entry and a form made from its fields; its script runs inside the program (QJSEngine: no file or network access of
// its own) and changes the project through the same commands AI Control has (mvp.call). See docs/plugins.md.
#include <QImage>
#include <QJsonArray>
#include <QJsonObject>
#include <QString>
#include <QStringList>
#include <functional>
#include <vector>

class McpServer;
class QWidget;

namespace plugins {

struct Field {
    QString id, label, type; // file, files, folder, save, choice, number, bool, text or color
    QJsonValue value;        // the default
    QStringList choices, choiceLabels;
    QString filter;          // file, files, save: the dialog's filter
    double min = -1e9, max = 1e9;
    int decimals = 2;        // number: digits after the point (0: whole numbers, a count or a track)
    bool optional = false;   // file, files, folder, save: may be left empty
    bool withFolder = false; // file, files: the script may also read (and list) the files in the chosen file's folder
};

struct Command {
    QString label, script, description;
    std::vector<Field> fields;
    bool onShow = false; // on its plugin's tab: runs each time the tab is shown ("runOnShow")
};

struct Plugin {
    QString id, name, version, author, description, folder;
    bool bundled = false; // shipped with the program (trusted); else the user's own, run only once they say so
    QString tab;          // "tab": the commands also get a tab of their own beside Editor, Live and Deliver
    QString canvas;       // "canvas": with "tab", a script that draws the tab and gets its mouse and keys (see canvas())
    std::vector<Command> commands;
};

// Turned on in Tools > Plugins > Manage Plugins: only then are its commands in the menu and its tab shown. Every
// plugin starts off, the ones that come with the program too.
bool enabled(const QString& id);
void setEnabled(const QString& id, bool on);

QString userFolder();    // the profile's plugins (created when asked for)
QString bundledFolder(); // the ones that come with the program
// Every plugin in both folders (the user's first, so one can replace a bundled plugin of the same id).
std::vector<Plugin> load(QStringList* problems = nullptr);
// Reads one plugin folder; false (and why) when its plugin.json is missing or wrong.
bool read(const QString& folder, Plugin* out, QString* error);
// The plugin's files, hashed: a changed plugin is asked about again before it runs.
QString fingerprint(const Plugin& plugin);
// What the form gave a script: the only files it may read (a chosen file, or any file in a chosen folder), the
// folders it may list, and the files it may write (a save field's). The same limits apply to the paths it passes to
// commands (mvp.call), which may also open the program's own files, the plugin's and media already in the project.
struct Access {
    QStringList read, folders, write;
};
// A command's fields as a widget (the last values filled in): `check` says what is wrong (empty: nothing), `collect`
// gives the arguments and the access they grant (and remembers them for next time).
struct Form {
    QWidget* widget = nullptr;
    std::function<QString()> check;
    std::function<void(QJsonObject*, Access*)> collect;
};
Form form(const Plugin& plugin, int command);
// The command's form (fields remembered from the last time). False: cancelled.
bool ask(QWidget* parent, const Plugin& plugin, int command, QJsonObject* args, Access* access);
// A canvas tab: the plugin's "canvas" script runs while the tab is open and stays running. It draws through
// mvp.canvas (draw() is called 30 times a second, with tick(seconds) before it) and gets the mouse and keys
// (onMouseDown, onMouseMove, onMouseUp, onDoubleClick, onWheel, onKey, onResize, onShow, onHide). Its commands (mvp.call)
// are in the same sandbox as a command's; what one mouse gesture (press to release) changes is one undo step.
// What the program gives a canvas: the Live output (mvp.canvas.video()), the project's picture at a time
// (mvp.canvas.frame()), a track's waveform (mvp.canvas.wave()), undo steps (step(true) / step(false) open and close
// one) and the question before a user's plugin runs (allowed).
struct CanvasHost {
    std::function<QImage()> liveFrame;
    std::function<QImage(double seconds, int width)> frame;
    std::function<std::vector<std::pair<float, float>>(int track, double from, double to, int columns, bool* ready)> peaks;
    std::function<void(bool)> step;
    std::function<void()> rollback; // takes back what the open undo step has done so far (mvp.rollback)
    std::function<bool()> allowed;
};
QWidget* canvas(McpServer& server, const Plugin& plugin, CanvasHost host);

// Runs a command's script with these arguments. Empty on success, otherwise what went wrong
// ("main.js:12: TypeError: ..."). `rollback`: takes back what the run has changed so far (mvp.rollback);
// `log`: what the script wrote with mvp.log.
QString run(McpServer& server, const Plugin& plugin, int command, const QJsonObject& args, const Access& access,
            const std::function<void()>& rollback = {}, QStringList* log = nullptr);

} // namespace plugins
