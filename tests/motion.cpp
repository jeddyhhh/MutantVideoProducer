#include "core/Compositor.h"
#include "core/FrameRenderer.h"
#include "core/GpuCompositor.h"
#include "core/Graphics.h"
#include "core/MotionGraphics.h"
#include "core/Project.h"
#include "core/TimelineOps.h"
#include "core/Story.h"
#include "core/SceneScript.h"
#include "core/FFmpeg.h"
#include "ui/GraphicsEditor.h"
#include <QApplication>
#include <QCheckBox>
#include <QDataStream>
#include <QDialog>
#include <QDir>
#include <QDoubleSpinBox>
#include <QElapsedTimer>
#include <QFile>
#include <QJsonDocument>
#include <QLineF>
#include <QListWidget>
#include <QLineEdit>
#include <QMessageBox>
#include <QMouseEvent>
#include <QOffscreenSurface>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QTemporaryDir>
#include <QTextStream>
#include <QTimer>
#include <cmath>

namespace {
QJsonObject rect(QString id, double x = 0, double y = 0, double w = 1,
                 double h = 1, QString fill = "#ff0000") {
  return {{"type", "rect"}, {"id", id},    {"x", x},      {"y", y},
          {"width", w},     {"height", h}, {"fill", fill}};
}
QJsonObject scene(QJsonArray layers) {
  return {{"version", 2}, {"layers", layers}};
}
QJsonObject keys(QJsonValue a, QJsonValue b, QString easing = "linear") {
  return {
      {"keyframes", QJsonArray{QJsonArray{0, a, easing}, QJsonArray{1, b}}}};
}
QImage picture(QJsonObject s, double t = 0, QSize size = {200, 100}) {
  QImage image(size, QImage::Format_ARGB32_Premultiplied);
  image.fill(Qt::transparent);
  motion::render(image, s, t);
  return image;
}
} // namespace
int main(int argc, char **argv) {
  QApplication app(argc, argv);
  int failures = 0;
  auto check = [&](bool ok, QString what) {
    QTextStream(stdout) << (ok ? "PASS " : "FAIL ") << what << Qt::endl;
    if (!ok)
      ++failures;
  };
  QTimer dialogs;
  dialogs.setInterval(50);
  QObject::connect(&dialogs, &QTimer::timeout, [&] {
    for (auto *w : QApplication::topLevelWidgets())
      if (auto *box = qobject_cast<QMessageBox *>(w); box && box->isVisible()) {
        check(false, "unexpected dialog: " + box->text());
        box->reject();
      }
  });
  dialogs.start();
  // ---- A scene written as a script: beats, their timing, the built scene, and hand edits kept ----
  {
    auto file = [](const QString &path) {
      QFile f(path);
      return f.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(f.readAll()).object() : QJsonObject{};
    };
    scene_script::Library library;
    library.characters = {file("data/characters/man.json"), file("data/characters/woman.json")};
    library.sets = {file("data/sets/mission-control.json")};
    library.props = {file("data/props/mug.json")};
    std::vector<scene_script::Problem> problems;
    const QString script = "SET: Mission control\n"
                           "CAST: Mara is the woman\n"
                           "GUS walks in from the left and waves.\n"
                           "GUS (excited): We have liftoff!\n"
                           "MARA looks surprised.\n"
                           "Mara: Already? It's not even lunch.\n"
                           "GUS holds a mug, then shrugs slowly.\n"
                           "GUS dances.";
    auto beats = scene_script::parse(script, &problems);
    QStringList kinds;
    for (const auto &b : beats)
      kinds << b.kind + ":" + b.what;
    check(kinds.join(",") == "set:Mission control,cast:woman,move:walk in,move:wave,face:surprised,say:,face:surprised,say:,hold:mug,move:shrug" &&
              problems.size() == 1 && problems.front().line == 7 && scene_script::cast(beats) == QStringList{"Mara", "Gus"},
          "a script reads as beats (" + kinds.join(",") + "), and an unknown move is a problem on its line");
    scene_script::time(beats, {}, {});
    const auto &walk = beats[2], &wave = beats[3], &face = beats[4], &say = beats[5], &shrug = beats[9];
    check(walk.start == 0 && std::abs(wave.start - (walk.length + .25)) < 1e-9 && face.start == say.start &&
              std::abs(say.start - (wave.start + wave.length + .25)) < 1e-9 && std::abs(shrug.length - motion::naturalLength("shrug") * 1.8) < 1e-9,
          "beats play one after another; a mood goes with its line; slowly is longer");
    QHash<QString, QVector<QPair<double, double>>> voices;
    voices["gus"] = {{5, 7.5}};
    auto voiced = scene_script::parse(script);
    scene_script::time(voiced, QJsonObject{{"2:0", QJsonObject{{"start", 1.0}}}}, voices);
    check(voiced[2].start == 1 && std::abs(voiced[3].start - (1 + voiced[2].length + .25)) < 1e-9 && voiced[5].voiced &&
              voiced[5].start == 5 && voiced[5].length == 2.5 && voiced[6].start >= 7.5,
          "a beat dragged later takes the next ones with it, and a voice times its line");
    problems.clear();
    const auto built = scene_script::build(QJsonObject{{"version", 2}, {"layers", QJsonArray{}}}, beats, library, &problems);
    auto has = [](const QJsonObject &s, const QString &id) {
      for (auto v : s["layers"].toArray())
        if (v.toObject()["id"].toString() == id)
          return true;
      return false;
    };
    const auto vars = built.scene["variables"].toObject();
    check(motion::validate(built.scene).isEmpty() && has(built.scene, "set") && has(built.scene, "gus") && has(built.scene, "mara") &&
              has(built.scene, "say_1") && vars["mara_mood"].toObject().contains("keyframes") &&
              built.staged["layers"].toArray().size() < built.scene["layers"].toArray().size() && problems.empty(),
          "the script builds a valid scene: the set, both characters, a speech bubble and Mara's surprised face");
    // A prop keeps its own shape in a hand: the mug (0.04 x 0.05 of the picture) standing still and in a shrug
    // (a turned arm in its tall, thin box used to shear it into a long line).
    {
      const QSizeF frame(1920, 1080);
      const QRectF still = motion::bounds(built.scene, "gus_mug", scene_script::end(beats) + .5, frame);
      double pointing = 0;
      for (const auto &b : beats)
        if (b.what == "shrug")
          pointing = b.start + b.length * .4; // (in the middle of the shrug: the arms turned out)
      const QRectF turned = motion::bounds(built.scene, "gus_mug", pointing, frame);
      const double want = std::hypot(.04 * frame.width(), .05 * frame.height());
      check(std::abs(std::hypot(still.width(), still.height()) - want) < want * .35 &&
                std::hypot(turned.width(), turned.height()) < want * 1.5,
            QString("a held mug keeps its size: %1 x %2 px standing, %3 x %4 px while shrugging (about %5 x %6)")
                .arg(still.width(), 0, 'f', 0).arg(still.height(), 0, 'f', 0).arg(turned.width(), 0, 'f', 0)
                .arg(turned.height(), 0, 'f', 0).arg(.04 * frame.width(), 0, 'f', 0).arg(.05 * frame.height(), 0, 'f', 0));
    }
    // Someone not cast takes a character with arms before the bear (who can't point).
    {
      scene_script::Library zoo = library;
      zoo.characters.insert(zoo.characters.begin(), file("data/characters/bear.json"));
      auto pointBeats = scene_script::parse("GUS points.");
      scene_script::time(pointBeats, {}, {});
      std::vector<scene_script::Problem> pointProblems;
      scene_script::build(QJsonObject{{"version", 2}, {"layers", QJsonArray{}}}, pointBeats, zoo, &pointProblems);
      check(!zoo.characters.front().isEmpty() && pointProblems.empty(),
            "an uncast character who points got the bear (no arms): " +
                (pointProblems.empty() ? QString() : pointProblems.front().message));
    }
    // The camera and putting a prop down.
    {
      const QString shot = "GUS walks in.\nCAMERA: close on Gus\nGUS holds a mug.\nGUS: Hello.\nGUS puts the mug down.\nCAMERA: wide\n"
                           "CAMERA: follows whoever talks";
      auto shotBeats = scene_script::parse(shot);
      scene_script::time(shotBeats, {}, {});
      const auto made = scene_script::build(QJsonObject{{"version", 2}, {"layers", QJsonArray{}}}, shotBeats, library);
      const QJsonObject camera = made.scene["camera"].toObject();
      double closeAt = 0, dropAt = 0, end = scene_script::end(shotBeats);
      for (const auto &b : shotBeats) {
        if (b.kind == "camera" && b.what == "close")
          closeAt = b.start + b.length;
        if (b.kind == "drop")
          dropAt = b.start;
      }
      const double zoomed = motion::evaluate(camera["zoom"], closeAt, made.scene).toDouble(1);
      const double wide = motion::evaluate(camera["zoom"], end + .5, made.scene).toDouble(1);
      double held = -1, dropped = -1;
      for (auto v : made.scene["layers"].toArray())
        if (v.toObject()["id"].toString() == "gus_mug") {
          held = motion::evaluate(v.toObject()["opacity"], dropAt - .1, made.scene).toDouble(1);
          dropped = motion::evaluate(v.toObject()["opacity"], dropAt + .1, made.scene).toDouble(1);
        }
      check(zoomed > 1.8 && std::abs(wide - 1) < 1e-6 && camera.contains("speaker") && held == 1 && dropped == 0 && motion::validate(made.scene).isEmpty(),
            QString("CAMERA lines zoom in (%1) and out (%2) and follow the talking; a prop put down goes (%3 then %4)")
                .arg(zoomed).arg(wide).arg(held).arg(dropped));
    }
    // A hand edit (Gus's hat colour, a new layer) stays when the base is made again; what the beats made goes back.
    QJsonObject edited = built.scene;
    QJsonArray layers = edited["layers"].toArray();
    layers.append(QJsonObject{{"type", "rect"}, {"id", "sticker"}, {"x", .1}, {"y", .1}, {"width", .1}, {"height", .1}});
    edited["layers"] = layers;
    QJsonObject editedVars = edited["variables"].toObject();
    editedVars["gus_hat"] = "#ff123456";
    edited["variables"] = editedVars;
    const QJsonObject base = scene_script::rebase(edited, built.scene, built.staged);
    const auto again = scene_script::build(base, beats, library);
    check(has(base, "sticker") && !has(base, "say_1") && base["variables"].toObject()["gus_hat"] == "#ff123456" &&
              !base["variables"].toObject()["mara_mood"].toObject().contains("keyframes") && has(again.scene, "sticker") &&
              again.scene["variables"].toObject()["gus_hat"] == "#ff123456" && again.scene["layers"].toArray().size() == layers.size(),
          "hand edits to a directed scene stay, and building again makes the same beats once");
  }
  QString artifacts = qEnvironmentVariable("MVP_TEST_ARTIFACTS");
  if (!artifacts.isEmpty())
    QDir().mkpath(artifacts);
  for (auto id : motion::presets()) {
    auto s = motion::preset(id);
    auto error = motion::validate(s);
    check(error.isEmpty(), "valid " + id + " " + error);
    auto a = picture(s, 0, {640, 360}), b = picture(s, 2, {640, 360});
    check(!a.isNull() && !b.isNull(), "render " + id);
    if (id != "motion_audio" && id != "motion_reusable")
      check(a != b, "time changes " + id);
    if (!artifacts.isEmpty()) {
      b.save(artifacts + "/" + id + ".png");
      QFile file(artifacts + "/" + id + ".json");
      file.open(QIODevice::WriteOnly);
      file.write(QJsonDocument(s).toJson());
    }
  }
  {
    // A chart of a dataset that isn't there, or of more than 128 rows, is refused (it drew nothing / was cut short).
    auto chart = [](QJsonObject layer, QJsonObject datasets = {}) {
      layer["type"] = "chart";
      layer["id"] = "c";
      return motion::validate(QJsonObject{{"version", 2}, {"datasets", datasets}, {"layers", QJsonArray{layer}}});
    };
    QJsonArray many;
    for (int i = 0; i < 129; ++i)
      many.append(QJsonObject{{"label", QString::number(i)}, {"value", i}});
    check(!chart({{"dataset", "missing"}}).isEmpty() && !chart({{"data", many}}).isEmpty() &&
              chart({{"dataset", "d"}}, {{"d", QJsonArray{QJsonObject{{"label", "a"}, {"value", 1}}}}}).isEmpty(),
          "charts: an unknown dataset and 129 rows refused, a known dataset fine");
  }
  check(std::abs(motion::evaluate(keys(0, 1, "ease_in"), .5).toDouble() -
                 .125) < 1e-6,
        "cubic ease-in");
  check(std::abs(motion::ease(.5, QJsonArray{.42, 0, .58, 1}) - .5) < 1e-6,
        "custom cubic Bezier timing");
  check(motion::evaluate(keys(0, 1, "hold"), .99) == 0 &&
            motion::evaluate(keys(0, 1, "hold"), 1) == 1,
        "hold key closes at exact boundary");
  check(motion::evaluate(keys("before", "after"), .9) == "before" &&
            motion::evaluate(keys("before", "after"), 1) == "after",
        "text keys are discrete");
  QColor mid(motion::evaluate(keys("#ff0000", "#0000ff"), .5).toString());
  check(std::abs(mid.red() - 128) <= 1 && std::abs(mid.blue() - 128) <= 1,
        "colours interpolate");
  auto ping = keys(0, 1);
  ping["loop"] = 1;
  ping["ping_pong"] = true;
  check(std::abs(motion::evaluate(ping, 1.75).toDouble() - .25) < 1e-6 &&
            motion::evaluate(ping, 2) == 0,
        "ping-pong traverses backwards and loops");
  auto invalid = scene(QJsonArray{rect("a")});
  auto r = rect("a");
  r["x"] = QJsonObject{
      {"keyframes", QJsonArray{QJsonArray{1, 1}, QJsonArray{0, 0}}}};
  invalid["layers"] = QJsonArray{r};
  check(!motion::validate(invalid).isEmpty(), "unordered keys rejected");
  r["x"] = QJsonObject{
      {"keyframes", QJsonArray{QJsonArray{0, 0}, QJsonArray{0, 1}}}};
  invalid["layers"] = QJsonArray{r};
  check(!motion::validate(invalid).isEmpty(), "duplicate key times rejected");
  r = rect("a");
  r["fill"] = keys("#ff0000", "bad-color");
  check(!motion::validate(scene({r})).isEmpty(),
        "invalid animated colours rejected");
  r = rect("a");
  r["parent"] = "missing";
  check(!motion::validate(scene({r})).isEmpty(), "unknown parents rejected");
  QJsonObject ga{{"type", "group"}, {"id", "a"}, {"parent", "b"}},
      gb{{"type", "group"}, {"id", "b"}, {"parent", "a"}};
  check(!motion::validate(scene({ga, gb})).isEmpty(), "parent cycles rejected");
  QJsonObject route{
      {"type", "path"},
      {"id", "route"},
      {"x", .1},
      {"y", .2},
      {"width", .8},
      {"height", .6},
      {"commands", QJsonArray{QJsonArray{"M", 0, .5}, QJsonArray{"L", 1, .5}}},
      {"fill", "#00000000"},
      {"stroke", "#0000ff"},
      {"stroke_width", .02}};
  ga = {{"type", "group"},
        {"id", "group"},
        {"follow", QJsonObject{{"path", "route"}}},
        {"children", QJsonArray{route}}};
  check(!motion::validate(scene({ga})).isEmpty(),
        "implicit nested path/parent cycle rejected");
  QJsonObject badSymbol =
      scene({QJsonObject{{"type", "instance"}, {"symbol", "recursive"}}});
  badSymbol["symbols"] = QJsonObject{
      {"recursive", QJsonObject{{"layers", QJsonArray{QJsonObject{
                                               {"type", "instance"},
                                               {"symbol", "recursive"}}}}}}};
  check(!motion::validate(badSymbol).isEmpty(), "recursive symbols rejected");
  auto localCycle =
      scene({QJsonObject{{"type", "instance"}, {"symbol", "bad"}}});
  localCycle["symbols"] = QJsonObject{
      {"bad",
       QJsonObject{
           {"layers", QJsonArray{QJsonObject{
                          {"type", "group"}, {"id", "a"}, {"parent", "a"}}}}}}};
  check(!motion::validate(localCycle).isEmpty(),
        "symbol-local parent cycles rejected");
  QJsonArray tooMany;
  for (int i = 0; i < motion::kMaxLayers + 1; ++i)
    tooMany.append(rect(QString::number(i)));
  check(!motion::validate(scene(tooMany)).isEmpty(), "layer budget enforced");
  auto huge = scene({QJsonObject{
      {"type", "repeater"},
      {"count", 128},
      {"children",
       QJsonArray{QJsonObject{{"type", "repeater"},
                              {"count", 128},
                              {"children", QJsonArray{rect("x")}}}}}}});
  check(!motion::validate(huge).isEmpty(), "expanded repeater work is bounded");
  auto group =
      QJsonObject{{"type", "group"},
                  {"id", "g"},
                  {"x", .2},
                  {"y", .3},
                  {"width", .5},
                  {"height", .5},
                  {"children", QJsonArray{rect("child", .2, .2, .2, .2)}}};
  auto im = picture(scene({group}));
  check(im.pixelColor(70, 45).red() > 240 && im.pixelColor(25, 20).alpha() == 0,
        "nested normalized group transforms");
  auto child = rect("child", .2, .2, .2, .2);
  child["parent"] = "g";
  auto flat = group;
  flat.remove("children");
  check(picture(scene({flat, child})) == im,
        "flat parenting equals nested group rendering");
  group["rotation"] = 90;
  auto gs = scene({group});
  auto bound = motion::bounds(gs, "child", 0, {200, 100});
  check(picture(gs).pixelColor(bound.center().toPoint()).red() > 240,
        "rotated parent bounds match rendering");
  auto actor = rect("car", 0, 0, .1, .1);
  actor["follow"] = QJsonObject{
      {"path", "route"}, {"progress", keys(0, 1)}, {"orient", false}};
  auto racing = scene({route, actor});
  check(picture(racing, .5).pixelColor(100, 50).red() > 240 &&
            picture(racing, 0).pixelColor(20, 50).red() > 240,
        "path followers use actual arc positions");
  racing["camera"] = QJsonObject{{"follow", "car"}, {"zoom", 2}};
  auto a = motion::bounds(racing, "car", 0, {200, 100}),
       b = motion::bounds(racing, "car", 1, {200, 100});
  check(QLineF(a.center(), QPointF(100, 50)).length() < .01 &&
            QLineF(b.center(), QPointF(100, 50)).length() < .01,
        "camera follows moving objects");
  auto masked = rect("mask");
  masked["mask"] = QJsonObject{{"type", "ellipse"},
                               {"x", .25},
                               {"y", .25},
                               {"width", .5},
                               {"height", .5}};
  auto mi = picture(scene({masked}));
  check(mi.pixelColor(0, 0).alpha() == 0 &&
            mi.pixelColor(100, 50).alpha() == 255,
        "ellipse clipping mask");
  auto m = masked["mask"].toObject();
  m["invert"] = true;
  masked["mask"] = m;
  mi = picture(scene({masked}));
  check(mi.pixelColor(0, 0).alpha() == 255 &&
            mi.pixelColor(100, 50).alpha() == 0,
        "inverse clipping mask");
  auto alphaGroup =
      QJsonObject{{"type", "group"},
                  {"id", "alpha"},
                  {"opacity", .5},
                  {"children", QJsonArray{rect("one", .1, .1, .5, .5),
                                          rect("two", .3, .1, .5, .5)}}};
  auto alpha = picture(scene({alphaGroup}));
  check(std::abs(alpha.pixelColor(40, 30).alpha() -
                 alpha.pixelColor(80, 30).alpha()) <= 1 &&
            std::abs(alpha.pixelColor(80, 30).alpha() - 128) <= 1,
        "group opacity composites children once");
  alphaGroup["blend"] = "multiply";
  auto blend =
      picture(scene({rect("back", 0, 0, 1, 1, "#00ff00"), alphaGroup}));
  check(blend.pixelColor(80, 30).red() == 0 &&
            std::abs(blend.pixelColor(80, 30).green() - 127) <= 1,
        "group blending applies to the composed group once");
  auto gradient = rect("gradient");
  gradient["gradient"] =
      QJsonObject{{"type", "linear"},
                  {"x2", 1},
                  {"y2", 0},
                  {"stops", QJsonArray{QJsonArray{0, "#ff0000"},
                                       QJsonArray{1, "#0000ff"}}}};
  auto gi = picture(scene({gradient}));
  check(gi.pixelColor(5, 50).red() > gi.pixelColor(5, 50).blue() &&
            gi.pixelColor(195, 50).blue() > gi.pixelColor(195, 50).red(),
        "gradient fills");
  auto reveal = route;
  reveal["trim_end"] = keys(0, 1);
  auto ri = picture(scene({reveal}), .5);
  check(ri.pixelColor(30, 50).blue() > 200 &&
            ri.pixelColor(175, 50).alpha() == 0,
        "stroke reveal trims real path length");
  auto filled = rect("filled", 0, 0, 1, 1);
  filled["type"] = "path";
  filled["commands"] = QJsonArray{QJsonArray{"M", .1, .1}, QJsonArray{"L", .9, .1}, QJsonArray{"L", .9, .9},
                                  QJsonArray{"L", .1, .9}, QJsonArray{"Z"}};
  filled["fill"] = "#ff0000";
  filled["trim_end"] = keys(0, 1);
  check(picture(scene({filled}), .5).pixelColor(100, 50).alpha() == 0 &&
            picture(scene({filled}), 1.5).pixelColor(100, 50).red() > 200,
        "a revealed path is filled once the whole stroke shows");
  auto moving = rect("moving", 0, .3, .1, .3);
  moving["x"] = keys(0, .8);
  moving["trail"] =
      QJsonObject{{"samples", 8}, {"duration", .5}, {"opacity", 1}};
  auto trail = picture(scene({moving}), .8);
  check(trail.pixelColor(135, 40).alpha() > 200 &&
            trail.pixelColor(100, 40).alpha() > 0,
        "motion trails retain past positions");
  auto blurred = rect("blur", .3, .2, .3, .4);
  blurred["motion_blur"] = QJsonObject{{"samples", 5}, {"shutter", .1}};
  check(picture(scene({blurred}), .5).pixelColor(100, 40).alpha() > 250,
        "stationary motion blur retains opacity");
  auto text = rect("words", .1, .1, .8, .8);
  text["type"] = "text";
  text["font_size"] = .2;
  text["text"] = "One two\nthree";
  text["text_animation"] = QJsonObject{
      {"unit", "word"}, {"style", "rise"}, {"delay", 1}, {"stagger", .2}};
  check(picture(scene({text}), .5) != picture(scene({text}), 3),
        "word animation and multiline layout");
  text["text"] = "AAAAAAAAAAAAAAAAAAAAAAAAAAAAAA";
  auto plainText = text;
  plainText.remove("text_animation");
  check(picture(scene({text}), 3) == picture(scene({plainText}), 3),
        "animated words retain all wrapped lines");
  auto particles = motion::preset("motion_particles");
  check(picture(particles, 2) == picture(particles, 2) &&
            picture(particles, 1) != picture(particles, 2),
        "particles seek deterministically");
  QTemporaryDir dir;
  auto audio = dir.path() + "/audio.wav";
  QFile file(audio);
  file.open(QIODevice::WriteOnly);
  QDataStream wav(&file);
  wav.setByteOrder(QDataStream::LittleEndian);
  int frames = 96000;
  file.write("RIFF", 4);
  wav << quint32(36 + frames * 4);
  file.write("WAVEfmt ", 8);
  wav << quint32(16) << quint16(1) << quint16(2) << quint32(48000)
      << quint32(192000) << quint16(4) << quint16(16);
  file.write("data", 4);
  wav << quint32(frames * 4);
  for (int i = 0; i < frames; ++i) {
    qint16 sample =
        i < 48000
            ? 0
            : qint16(std::sin(i * 2 * 3.141592653589793 * 440 / 48000) * 16384);
    wav << sample << sample;
  }
  file.close();
  QString error;
  auto envelope =
      graphics::buildWaveform(audio, 0, 0, 2, 256, &error, {}, true);
  check(error.isEmpty() && envelope.contains("beats") &&
            envelope.contains("beat_confidence"),
        "native envelope and beat analysis");
  auto audioScene = scene({rect("audio-driven", 0, .1, .1, .8)});
  audioScene["audio"] = QJsonObject{{"source", envelope}};
  auto audioLayer = rect("audio-driven", 0, .1, .1, .8);
  audioLayer["x"] =
      QJsonObject{{"audio", "source"}, {"base", 0}, {"amount", 1}};
  audioScene["layers"] = QJsonArray{audioLayer};
  check(picture(audioScene, .2) != picture(audioScene, 1.5),
        "real source audio drives scene properties");
  auto beatEnvelope = envelope;
  beatEnvelope["beats"] = QJsonArray{.5, 1};
  audioScene["audio"] = QJsonObject{{"source", beatEnvelope}};
  check(motion::evaluate(QJsonObject{{"audio", "source"},
                                     {"channel", "beat"},
                                     {"release", .2}},
                         .5, audioScene)
                .toDouble() > .99,
        "beat-triggered animation envelope");
  auto edited = motion::withKeyframe(scene({rect("edit")}), "edit", "x", 1, .5,
                                     "smooth", &error);
  check(!edited.isEmpty() && edited["layers"]
                                     .toArray()[0]
                                     .toObject()["x"]
                                     .toObject()["keyframes"]
                                     .toArray()
                                     .size() == 2,
        "keyframe edits retain initial values");
  check(motion::withKeyframe(edited, "edit", "id", 2, "bad", "linear", &error)
            .isEmpty(),
        "structural properties cannot be animated");
  Project project;
  auto timeline = project.timeline();
  int eid = ops::insertGenerated(
      timeline, *findGeneratorPreset("animation_blank"), 0, -1, {});
  timeline.findClip(eid)->generator.data = motion::preset("motion_route");
  project.applyEdit(timeline, "motion fixture");
  Compositor cpu;
  auto cpuFrame = cpu.render(*project.snapshot(), 1000000, {640, 360});
  auto surface = createGpuSurface();
  auto gpu =
      surface ? GpuCompositor::create(surface.get(), true, &error) : nullptr;
  if (QGuiApplication::platformName() != "offscreen")
    check(bool(gpu), "GPU available");
  if (gpu) {
    auto gpuFrame = gpu->render(*project.snapshot(), 1000000, {640, 360})
                        .convertToFormat(QImage::Format_RGBA8888);
    auto cf = cpuFrame.convertToFormat(QImage::Format_RGBA8888);
    double delta = 0;
    for (int y = 0; y < cf.height(); ++y)
      for (int x = 0; x < cf.width() * 4; ++x)
        delta += std::abs(int(cf.constScanLine(y)[x]) -
                          int(gpuFrame.constScanLine(y)[x]));
    check(delta / cf.width() / cf.height() / 4 < 3, "v2 CPU/GPU parity");
    for (const auto &id : motion::presets()) {
      timeline.findClip(eid)->generator.data = motion::preset(id);
      project.applyEdit(timeline, "GPU fixture " + id);
      auto c = cpu.render(*project.snapshot(), 1500000, {640, 360}).convertToFormat(QImage::Format_RGBA8888);
      auto g = gpu->render(*project.snapshot(), 1500000, {640, 360}).convertToFormat(QImage::Format_RGBA8888);
      double difference = 0;
      for (int y = 0; y < c.height(); ++y)
        for (int x = 0; x < c.width()*4; ++x)
          difference += std::abs(int(c.constScanLine(y)[x])-int(g.constScanLine(y)[x]));
      check(difference / c.width() / c.height() / 4 < 3, "direct GPU paint parity: " + id);
      if (!artifacts.isEmpty()) {
        c.save(artifacts + "/" + id + "-cpu.png");
        g.save(artifacts + "/" + id + "-gpu.png");
      }
    }
    // A static title must exist on its first GPU frame and stay cached correctly.
    timeline.findClip(eid)->generator.data = scene({
      QJsonObject{{"type", "text"}, {"id", "title"}, {"text", "GPU FIRST FRAME"},
       {"x", .05}, {"y", .05}, {"width", .9}, {"height", .6},
       {"font_size", .12}, {"fill", "#ffffff"}}});
    project.applyEdit(timeline, "static GPU title");
    auto title = gpu->render(*project.snapshot(), 0, {640,360});
    auto reference = cpu.render(*project.snapshot(), 0, {640,360});
    auto direct = picture(timeline.findClip(eid)->generator.data, 0, {640,360});
    if (!artifacts.isEmpty()) direct.save(artifacts + "/static-title-direct.png");
    int ink = 0, referenceInk = 0;
    for (int y = 0; y < title.height(); ++y)
      for (int x = 0; x < title.width(); ++x) {
        ink += qRed(title.pixel(x,y)) > 128;
        referenceInk += qRed(reference.pixel(x,y)) > 128;
      }
    check(ink > referenceInk*.9 && ink < referenceInk*1.1, "static GPU title appears on first frame");
    QTextStream(stdout) << "Title ink GPU " << ink << " CPU " << referenceInk << Qt::endl;
    if (!artifacts.isEmpty()) {
      title.save(artifacts + "/static-title-gpu.png");
      reference.save(artifacts + "/static-title-cpu.png");
    }
    check(title == gpu->render(*project.snapshot(), 1000000, {640,360}), "static GPU title cache remains stable");
    auto packed = timeline;
    auto containers = story::compound(packed, {eid}, "GPU compound", &error);
    check(!containers.empty(), "create GPU compound fixture");
    if (!containers.empty()) {
      project.applyEdit(packed, "GPU compound");
      auto nested = gpu->render(*project.snapshot(), 1000000, {640,360});
      check(nested == title, "compound picture stays on GPU with identical output");
      auto twice = packed;
      auto outer = story::compound(twice, {containers.front()}, "GPU nested compound", &error);
      project.applyEdit(twice, "GPU nested compound");
      check(!outer.empty() && gpu->render(*project.snapshot(), 1000000, {640,360}) == title,
            "recursive compound GPU rendering retains alpha and text");
      project.applyEdit(timeline, "restore GPU fixture");
    }
    // Direct encoder output checks both colour matrices, ranges and plane layout.
    auto yuv = ff::makeFrame();
    yuv->width=640; yuv->height=360; yuv->format=AV_PIX_FMT_YUV420P;
    yuv->colorspace=AVCOL_SPC_BT709; yuv->color_range=AVCOL_RANGE_MPEG;
    av_frame_get_buffer(yuv.get(), 32);
    timeline.findClip(eid)->generator.data=scene({rect("red")});
    project.applyEdit(timeline,"GPU YUV fixture");
    check(gpu->renderYuv(*project.snapshot(),0,yuv.get()),"direct GPU YUV420 encoder output");
    check(std::abs(int(yuv->data[0][0])-63)<=1 && std::abs(int(yuv->data[1][0])-102)<=1
          && std::abs(int(yuv->data[2][0])-240)<=1,"GPU BT709 limited-range red values");
    yuv->colorspace=AVCOL_SPC_SMPTE170M;
    gpu->renderYuv(*project.snapshot(),0,yuv.get());
    check(std::abs(int(yuv->data[0][0])-81)<=1 && std::abs(int(yuv->data[1][0])-90)<=1
          && std::abs(int(yuv->data[2][0])-240)<=1,"GPU BT601 limited-range red values");
    yuv->color_range=AVCOL_RANGE_JPEG;
    gpu->renderYuv(*project.snapshot(),0,yuv.get());
    check(std::abs(int(yuv->data[0][0])-76)<=1 && std::abs(int(yuv->data[1][0])-85)<=1
          && yuv->data[2][0]==255,"GPU full-range red values");
    auto nv12=ff::makeFrame();nv12->width=640;nv12->height=360;nv12->format=AV_PIX_FMT_NV12;
    nv12->colorspace=AVCOL_SPC_BT709;nv12->color_range=AVCOL_RANGE_MPEG;
    av_frame_get_buffer(nv12.get(),32);
    check(gpu->renderYuv(*project.snapshot(),0,nv12.get()) && std::abs(int(nv12->data[1][0])-102)<=1
          && std::abs(int(nv12->data[1][1])-240)<=1,"GPU NV12 interleaved chroma output");
    if (app.arguments().contains("--benchmark")) {
      timeline.findClip(eid)->generator.data = motion::preset("motion_route");
      project.applyEdit(timeline, "GPU benchmark");
      QElapsedTimer timer;
      timer.start();
      for (int i = 0; i < 90; ++i)
        gpu->render(*project.snapshot(), i*33333, {1920,1080});
      QTextStream(stdout) << "BENCH graphics 90 HD frames " << timer.elapsed() << " ms" << Qt::endl;
    }
  }
  timeline.findClip(eid)->generator.data=motion::preset("motion_route");
  project.applyEdit(timeline,"restore editor fixture");
  auto saved = dir.path() + "/motion.mvp";
  check(project.save(saved, &error), "save scene graph");
  Project loaded;
  check(loaded.load(saved, &error) && loaded.timeline() == project.timeline(),
        "scene graph project reload is lossless");
  if (app.arguments().contains("--gpu-only"))
    return failures;
  QWidget parent;
  parent.setAttribute(Qt::WA_DontShowOnScreen);
  auto original = project.timeline();
  QTimer::singleShot(0, [&] {
    for (auto *widget : QApplication::topLevelWidgets())
      if (widget->objectName() == "graphicsComposer") {
        auto *list = widget->findChild<QListWidget *>("graphicsLayers");
        list->setCurrentRow(1);
        widget->findChild<QCheckBox *>("graphicsRecordKeys")->setChecked(true);
        widget->findChild<QDoubleSpinBox *>("graphicsPreviewTime")->setValue(2);
        widget->findChild<QDoubleSpinBox *>("graphics_x")->setValue(.15);
        if (!artifacts.isEmpty())
          widget->grab().save(artifacts + "/animation-composer.png");
        qobject_cast<QDialog *>(widget)->accept();
      }
  });
  composeGraphics(&parent, &project, eid);
  auto result = project.timeline().findClip(eid)->generator.data;
  check(result["layers"]
                .toArray()[1]
                .toObject()["x"]
                .toObject()["keyframes"]
                .toArray()
                .size() == 2,
        "composer records keys at the scrubbed time");
  project.undoStack()->undo();
  check(project.timeline() == original,
        "animation composer commits one undo step");
  QTimer::singleShot(0, [&] {
    for (auto *widget : QApplication::topLevelWidgets())
      if (widget->objectName() == "graphicsComposer") {
        auto *list = widget->findChild<QListWidget *>("graphicsLayers");
        list->setCurrentRow(2);
        widget->findChild<QCheckBox *>("graphicsEditPath")->setChecked(true);
        auto *canvas = widget->findChild<QWidget *>("graphicsCanvas");
        double h =
            std::min(double(canvas->height()), canvas->width() * 9. / 16.);
        QSizeF size(h * 16. / 9., h);
        auto hs = motion::handles(
            project.timeline().findClip(eid)->generator.data, "route", 0, size);
        QPointF origin((canvas->width() - size.width()) / 2,
                       (canvas->height() - size.height()) / 2),
            point = origin + hs[0].position;
        QMouseEvent press(QEvent::MouseButtonPress, point, canvas->mapToGlobal(point), Qt::LeftButton,
                          Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent(canvas, &press);
        QMouseEvent move(QEvent::MouseMove, point + QPointF(20, 0), canvas->mapToGlobal(point + QPointF(20, 0)),
                         Qt::NoButton, Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent(canvas, &move);
        QMouseEvent release(QEvent::MouseButtonRelease, point + QPointF(20, 0), canvas->mapToGlobal(point + QPointF(20, 0)),
                            Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
        QApplication::sendEvent(canvas, &release);
        qobject_cast<QDialog *>(widget)->accept();
      }
  });
  composeGraphics(&parent, &project, eid);
  check(project.timeline()
                .findClip(eid)
                ->generator.data["layers"]
                .toArray()[2]
                .toObject()["commands"]
                .toArray()[0]
                .toArray()[1]
                .toDouble() > 0,
        "dragging native curve handles changes geometry");
  auto grouped = scene(
      {QJsonObject{
           {"id", "assembly"}, {"type", "group"}, {"width", 1}, {"height", 1}},
       QJsonObject{{"id", "child"},
                   {"type", "rect"},
                   {"parent", "assembly"},
                   {"x", .1},
                   {"width", .2},
                   {"height", .2},
                   {"fill", "#ffffff"}}});
  timeline = project.timeline();
  timeline.findClip(eid)->generator.data = grouped;
  project.applyEdit(timeline, "group fixture");
  QTimer::singleShot(0, [&] {
    for (auto *widget : QApplication::topLevelWidgets())
      if (widget->objectName() == "graphicsComposer") {
        widget->findChild<QListWidget *>("graphicsLayers")->setCurrentRow(0);
        for (auto *button : widget->findChildren<QPushButton *>())
          if (button->text() == "Duplicate") {
            button->click();
            break;
          }
        qobject_cast<QDialog *>(widget)->accept();
      }
  });
  composeGraphics(&parent, &project, eid);
  auto duplicated = project.timeline().findClip(eid)->generator.data;
  check(duplicated["layers"].toArray().size() == 4 &&
            motion::validate(duplicated).isEmpty(),
        "duplicating a group copies its children and remaps their parents");
  QTimer::singleShot(0, [&] {
    for (auto *widget : QApplication::topLevelWidgets())
      if (widget->objectName() == "graphicsComposer") {
        widget->findChild<QListWidget *>("graphicsLayers")->setCurrentRow(0);
        for (auto *button : widget->findChildren<QPushButton *>())
          if (button->text() == "Delete") {
            button->click();
            break;
          }
        qobject_cast<QDialog *>(widget)->accept();
      }
  });
  composeGraphics(&parent, &project, eid);
  auto deleted = project.timeline().findClip(eid)->generator.data;
  check(deleted["layers"].toArray().size() == 2 &&
            motion::validate(deleted).isEmpty(),
        "deleting a group removes its children without orphaned parents");
  timeline=project.timeline();
  timeline.findClip(eid)->generator.data=scene({rect("a",.1,.1,.1,.1),rect("b",.4,.3,.1,.1)});
  project.applyEdit(timeline,"workflow fixture");
  int beforeWorkflow=project.undoStack()->count();
  QTimer::singleShot(0,[&]{for(auto* widget:QApplication::topLevelWidgets())if(widget->objectName()=="graphicsComposer") {
    auto* layers=widget->findChild<QListWidget*>("graphicsLayers");layers->setCurrentRow(0);layers->item(1)->setSelected(true);
    widget->findChild<QPushButton*>("graphicsArrange")->click();
    widget->findChild<QPushButton*>("graphicsLock")->click();
    check(!widget->findChild<QLineEdit*>("graphicsLayerName")->isEnabled(),"locking selection disables direct property editing");
    widget->findChild<QPushButton*>("graphicsUnlock")->click();
    check(widget->findChild<QLineEdit*>("graphicsLayerName")->isEnabled(),"unlock restores property editing");
    qobject_cast<QDialog*>(widget)->accept();
  }});
  composeGraphics(&parent,&project,eid);
  auto arranged=project.timeline().findClip(eid)->generator.data["layers"].toArray();
  check(arranged.size()==2&&std::abs(arranged[0].toObject()["x"].toDouble())<.00001&&std::abs(arranged[1].toObject()["x"].toDouble())<.00001,"composer arranges multiple selected layers in one operation");
  check(project.undoStack()->count()==beforeWorkflow+1,"composer workflow apply produces one undo step");
  project.undoStack()->undo();check(project.timeline()==timeline,"undo restores the scene before workflow edits");
  // The Director: a scene written as a script is built when the composer opens, and Apply keeps the script with it.
  {
    timeline = project.timeline();
    timeline.findClip(eid)->generator.data = QJsonObject{
        {"version", 2}, {"layers", QJsonArray{}},
        {"director", QJsonObject{{"script", "GUS walks in and waves.\nGUS: Hello there."},{"base", QJsonObject{{"version", 2}, {"layers", QJsonArray{}}}}}}};
    project.applyEdit(timeline, "director fixture");
    QTimer::singleShot(0, [&] {
      for (auto *widget : QApplication::topLevelWidgets())
        if (widget->objectName() == "graphicsComposer") {
          if (auto *director = widget->findChild<QPushButton *>("graphicsDirectorMode"))
            director->click();
          if (auto *script = widget->findChild<QPlainTextEdit *>("directorScript"))
            script->appendPlainText("GUS jumps.");
          QTimer::singleShot(600, widget, [widget] { // (after the script settles)
            for (auto *b : widget->findChildren<QPushButton *>())
              if (b->text() == QStringLiteral("Apply") && b->isVisible()) {
                b->click();
                return;
              }
            qobject_cast<QDialog *>(widget)->accept();
          });
        }
    });
    composeGraphics(&parent, &project, eid);
    const QJsonObject directed = project.timeline().findClip(eid)->generator.data;
    bool gus = false;
    for (auto v : directed["layers"].toArray())
      gus = gus || v.toObject()["id"].toString() == "gus";
    check(gus && directed["director"].toObject()["script"].toString().endsWith("GUS jumps.") && motion::validate(directed).isEmpty(),
          "the Director builds a scripted scene when the composer opens, and Apply keeps the edited script with it");
  }
  return failures;
}
