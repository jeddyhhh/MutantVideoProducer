#include "core/Compositor.h"
#include "core/Effects.h"
#include "core/FrameRenderer.h"
#include "core/GpuCompositor.h"
#include "core/Retro3D.h"
#include "core/Model3D.h"
#include "core/Graphics.h"
#include "core/MotionGraphics.h"
#include "core/Project.h"
#include "core/TimelineOps.h"
#include "core/Story.h"
#include "core/SceneScript.h"
#include "core/FFmpeg.h"
#include "ui/GraphicsEditor.h"
#include "ui/Scene3DEditor.h"
#include <QDialogButtonBox>
#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QDataStream>
#include <QDialog>
#include <QDir>
#include <QDoubleSpinBox>
#include <QElapsedTimer>
#include <QFile>
#include <QFormLayout>
#include <QLabel>
#include <QLocale>
#include <QFileInfo>
#include <QJsonDocument>
#include <QLineF>
#include <QListWidget>
#include <QLineEdit>
#include <QMessageBox>
#include <QMouseEvent>
#include <QOffscreenSurface>
#include <QOpenGLContext>
#include <QPainter>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSettings>
#include <QSpinBox>
#include <QTemporaryDir>
#include <QTextStream>
#include <QTabWidget>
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
  {
    // 3D (PS1 / N64 style): a turning box over a checked floor, in fog, kept to the consoles' limits.
    auto world = [](QString style, QJsonArray objects) {
      return scene({QJsonObject{{"type", "scene3d"}, {"id", "w"}, {"x", 0}, {"y", 0}, {"width", 1}, {"height", 1}, {"style", style},
                                {"camera", QJsonObject{{"x", 0}, {"y", 1.6}, {"z", 4.5}, {"look_y", 0.4}}},
                                {"fog", QJsonObject{{"color", "#101826"}, {"near", 6}, {"far", 18}}},
                                {"objects", objects}}});
    };
    const QJsonArray objects{
        QJsonObject{{"shape", "plane"}, {"scale", 20}, {"segments", 8}, {"texture", "checker"}, {"color2", "#3b4a6b"}},
        QJsonObject{{"shape", "cube"}, {"y", 0.6}, {"color", "#e8643c"}, {"ry", keys(0, 90)}},
        QJsonObject{{"shape", "sphere"}, {"x", -1.6}, {"y", 0.5}, {"color", "#53e3d0"}},
        QJsonObject{{"shape", "cylinder"}, {"x", 1.6}, {"y", 0.5}, {"color", "#f0d040"}},
        QJsonObject{{"shape", "cone"}, {"x", 0.8}, {"y", 0.5}, {"z", -2}, {"color", "#a070f0"}},
        QJsonObject{{"shape", "pyramid"}, {"x", -0.8}, {"y", 0.5}, {"z", -2}, {"color", "#70f070"}}};
    const QJsonObject ps1 = world("ps1", objects), n64 = world("n64", objects);
    const QSize size(640, 360);
    const QImage a = picture(ps1, 0, size), b = picture(ps1, .5, size), c = picture(n64, 0, size);
    // The box in the middle is lit orange; the colours are 15-bit (each channel one of 32 levels).
    const QRgb mid = a.pixel(320, 170);
    bool fifteen = true;
    for (int y = 0; y < a.height(); y += 7)
      for (int x = 0; x < a.width(); x += 7) {
        const QRgb p = a.pixel(x, y);
        for (int ch : {qRed(p), qGreen(p), qBlue(p)})
          fifteen = fifteen && (qAlpha(p) == 0 || ch == (ch * 31 + 127) / 255 * 255 / 31);
      }
    check(motion::validate(ps1).isEmpty() && qRed(mid) > 120 && qRed(mid) > qBlue(mid) + 60 && a != b && a != c && fifteen &&
              qAlpha(a.pixel(320, 5)) == 0,
          "3D: a lit box over a floor, turning in time, PS1 and N64 differ, 15-bit colour, clear above the floor");
    QJsonArray tooMany;
    for (int i = 0; i < 1025; ++i)
      tooMany.append(QJsonObject{{"shape", "cube"}, {"scale", 0.1}});
    QJsonArray heavy;
    for (int i = 0; i < 300; ++i)
      heavy.append(QJsonObject{{"shape", "sphere"}, {"segments", 16}}); // (256 triangles each)
    check(!motion::validate(world("ps1", tooMany)).isEmpty() && !motion::validate(world("ps1", heavy)).isEmpty() &&
              !motion::validate(world("ps2", objects)).isEmpty() &&
              !motion::validate(world("ps1", {QJsonObject{{"shape", "teapot"}}})).isEmpty(),
          "3D limits: 1025 objects, over 65536 triangles, an unknown style or shape refused");
    {
      // Camera roll turns the picture: a wide bar lies across, rolled 90° it stands up.
      auto with = [&](const QJsonArray &objs, const char *group, const char *key, const QJsonValue &v) {
        QJsonObject s = world("n64", objs), l = s["layers"].toArray()[0].toObject(), g = l[group].toObject();
        g[key] = v;
        l[group] = g;
        s["layers"] = QJsonArray{l};
        return s;
      };
      auto extent = [](const QImage &img) {
        int x0 = 1 << 30, x1 = -1, y0 = 1 << 30, y1 = -1;
        for (int y = 0; y < img.height(); ++y)
          for (int x = 0; x < img.width(); ++x)
            if (const QRgb p = img.pixel(x, y); qAlpha(p) == 255 && qRed(p) > 120 && qRed(p) > qBlue(p) + 60) {
              x0 = std::min(x0, x), x1 = std::max(x1, x), y0 = std::min(y0, y), y1 = std::max(y1, y);
            }
        return QSize(x1 - x0, y1 - y0);
      };
      const QJsonArray bar{QJsonObject{{"shape", "cube"}, {"y", 0.4}, {"sx", 3}, {"sy", 0.2}, {"color", "#e8643c"}}};
      const QSize flat = extent(picture(world("n64", bar), 0, size)), up = extent(picture(with(bar, "camera", "roll", 90), 0, size));
      check(flat.width() > flat.height() * 3 && up.height() > up.width() * 3,
            QString("3D camera roll: a bar %1x%2 across, rolled 90° %3x%4").arg(flat.width()).arg(flat.height()).arg(up.width()).arg(up.height()));
      // Depth of field: focused on the near box, the far one blurs and the near one stays sharp.
      const QJsonArray two{QJsonObject{{"shape", "cube"}, {"id", "near"}, {"x", -1}, {"y", 0.5}, {"z", 2}, {"scale", 0.6}, {"color", "#e8643c"}},
                           QJsonObject{{"shape", "cube"}, {"id", "far"}, {"x", 3}, {"y", 0.5}, {"z", -8}, {"color", "#e8643c"}}};
      const QImage sharp = picture(world("n64", two), 0, size);
      auto changed = [&](const QImage &img, int from, int to) {
        int n = 0;
        for (int y = 0; y < img.height(); ++y)
          for (int x = from; x < to; ++x)
            n += img.pixel(x, y) != sharp.pixel(x, y);
        return n;
      };
      QJsonObject focus{{"distance", 2.6}, {"range", 1}, {"blur", 4}};
      const QImage byDistance = picture(with(two, "focus", "blur", 4), 0, size);
      QJsonObject s = world("n64", two), l = s["layers"].toArray()[0].toObject();
      l["focus"] = focus;
      s["layers"] = QJsonArray{l};
      const QImage focused = picture(s, 0, size);
      focus["target"] = "near";
      l["focus"] = focus;
      s["layers"] = QJsonArray{l};
      const QImage onNear = picture(s, 0, size);
      focus["target"] = "nobody";
      l["focus"] = focus;
      s["layers"] = QJsonArray{l};
      const int nearChanged = changed(focused, 0, 320), farChanged = changed(focused, 320, 640);
      check(farChanged > 200 && nearChanged < farChanged / 4 && changed(onNear, 320, 640) > 200 && byDistance != sharp &&
                !motion::validate(s).isEmpty(),
            QString("3D focus: the far box blurs (%1 pixels changed), the near one hardly (%2); on an object too; an unknown target refused")
                .arg(farChanged).arg(nearChanged));
      // The spline curve goes through its keys without stopping at them.
      const QJsonObject line{{"keyframes", QJsonArray{QJsonArray{0, 0, "spline"}, QJsonArray{1, 1, "spline"}, QJsonArray{2, 2}}}};
      QJsonObject smooth = line;
      smooth["keyframes"] = QJsonArray{QJsonArray{0, 0, "smooth"}, QJsonArray{1, 1, "smooth"}, QJsonArray{2, 2}};
      auto at = [](const QJsonObject &k, double t) { return motion::evaluate(k, t, {}).toDouble(); };
      const double through = at(line, 1.05) - at(line, 0.95), stops = at(smooth, 1.05) - at(smooth, 0.95);
      check(std::abs(through - 0.1) < 0.01 && stops < 0.03 && std::abs(at(line, 1) - 1) < 1e-9 &&
                motion::validate(scene({rect("r", 0, 0, 1, 1)})).isEmpty() &&
                motion::validate(scene({QJsonObject{{"type", "rect"}, {"id", "r"}, {"x", line}, {"y", 0}, {"width", 1}, {"height", 1}}})).isEmpty(),
            QString("spline keys: through a key at speed (%1 over 0.1 s; smooth stops: %2)").arg(through).arg(stops));
    }
    { // Keys out of order or twice at a time are put right (the last of a time kept), not refused.
      const QJsonObject messy{{"version", 2}, {"layers", QJsonArray{QJsonObject{{"type", "rect"}, {"id", "r"},
          {"x", QJsonObject{{"keyframes", QJsonArray{QJsonArray{1, 0.5}, QJsonArray{0, 0.1}, QJsonArray{1, 0.9}}}}}}}}};
      const QJsonObject tidy = motion::tidyKeys(messy);
      const QJsonArray keys = tidy["layers"].toArray()[0].toObject()["x"].toObject()["keyframes"].toArray();
      const QJsonObject route = motion::preset("motion_route");
      check(!motion::validate(messy).isEmpty() && motion::validate(tidy).isEmpty() && keys.size() == 2 && motion::tidyKeys(route) == route && keys[1].toArray()[1].toDouble() == 0.9,
            "keyframes: tidyKeys sorts them and keeps the last key of a time " + motion::validate(tidy));
    }
    {
      // Lamps, cast shadows, mirrors, chrome, the sky, biomes and weather (drawn small, on the CPU).
      QJsonArray fiveTwelve = tooMany;
      fiveTwelve.removeLast();
      QJsonArray nineLamps;
      for (int i = 0; i < 9; ++i)
        nineLamps.append(QJsonObject{{"shape", "light"}});
      check(motion::validate(world("ps1", fiveTwelve)).isEmpty() && motion::validate(world("ps1", nineLamps)).isEmpty() &&
                !retro3d::check({{"biome", "moon"}}).isEmpty() && retro3d::check({{"biome", "desert"}}).isEmpty() &&
                !retro3d::check({{"weather", "hail"}}).isEmpty() && retro3d::check({{"weather", QJsonObject{{"type", "snow"}}}}).isEmpty() &&
                !retro3d::check({{"objects", QJsonArray{QJsonObject{{"shadow", "soft"}}}}}).isEmpty() &&
                !retro3d::check({{"objects", QJsonArray{QJsonObject{{"shape", "light"}, {"target", "nobody"}}}}}).isEmpty(),
            "3D: 512 objects and 9 lights fine; an unknown biome, weather or shadow, a light's missing target refused");
      const QSize small(160, 120);
      auto draw = [&](const QJsonArray &objects, const QJsonObject &more = {}) {
        QJsonObject layer{{"style", "n64"}, {"background", "#000000"},
                          {"camera", QJsonObject{{"x", 0}, {"y", 3}, {"z", 4}, {"look_y", 0}}},
                          {"light", QJsonObject{{"x", -1}, {"y", -1}, {"z", 0}, {"ambient", 0.3}}}, {"objects", objects}};
        for (auto it = more.begin(); it != more.end(); ++it)
          layer[it.key()] = it.value();
        return retro3d::render(layer, small, {});
      };
      const QJsonObject floor{{"shape", "plane"}, {"scale", 8}, {"segments", 32}, {"color", "#ffffff"}, {"floor", true}};
      // A red point light over the floor in the dark: red under it, still dark far from it. A spot only within its cone.
      const QJsonObject dark{{"x", 0}, {"y", 1}, {"z", 0}, {"ambient", 0.05}}; // (the far light from below: the floor unlit by it)
      const QJsonObject lamp{{"shape", "light"}, {"y", 1}, {"color", "#ff2020"}, {"intensity", 2}, {"range", 2.5}};
      const QImage unlit = draw({floor}, {{"light", dark}}), lit = draw({floor, lamp}, {{"light", dark}});
      const QJsonObject spot{{"shape", "light"}, {"kind", "spot"}, {"y", 2}, {"angle", 12}, {"intensity", 3}, {"range", 5}};
      const QImage spotLit = draw({floor, spot}, {{"light", dark}});
      const QPoint under = [&] { // (the floor's middle on the screen)
        QMatrix4x4 v, pr;
        v.lookAt({0, 3, 4}, {0, 0, 0}, {0, 1, 0});
        pr.perspective(60, 160.f / 120, 0.05f, 1000);
        const QVector3D at = (pr * v).map(QVector3D(0, 0, 0));
        return QPoint(int((at.x() + 1) * 80), int((1 - at.y()) * 60));
      }();
      check(qRed(lit.pixel(under)) > qRed(unlit.pixel(under)) + 80 && qRed(lit.pixel(under)) > qGreen(lit.pixel(under)) + 80 &&
                qRed(lit.pixel(2, 2)) < 40 && qRed(spotLit.pixel(under)) > 150 && qRed(spotLit.pixel(under.x() + 45, under.y())) < 40,
            QString("3D lamps: a red point light lights the floor under it (%1 vs %2), not far off; a spot only in its cone")
                .arg(qRed(lit.pixel(under))).arg(qRed(unlit.pixel(under))));
      { // More than 8 lamps: the 8 nearest the camera light it (the red one over the floor, listed last, among them).
        QJsonArray many{floor};
        for (int i = 0; i < 8; ++i)
          many.append(QJsonObject{{"shape", "light"}, {"x", -30 - i}, {"y", 1}, {"z", -30}, {"color", "#2020ff"}, {"range", 1}});
        many.append(lamp);
        const int red = qRed(draw(many, {{"light", dark}}).pixel(under));
        check(red > qRed(unlit.pixel(under)) + 80, QString("3D: 9 lamps, the 8 nearest the camera light the picture (red %1)").arg(red));
      }
      // "visible" as 0/1 (as keyframes give it) as well as true/false: 0 hides the box.
      {
        QJsonObject hid0{{"shape", "cube"}, {"y", 0.5}, {"color", "#ffffff"}}, hidFalse = hid0, shown1 = hid0;
        hid0["visible"] = 0, hidFalse["visible"] = false, shown1["visible"] = 1;
        const int a = qGreen(draw({hid0}).pixel(under)), b = qGreen(draw({hidFalse}).pixel(under)), c = qGreen(draw({shown1}).pixel(under));
        check(a < 20 && b < 20 && c > 60, QString("3D visible 0/false hides an object, 1 shows it (%1, %2, %3)").arg(a).arg(b).arg(c));
      }
      // A cast shadow: the box's shape on the floor, away from the light (to +x); a blob only under it.
      const QJsonObject box{{"shape", "cube"}, {"y", 0.75}, {"sy", 1.5}, {"scale", 0.6}, {"color", "#e8643c"}};
      QJsonObject castBox = box, blobBox = box;
      castBox["shadow"] = "cast";
      blobBox["shadow"] = true;
      const QImage none = draw({floor, box}), cast = draw({floor, castBox}), blob = draw({floor, blobBox});
      int darkRight = 0, darkLeft = 0, blobDark = 0;
      for (int y = 0; y < 120; ++y)
        for (int x = 0; x < 160; ++x) {
          const bool darker = qGreen(cast.pixel(x, y)) + 20 < qGreen(none.pixel(x, y));
          (x > under.x() + 12 ? darkRight : x < under.x() - 12 ? darkLeft : blobDark) += darker && x != under.x() ? 1 : 0;
        }
      int blobAny = 0;
      for (int y = 0; y < 120; ++y)
        for (int x = 0; x < 160; ++x)
          blobAny += qGreen(blob.pixel(x, y)) + 20 < qGreen(none.pixel(x, y));
      check(darkLeft > 60 && darkRight < 5 && blobAny > 20 && cast != blob, // (the light shines down to -x)
            QString("3D cast shadow: the box's shape on the floor away from the light (%1 px left, %2 right); a blob differs")
                .arg(darkLeft).arg(darkRight));
      // A mirror floor shows the box upside down in it; chrome reflects the sky.
      QJsonObject mirror = floor;
      mirror["mirror"] = 0.6;
      mirror["color"] = "#203040";
      QJsonObject plain = mirror;
      plain.remove("mirror");
      auto orangeCount = [](const QImage &img) {
        int n = 0;
        for (int y = 0; y < img.height(); ++y)
          for (int x = 0; x < img.width(); ++x)
            n += qRed(img.pixel(x, y)) > qBlue(img.pixel(x, y)) + 12;
        return n;
      };
      const QJsonObject lowCam{{"camera", QJsonObject{{"x", 0}, {"y", 0.8}, {"z", 4}, {"look_y", 0.3}}}};
      const int withMirror = orangeCount(draw({mirror, box}, lowCam).copy(0, 70, 160, 50)), // (under the horizon)
                without = orangeCount(draw({plain, box}, lowCam).copy(0, 70, 160, 50));
      const QJsonObject ball{{"shape", "sphere"}, {"segments", 16}, {"y", 1}, {"scale", 2}, {"chrome", true}};
      const QImage chrome = draw({ball}, {{"sky", QJsonObject{{"top", "#2040ff"}, {"horizon", "#ffffff"}}}});
      const QRgb ballTop = chrome.pixel(80, 20), ballLow = chrome.pixel(80, 55);
      check(withMirror > without + 40 && qBlue(ballTop) > qRed(ballTop) + 40 && ballTop != ballLow,
            QString("3D mirror floor reflects the box (%1 orange px vs %2); a chrome ball reflects the sky").arg(withMirror).arg(without));
      // Biomes: a desert's sky over sand (a level camera: sky above, ground below); snow falls the same at the same time.
      const QJsonObject level{{"camera", QJsonObject{{"x", 0}, {"y", 1.5}, {"z", 4}, {"look_y", 1.5}, {"look_z", 0}}}};
      QJsonObject desert = level;
      desert["biome"] = "desert";
      const QImage dunes = draw({}, desert);
      const QRgb up = dunes.pixel(80, 3), down = dunes.pixel(80, 115);
      QJsonObject snow = level;
      snow["weather"] = QJsonObject{{"type", "snow"}, {"amount", 1}};
      snow["time"] = 2.0;
      const QImage flakes = draw({}, snow), again = draw({}, snow);
      snow["time"] = 2.5;
      const QImage later = draw({}, snow);
      int white = 0;
      for (int y = 0; y < 120; ++y)
        for (int x = 0; x < 160; ++x)
          white += qRed(flakes.pixel(x, y)) > 150;
      check(qBlue(up) > qRed(up) && qRed(down) > qBlue(down) + 30 && white > 80 && flakes == again && flakes != later,
            QString("3D biomes and weather: a desert's blue sky over sand; snow (%1 px) the same at the same time, moving").arg(white));
      if (!artifacts.isEmpty()) {
        lit.save(artifacts + "/3d_lamp.png");
        spotLit.save(artifacts + "/3d_spot.png");
        cast.save(artifacts + "/3d_cast.png");
        draw({mirror, box}, lowCam).save(artifacts + "/3d_mirror.png");
        chrome.save(artifacts + "/3d_chrome.png");
        dunes.save(artifacts + "/3d_desert.png");
        flakes.save(artifacts + "/3d_snow.png");
      }
    }
    if (!artifacts.isEmpty()) {
      a.save(artifacts + "/scene3d_ps1.png");
      c.save(artifacts + "/scene3d_n64.png");
    }
    // Parents: a child moves with its parent and hides with it; joints (pivots), sprites and blob shadows.
    auto orange = [](const QImage &img, double *mid = nullptr) {
      int n = 0;
      double sum = 0;
      for (int y = 0; y < img.height(); y += 2)
        for (int x = 0; x < img.width(); x += 2) {
          const QRgb p = img.pixel(x, y);
          if (qAlpha(p) == 255 && qRed(p) > 120 && qRed(p) > qBlue(p) + 60 && qGreen(p) < qRed(p) - 30) {
            ++n;
            sum += x;
          }
        }
      if (mid)
        *mid = n ? sum / n : -1;
      return n;
    };
    const QJsonObject root{{"shape", "empty"}, {"id", "root"}, {"x", keys(-1.5, 1.5)}};
    const QJsonObject kid{{"shape", "cube"}, {"id", "kid"}, {"parent", "root"}, {"y", 0.6}, {"color", "#e8643c"}};
    double left = 0, right = 0;
    orange(picture(world("ps1", {root, kid}), 0, size), &left);
    orange(picture(world("ps1", {root, kid}), 1, size), &right);
    QJsonObject hidden = root;
    hidden["visible"] = false;
    check(left > 0 && left < 280 && right > 360 && orange(picture(world("ps1", {hidden, kid}), 0, size)) == 0,
          QString("3D parents: the child goes with its parent (%1 to %2) and hides with it").arg(left).arg(right));
    QJsonObject arm{{"shape", "cylinder"}, {"id", "arm"}, {"y", 1}, {"sy", 1.2}, {"sx", 0.3}, {"sz", 0.3}, {"rz", 90}, {"color", "#e8643c"}};
    QJsonObject jointed = arm;
    jointed["pivot_y"] = 0.5; // (turned about its top: it sticks out to the side)
    double centred = 0, hung = 0;
    orange(picture(world("ps1", {arm}), 0, size), &centred);
    orange(picture(world("ps1", {jointed}), 0, size), &hung);
    const QJsonObject sprite{{"shape", "sprite"}, {"id", "s"}, {"y", 0.6}, {"color", "#e8643c"}};
    auto side = world("ps1", {sprite});
    {
      auto layers = side["layers"].toArray();
      auto w = layers[0].toObject();
      w["camera"] = QJsonObject{{"x", 4.5}, {"y", 0.6}, {"z", 0}, {"look_y", 0.6}};
      layers[0] = w;
      side["layers"] = layers;
    }
    const QJsonObject floor{{"shape", "plane"}, {"id", "f"}, {"scale", 6}, {"color", "#c0c0c0"}, {"floor", true}};
    QJsonObject high{{"shape", "cube"}, {"id", "h"}, {"y", 1.8}, {"scale", 0.5}, {"color", "#e8643c"}};
    QJsonObject shaded = high;
    shaded["shadow"] = true;
    auto brightness = [](const QImage &img) {
      double s = 0;
      for (int y = 0; y < img.height(); ++y)
        for (int x = 0; x < img.width(); ++x)
          s += qGray(img.pixel(x, y));
      return s;
    };
    check(std::abs(hung - centred) > 20 && orange(picture(side, 0, size)) > 200 &&
              brightness(picture(world("ps1", {floor, shaded}), 0, size)) < brightness(picture(world("ps1", {floor, high}), 0, size)) &&
              brightness(picture(world("n64", {floor, shaded}), 0, size)) < brightness(picture(world("n64", {floor, high}), 0, size)),
          "3D: a limb turns about its joint, a sprite faces a camera at its side, a blob shadow darkens the floor (PS1 and N64)");
    QJsonObject loopA{{"shape", "cube"}, {"id", "a"}, {"parent", "b"}}, loopB{{"shape", "cube"}, {"id", "b"}, {"parent", "a"}};
    QJsonObject lost{{"shape", "cube"}, {"id", "c"}, {"parent", "nobody"}};
    auto watching = world("ps1", {kid});
    {
      auto layers = watching["layers"].toArray();
      auto w = layers[0].toObject();
      w["camera"] = QJsonObject{{"target", "nobody"}};
      layers[0] = w;
      watching["layers"] = layers;
    }
    check(!motion::validate(world("ps1", {loopA, loopB})).isEmpty() && !motion::validate(world("ps1", {lost})).isEmpty() &&
              !motion::validate(world("ps1", {kid, kid})).isEmpty() && !motion::validate(watching).isEmpty() &&
              motion::validate(world("ps1", {root, kid})).isEmpty(),
          "3D parents: a circle, an unknown parent, the same id twice and an unknown camera target refused");
    {
      // Models: an OBJ box coloured by its MTL; a glTF square whose node is animated; a GLB square moved by its skin.
      QTemporaryDir dir;
      auto write = [&](const QString &name, const QByteArray &bytes) {
        QFile f(dir.filePath(name));
        f.open(QIODevice::WriteOnly);
        f.write(bytes);
        return dir.filePath(name);
      };
      write("box.mtl", "newmtl paint\nKd 0.91 0.39 0.24\n");
      QByteArray obj = "mtllib box.mtl\n";
      for (int i = 0; i < 8; ++i)
        obj += QStringLiteral("v %1 %2 %3\n").arg(i & 1 ? 1 : -1).arg(i & 2 ? 1 : -1).arg(i & 4 ? 1 : -1).toUtf8();
      obj += "usemtl paint\nf 1 3 4 2\nf 5 6 8 7\nf 1 5 7 3\nf 2 4 8 6\nf 1 2 6 5\nf -6 -2 -1 -5\n"; // (the last: counted back)
      const QString box = write("box.obj", obj);
      // A square facing +z, its corners, two key times and two places, and (for the skin) joints and weights.
      QByteArray bin;
      auto f32 = [&](float v) { bin.append(reinterpret_cast<const char *>(&v), 4); };
      for (float v : {-0.5f, -0.5f, 0.f, 0.5f, -0.5f, 0.f, 0.5f, 0.5f, 0.f, -0.5f, 0.5f, 0.f})
        f32(v);
      for (quint16 i : {0, 1, 2, 0, 2, 3})
        bin.append(reinterpret_cast<const char *>(&i), 2);
      for (float v : {0.f, 1.f, -1.5f, 0.f, 0.f, 1.5f, 0.f, 0.f})
        f32(v);
      bin.append(QByteArray(16, 0)); // (joint 0 for every corner)
      for (int i = 0; i < 4; ++i)
        for (float v : {1.f, 0.f, 0.f, 0.f})
          f32(v);
      auto view = [](int off, int len) { return QJsonObject{{"buffer", 0}, {"byteOffset", off}, {"byteLength", len}}; };
      auto accessor = [](int v, int type, int count, QString kind) {
        return QJsonObject{{"bufferView", v}, {"componentType", type}, {"count", count}, {"type", kind}};
      };
      auto gltf = [&](bool skinned, QJsonObject buffer) {
        QJsonObject attributes{{"POSITION", 0}};
        if (skinned) {
          attributes["JOINTS_0"] = 4;
          attributes["WEIGHTS_0"] = 5;
        }
        QJsonObject j{
            {"asset", QJsonObject{{"version", "2.0"}}},
            {"buffers", QJsonArray{buffer}},
            {"bufferViews", QJsonArray{view(0, 48), view(48, 12), view(60, 8), view(68, 24), view(92, 16), view(108, 64)}},
            {"accessors", QJsonArray{accessor(0, 5126, 4, "VEC3"), accessor(1, 5123, 6, "SCALAR"), accessor(2, 5126, 2, "SCALAR"),
                                     accessor(3, 5126, 2, "VEC3"), accessor(4, 5121, 4, "VEC4"), accessor(5, 5126, 4, "VEC4")}},
            {"materials", QJsonArray{QJsonObject{{"pbrMetallicRoughness", QJsonObject{{"baseColorFactor", QJsonArray{0.91, 0.39, 0.24, 1}}}}}}},
            {"meshes", QJsonArray{QJsonObject{{"primitives", QJsonArray{QJsonObject{{"attributes", attributes}, {"indices", 1}, {"material", 0}}}}}}},
            {"animations", QJsonArray{QJsonObject{{"name", "slide"},
                                                  {"samplers", QJsonArray{QJsonObject{{"input", 2}, {"output", 3}}}},
                                                  {"channels", QJsonArray{QJsonObject{{"sampler", 0}, {"target", QJsonObject{{"node", skinned ? 1 : 0}, {"path", "translation"}}}}}}}}},
            {"scenes", QJsonArray{QJsonObject{{"nodes", skinned ? QJsonArray{0, 1} : QJsonArray{0}}}}}};
        // Skinned: the mesh's own node is far off to the side (a skinned mesh ignores it); its joint carries it.
        j["nodes"] = skinned ? QJsonArray{QJsonObject{{"mesh", 0}, {"skin", 0}, {"translation", QJsonArray{5, 0, 0}}}, QJsonObject{{"name", "bone"}}}
                             : QJsonArray{QJsonObject{{"children", QJsonArray{1}}}, QJsonObject{{"mesh", 0}}};
        if (skinned)
          j["skins"] = QJsonArray{QJsonObject{{"joints", QJsonArray{1}}}};
        return QJsonDocument(j).toJson(QJsonDocument::Compact);
      };
      const QString text = write("square.gltf", gltf(false, {{"byteLength", bin.size()}, {"uri", "data:application/octet-stream;base64," + QString::fromLatin1(bin.toBase64())}}));
      QByteArray json = gltf(true, {{"byteLength", bin.size()}});
      json.append(QByteArray((4 - json.size() % 4) % 4, ' '));
      QByteArray glb = "glTF";
      auto u32 = [&](quint32 v) { glb.append(reinterpret_cast<const char *>(&v), 4); };
      u32(2);
      u32(quint32(12 + 8 + json.size() + 8 + bin.size()));
      u32(quint32(json.size()));
      u32(0x4E4F534A);
      glb += json;
      u32(quint32(bin.size()));
      u32(0x004E4942);
      glb += bin;
      const QString skinnedFile = write("skinned.glb", glb);
      auto model = [](const QString &file) { return QJsonObject{{"shape", "model"}, {"id", QFileInfo(file).baseName()}, {"model", file}, {"y", 0.6}}; };
      double start = 0, end = 0, skinStart = 0, skinEnd = 0, still = 0;
      const int boxSeen = orange(picture(world("ps1", {model(box)}), 0, size));
      orange(picture(world("ps1", {model(text)}), 0, size), &start);
      orange(picture(world("n64", {model(text)}), 0.9, size), &end);
      orange(picture(world("ps1", {model(skinnedFile)}), 0, size), &skinStart);
      orange(picture(world("ps1", {model(skinnedFile)}), 0.9, size), &skinEnd);
      QJsonObject stopped = model(text);
      stopped["animation"] = -1;
      orange(picture(world("ps1", {stopped}), 0.9, size), &still);
      check(motion::validate(world("ps1", {model(box), model(text)})).isEmpty() && boxSeen > 400 && start > 0 && start < 280 &&
                end > 340 && skinStart > 0 && skinStart < 280 && skinEnd > 340 && std::abs(still - 320) < 20,
            QString("3D models: an OBJ box in its MTL colour (%1), a glTF node and a GLB skin animated (%2 to %3, %4 to %5), "
                    "standing still (%6)")
                .arg(boxSeen).arg(start).arg(end).arg(skinStart).arg(skinEnd).arg(still));
      QByteArray fan = "";
      for (int i = 0; i < 66000; ++i)
        fan += QStringLiteral("v %1 %2 0\n").arg(std::cos(i * 0.00009)).arg(std::sin(i * 0.00009)).toUtf8();
      fan += "f";
      for (int i = 1; i <= 66000; ++i)
        fan += " " + QByteArray::number(i);
      const QString big = write("big.obj", fan + "\n"), broken = write("broken.glb", "glTF not really"),
                    badFace = write("bad.obj", "v 0 0 0\nf 1 2 3\n");
      check(!motion::validate(world("ps1", {model(big)})).isEmpty() && !motion::validate(world("ps1", {model(broken)})).isEmpty() &&
                !motion::validate(world("ps1", {model(badFace)})).isEmpty() &&
                !motion::validate(world("ps1", {QJsonObject{{"shape", "model"}}})).isEmpty() &&
                motion::validate(world("ps1", {model(dir.filePath("gone.glb"))})).isEmpty(),
            "3D models: over 65536 triangles, a broken GLB, a face off the end and no file refused; a missing file just isn't drawn");
      { // A hat on a part ("bone"): it moves as that part does; without one it stays where the model is.
        QJsonObject body = model(skinnedFile);
        body["id"] = "body";
        body["color"] = "#000000"; // (only the hat is orange)
        QJsonObject hat{{"shape", "cube"}, {"id", "hat"}, {"parent", "body"}, {"bone", "bone"}, {"scale", 0.3}, {"y", 0.6}, {"color", "#e8643c"}};
        QJsonObject fixed = hat;
        fixed.remove("bone");
        double on0 = 0, on1 = 0, off0 = 0, off1 = 0;
        orange(picture(world("ps1", {body, hat}), 0, size), &on0);
        orange(picture(world("ps1", {body, hat}), 0.9, size), &on1);
        orange(picture(world("ps1", {body, fixed}), 0, size), &off0);
        orange(picture(world("ps1", {body, fixed}), 0.9, size), &off1);
        QJsonObject wrong = hat, notModel = hat;
        wrong["bone"] = "nope";
        notModel["parent"] = "box";
        const QJsonObject box{{"shape", "cube"}, {"id", "box"}};
        check(motion::validate(world("ps1", {body, hat})).isEmpty() && on0 > 0 && std::abs((on1 - on0) - (skinEnd - skinStart)) < 25 &&
                  std::abs(off1 - off0) < 5 && !motion::validate(world("ps1", {body, wrong})).isEmpty() &&
                  !motion::validate(world("ps1", {body, box, notModel})).isEmpty(),
              QString("3D bones: a hat on the part moves with it (%1 to %2, the model %3 to %4), not without (%5 to %6); "
                      "an unknown part or a parent that isn't a model refused")
                  .arg(on0).arg(on1).arg(skinStart).arg(skinEnd).arg(off0).arg(off1));
      }
      { // A pose: a part turned on top of the animation (keyed too), what hangs from it going along; checked against its parts.
        QJsonObject still = model(skinnedFile);
        still["animation"] = -1;
        QJsonObject turned = still, keyed = still, rolled = still;
        turned["pose"] = QJsonObject{{"bone", QJsonObject{{"ry", 90}}}};
        keyed["pose"] = QJsonObject{{"bone", QJsonObject{{"ry", QJsonObject{{"keyframes", QJsonArray{QJsonArray{0, 0}, QJsonArray{1, 90}}}}}}}};
        keyed["id"] = "keyed";
        rolled["id"] = "body";
        rolled["color"] = "#000000";
        const QJsonObject hat{{"shape", "cube"}, {"id", "hat"}, {"parent", "body"}, {"bone", "bone"}, {"scale", 0.2}, {"y", 0.8}, {"color", "#e8643c"}};
        double up = 0, over = 0;
        orange(picture(world("ps1", {rolled, hat}), 0, size), &up);
        rolled["pose"] = QJsonObject{{"bone", QJsonObject{{"rz", 90}}}};
        orange(picture(world("ps1", {rolled, hat}), 0, size), &over);
        const int flat = orange(picture(world("ps1", {still}), 0, size)), side = orange(picture(world("ps1", {turned}), 0, size)),
                  key0 = orange(picture(world("ps1", {keyed}), 0, size)), key1 = orange(picture(world("ps1", {keyed}), 1, size));
        QJsonObject noPart = turned, notModel{{"shape", "cube"}, {"id", "c"}, {"pose", QJsonObject{{"x", QJsonObject{}}}}};
        noPart["pose"] = QJsonObject{{"nope", QJsonObject{{"rz", 5}}}};
        check(motion::validate(world("ps1", {turned, keyed})).isEmpty() && flat > 400 && side < flat / 10 && key0 > 400 && key1 < key0 / 10 &&
                  over < up - 30 && !motion::validate(world("ps1", {noPart})).isEmpty() && !motion::validate(world("ps1", {notModel})).isEmpty(),
              QString("3D pose: a part turned edge-on (%1 to %2 pixels), keyed (%3 to %4), a hat on it swung over (%5 to %6); "
                      "an unknown part or a pose on something that isn't a model refused")
                  .arg(flat).arg(side).arg(key0).arg(key1).arg(up).arg(over));
      }
      { // The models that come with MVP (data/models/3d): every one loads, small enough for a layer.
        QStringList bad;
        int count = 0;
        for (const QString &sub : {QStringLiteral("animals"), QStringLiteral("cars"), QStringLiteral("characters")})
          for (const QFileInfo &f : QDir("data/models/3d/" + sub).entryInfoList({"*.glb"}, QDir::Files)) {
            ++count;
            QString error;
            if (!motion::validate(world("n64", {model(f.absoluteFilePath())})).isEmpty() || !model3d::load(f.absoluteFilePath(), &error))
              bad << f.fileName() + " " + error;
          }
        check(count == 54 && bad.isEmpty(), QString("3D models included: %1 load and fit a layer %2").arg(count).arg(bad.join(", ")));
        // The people's drawn mouth ("mouth": false leaves it out for a lip-sync one): 8 triangles on each but the
        // zombie (6) and the knight (a visor, none).
        QStringList mouths;
        for (const QFileInfo &f : QDir("data/models/3d/characters").entryInfoList({"*.glb"}, QDir::Files)) {
          int n = 0;
          for (const model3d::Triangle &t : model3d::load(f.absoluteFilePath())->pose(-1, 0, true))
            n += t.mouth;
          mouths << f.baseName().mid(10) + "=" + QString::number(n);
        }
        check(mouths.join(" ").count("=8") == 18 && mouths.contains("zombie=6") && mouths.contains("knight=0"), "3D people's drawn mouths found: " + mouths.join(" "));
      }
      { // The camera's frame: a cube framed 1 unit high fills more of the picture than framed 6 high, from as far off.
        auto framed = [&](QJsonValue frame) {
          QJsonObject s = world("n64", {QJsonObject{{"shape", "cube"}, {"id", "c"}, {"x", 3}, {"y", 0.5}, {"color", "#e8643c"}}});
          QJsonArray layers = s["layers"].toArray();
          QJsonObject l = layers[0].toObject();
          l["camera"] = QJsonObject{{"x", 0}, {"y", 0}, {"z", 30}, {"target", "c"}, {"frame", frame}};
          layers[0] = l;
          s["layers"] = layers;
          return orange(picture(s, 0, size));
        };
        const int close = framed(1), wide = framed(6), far = framed("wide");
        check(close > wide * 4 && wide > 0 && far > 0, QString("3D camera frame: 1 unit high %1 pixels, 6 high %2, wide %3").arg(close).arg(wide).arg(far));
      }
      { // recolor: a character's texture painted over (all of it, green) draws green; a bad area is refused.
        const QString man = QFileInfo("data/models/3d/characters/character-male-c.glb").absoluteFilePath();
        QJsonObject green = model(man), bad = model(man);
        green["recolor"] = QJsonArray{QJsonObject{{"area", QJsonArray{0, 0, 1, 1}}, {"color", "#00ff00"}}};
        bad["recolor"] = QJsonArray{QJsonObject{{"area", QJsonArray{0, 0, 2}}, {"color", "#00ff00"}}};
        auto greens = [&](const QImage &img) {
          int n = 0;
          for (int y = 0; y < img.height(); ++y)
            for (int x = 0; x < img.width(); ++x)
              n += qGreen(img.pixel(x, y)) > qRed(img.pixel(x, y)) + 60 && qGreen(img.pixel(x, y)) > qBlue(img.pixel(x, y)) + 60;
          return n;
        };
        const int plain = greens(picture(world("n64", {model(man)}), 0, size)), painted = greens(picture(world("n64", {green}), 0, size));
        check(painted > plain + 200 && !motion::validate(world("n64", {bad})).isEmpty(),
              QString("3D recolor: the model's texture painted green (%1 green pixels, %2 before); a bad area refused").arg(painted).arg(plain));
      }
      { // The environment presets (models/3d/environments): valid scenes whose every model loads (beside the program).
        QStringList bad;
        int count = 0;
        for (const QFileInfo &f : QDir("data/models/3d/environments").entryInfoList({"*.json"}, QDir::Files)) {
          ++count;
          QFile file(f.filePath());
          file.open(QIODevice::ReadOnly);
          QJsonObject layer = QJsonDocument::fromJson(file.readAll()).object()["layer"].toObject();
          for (auto [k, v] : {std::pair{"id", QJsonValue("w")}, {"x", 0}, {"y", 0}, {"width", 1}, {"height", 1}})
            layer[k] = v;
          if (const QString e = motion::validate(scene({layer})); !e.isEmpty())
            bad << f.fileName() + ": " + e;
          if (!artifacts.isEmpty()) // (a picture of each, through its own camera)
            picture(scene({layer}), 0, QSize(480, 270)).save(artifacts + "/environment_" + f.baseName() + ".png");
          for (const QJsonValue o : layer["objects"].toArray())
          {
            if (const QString m = o.toObject()["model"].toString(); !m.isEmpty() && !model3d::load(m))
              bad << f.fileName() + ": no " + m;
            if (const QString t = o.toObject()["texture"].toString(); t.startsWith("models/") && !QFileInfo::exists("data/" + t))
              bad << f.fileName() + ": no " + t;
          }
        }
        check(count == 61 && bad.isEmpty(), QString("3D environments: %1 presets, valid, every model found %2").arg(count).arg(bad.join(", ")));
      }
      // Corrupted models: holes torn in a model (the same every frame); 0 leaves it whole.
      QByteArray grid = "mtllib box.mtl\nusemtl paint\n";
      for (int y = 0; y <= 24; ++y)
        for (int x = 0; x <= 24; ++x)
          grid += QStringLiteral("v %1 %2 0.8\n").arg(-1.2 + x * 0.1).arg(-0.6 + y * 0.05).toUtf8();
      for (int y = 0; y < 24; ++y)
        for (int x = 0; x < 24; ++x) {
          const int c = y * 25 + x + 1;
          grid += QStringLiteral("f %1 %2 %3 %4\n").arg(c).arg(c + 1).arg(c + 26).arg(c + 25).toUtf8();
        }
      const QString sheet = write("sheet.obj", grid);
      auto torn = [&](double amount) {
        QJsonObject s = world("n64", {model(sheet)});
        QJsonArray layers = s["layers"].toArray();
        QJsonObject l = layers[0].toObject();
        l["corrupt_models"] = amount;
        layers[0] = l;
        s["layers"] = layers;
        return orange(picture(s, 0, size));
      };
      const int whole = torn(0), ripped = torn(0.8), again = torn(0.8);
      check(whole > 500 && ripped < whole * 0.8 && ripped > whole * 0.2 && ripped == again,
            QString("3D Corrupted models: holes torn in a model, the same every time (%1 whole, %2 torn, %3 again)").arg(whole).arg(ripped).arg(again));
    }
    // The example project: valid, and it changes from PS1 to N64 style.
    QFile example("data/examples/retro-3d.mvp");
    const QJsonObject project = example.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(example.readAll()).object() : QJsonObject{};
    const QJsonObject film = project["tracks"].toArray()[0].toObject()["clips"].toArray()[0].toObject()["generator"].toObject()["data"].toObject();
    const QImage early = picture(film, 2, size), late = picture(film, 12, size);
    check(!film.isEmpty() && motion::validate(film).isEmpty() && early != late,
          "the retro-3d example is a valid scene " + motion::validate(film));
    // The 3D editor: dragging the box in the middle of the view to the right moves it along x; on a keyed x, only the
    // key at the editor's time changes.
    auto dragInEditor = [&](const QJsonObject &layer, double time) {
      QTimer::singleShot(300, [&] {
        for (auto *w : QApplication::topLevelWidgets())
          if (w->objectName() == "scene3dEditor" && w->isVisible()) {
            auto *view = w->findChild<QWidget *>("scene3dView");
            const QPointF mid(view->width() / 2.0, view->height() / 2.0), to = mid + QPointF(120, 0);
            QMouseEvent down(QEvent::MouseButtonPress, mid, view->mapToGlobal(mid), Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
            QApplication::sendEvent(view, &down);
            QMouseEvent drag(QEvent::MouseMove, to, view->mapToGlobal(to), Qt::NoButton, Qt::LeftButton, Qt::NoModifier);
            QApplication::sendEvent(view, &drag);
            QMouseEvent up(QEvent::MouseButtonRelease, to, view->mapToGlobal(to), Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
            QApplication::sendEvent(view, &up);
            w->findChild<QDialogButtonBox *>()->button(QDialogButtonBox::Ok)->click();
          }
      });
      bool changed = false;
      const QJsonObject out = editScene3d(nullptr, layer, scene({layer}), 4, time, &changed);
      return changed ? out : QJsonObject{};
    };
    QJsonObject box3d = world("ps1", {QJsonObject{{"shape", "cube"}, {"id", "box"}, {"color", "#e8643c"}}})["layers"].toArray()[0].toObject();
    box3d["camera"] = QJsonObject{{"x", 0}, {"y", 1.5}, {"z", 5}};
    const QJsonObject moved = dragInEditor(box3d, 0);
    const double movedX = moved["objects"].toArray()[0].toObject()["x"].toDouble();
    QJsonObject keyedBox = box3d;
    keyedBox["objects"] = QJsonArray{QJsonObject{{"shape", "cube"}, {"id", "box"}, {"color", "#e8643c"},
                                                 {"x", QJsonObject{{"keyframes", QJsonArray{QJsonArray{0, 0}, QJsonArray{2, 0}}}}}}};
    const QJsonArray keysAfter =
        dragInEditor(keyedBox, 0)["objects"].toArray()[0].toObject()["x"].toObject()["keyframes"].toArray();
    // The arrows: pick the box, then drag its green (y) arrow up: it rises and doesn't move sideways.
    QTimer::singleShot(300, [&] {
      for (auto *w : QApplication::topLevelWidgets())
        if (w->objectName() == "scene3dEditor" && w->isVisible()) {
          auto *view = w->findChild<QWidget *>("scene3dView");
          auto send = [&](QEvent::Type type, QPointF at, Qt::MouseButton button, Qt::MouseButtons held) {
            QMouseEvent e(type, at, view->mapToGlobal(at), button, held, Qt::NoModifier);
            QApplication::sendEvent(view, &e);
          };
          const QPointF mid(view->width() / 2.0, view->height() / 2.0);
          send(QEvent::MouseButtonPress, mid, Qt::LeftButton, Qt::LeftButton);
          send(QEvent::MouseButtonRelease, mid, Qt::LeftButton, Qt::NoButton);
          const QVariantList tips = view->property("gizmo").toList();
          if (tips.size() == 3) {
            const QPointF y = tips[1].toPointF();
            send(QEvent::MouseButtonPress, y, Qt::LeftButton, Qt::LeftButton);
            send(QEvent::MouseMove, y - QPointF(0, 60), Qt::NoButton, Qt::LeftButton);
            send(QEvent::MouseButtonRelease, y - QPointF(0, 60), Qt::LeftButton, Qt::NoButton);
          }
          w->findChild<QDialogButtonBox *>()->button(QDialogButtonBox::Ok)->click();
        }
    });
    bool lifted = false;
    const QJsonObject up = editScene3d(nullptr, box3d, scene({box3d}), 4, 0, &lifted)["objects"].toArray()[0].toObject();
    check(lifted && up["y"].toDouble() > 0.2 && std::abs(up["x"].toDouble()) < 1e-6 && std::abs(up["z"].toDouble()) < 1e-6,
          QString("3D editor: the y arrow lifts the box straight up (y %1, x %2, z %3)")
              .arg(up["y"].toDouble()).arg(up["x"].toDouble()).arg(up["z"].toDouble()));
    check(movedX > 0.3 && keysAfter.size() == 2 && keysAfter[0].toArray()[1].toDouble() > 0.3 && keysAfter[1].toArray()[1].toDouble() == 0,
          QString("3D editor: dragging moves the box (x %1), and sets only the key at that time on a keyed x").arg(movedX));
    // Runs `act` in the editor (the box in the middle picked first) and applies.
    auto inEditor = [&](const QJsonObject &layer, double time,
                        const std::function<void(QWidget *, QWidget *, const std::function<void(QEvent::Type, QPointF, Qt::MouseButton, Qt::MouseButtons)> &)> &act) {
      QTimer::singleShot(300, [&] {
        for (auto *w : QApplication::topLevelWidgets())
          if (w->objectName() == "scene3dEditor" && w->isVisible()) {
            auto *view = w->findChild<QWidget *>("scene3dView");
            auto send = [view](QEvent::Type type, QPointF at, Qt::MouseButton button, Qt::MouseButtons held) {
              QMouseEvent e(type, at, view->mapToGlobal(at), button, held, Qt::NoModifier);
              QApplication::sendEvent(view, &e);
            };
            const QPointF mid(view->width() / 2.0, view->height() / 2.0);
            send(QEvent::MouseButtonPress, mid, Qt::LeftButton, Qt::LeftButton);
            send(QEvent::MouseButtonRelease, mid, Qt::LeftButton, Qt::NoButton);
            act(w, view, send);
            w->findChild<QDialogButtonBox *>()->button(QDialogButtonBox::Ok)->click();
          }
      });
      bool changed = false;
      const QJsonObject out = editScene3d(nullptr, layer, scene({layer}), 4, time, &changed);
      return changed ? out["objects"].toArray()[0].toObject() : QJsonObject{};
    };
    auto dragFrom = [](const std::function<void(QEvent::Type, QPointF, Qt::MouseButton, Qt::MouseButtons)> &send, QPointF a, QPointF b) {
      send(QEvent::MouseButtonPress, a, Qt::LeftButton, Qt::LeftButton);
      for (int i = 1; i <= 4; ++i)
        send(QEvent::MouseMove, a + (b - a) * i / 4.0, Qt::NoButton, Qt::LeftButton);
      send(QEvent::MouseButtonRelease, b, Qt::LeftButton, Qt::NoButton);
    };
    // Turn: the green ring dragged a quarter turn anticlockwise round the box (seen from above) turns it +ry only.
    const QJsonObject turned = inEditor(box3d, 0, [&](QWidget *w, QWidget *view, const auto &send) {
      w->findChild<QPushButton *>("scene3dTurnTool")->click();
      if (!artifacts.isEmpty())
        view->grab().save(artifacts + "/scene3d_turn.png");
      const QVariantList tips = view->property("gizmo").toList();
      if (tips.size() != 3)
        return;
      const QPointF c(view->width() / 2.0, view->height() / 2.0), r = tips[1].toPointF() - c;
      const QPointF a = tips[1].toPointF();
      send(QEvent::MouseButtonPress, a, Qt::LeftButton, Qt::LeftButton);
      for (int i = 1; i <= 6; ++i) { // (round the middle on the screen, anticlockwise)
        const double t = -i * 3.14159265 / 12;
        send(QEvent::MouseMove, c + QPointF(r.x() * std::cos(t) - r.y() * std::sin(t), r.x() * std::sin(t) + r.y() * std::cos(t)), Qt::NoButton, Qt::LeftButton);
      }
      send(QEvent::MouseButtonRelease, a, Qt::LeftButton, Qt::NoButton);
    });
    check(turned["ry"].toDouble() > 45 && turned["ry"].toDouble() < 135 && !turned.contains("rx") && !turned.contains("rz") && !turned.contains("x"),
          QString("3D editor: the y ring turns the box with the mouse (ry %1)").arg(turned["ry"].toDouble()));
    // Size: the x handle pulled out its own length again doubles the width; the middle square sizes it all.
    const QJsonObject wide = inEditor(box3d, 0, [&](QWidget *w, QWidget *view, const auto &send) {
      w->findChild<QPushButton *>("scene3dSizeTool")->click();
      if (!artifacts.isEmpty())
        view->grab().save(artifacts + "/scene3d_size.png");
      const QVariantList tips = view->property("gizmo").toList();
      if (tips.size() != 4)
        return;
      const QPointF tip = tips[0].toPointF(), c = tips[3].toPointF();
      dragFrom(send, tip, tip + (tip - c));
      dragFrom(send, c, c + QPointF(75, 0));
    });
    check(std::abs(wide["sx"].toDouble() - 2) < 0.3 && std::abs(wide["scale"].toDouble() - 1.5) < 0.1 && !wide.contains("sy") && !wide.contains("sz"),
          QString("3D editor: size handles (sx %1, scale %2)").arg(wide["sx"].toDouble()).arg(wide["scale"].toDouble()));
    // Record keyframes: a drag at 2 s keys x from what it was at 0 s; ◆ Key keys the place at 1 s and ✕ Key takes it away.
    const QJsonObject recorded = inEditor(box3d, 2, [&](QWidget *w, QWidget *view, const auto &send) {
      w->findChild<QCheckBox *>("scene3dRecord")->setChecked(true);
      const QPointF mid(view->width() / 2.0, view->height() / 2.0);
      dragFrom(send, mid + QPointF(-12, -12), mid + QPointF(98, -12)); // (on the box, clear of its arrows)
    });
    const QJsonArray recordedX = recorded["x"].toObject()["keyframes"].toArray();
    const QJsonObject keyed = inEditor(box3d, 1, [&](QWidget *w, QWidget *, const auto &) { w->findChild<QPushButton *>("scene3dKey")->click(); });
    const QJsonObject unkeyed = inEditor(box3d, 1, [&](QWidget *w, QWidget *, const auto &) {
      w->findChild<QPushButton *>("scene3dKey")->click();
      w->findChild<QPushButton *>("scene3dDropKey")->click();
    });
    check(recordedX.size() == 2 && recordedX[0].toArray()[0].toDouble() == 0 && recordedX[0].toArray()[1].toDouble() == 0 &&
              recordedX[1].toArray()[0].toDouble() == 2 && recordedX[1].toArray()[1].toDouble() > 0.3 &&
              keyed["ry"].toObject()["keyframes"].toArray().size() == 2 && unkeyed["x"].toObject()["keyframes"].toArray().size() == 1,
          "3D editor: Record keyframes, ◆ Key and ✕ Key");
    { // An environment loaded from the Scene tab replaces the scene's objects.
      bool changed = false;
      QTimer::singleShot(300, [&] {
        for (auto *w : QApplication::topLevelWidgets())
          if (w->objectName() == "scene3dEditor" && w->isVisible()) {
            auto *env = w->findChild<QComboBox *>("scene3dEnvironment");
            emit env->activated(std::max(0, env->findText("Graveyard")));
            w->findChild<QDialogButtonBox *>()->button(QDialogButtonBox::Ok)->click();
          }
      });
      const QJsonObject out = editScene3d(nullptr, box3d, scene({box3d}), 4, 0, &changed);
      check(changed && out["objects"].toArray().size() > 10 && out["id"] == box3d["id"] && out["width"] == box3d["width"],
            QString("3D editor: an environment preset loaded in place of the scene (%1 objects)").arg(out["objects"].toArray().size()));
    }
    { // The camera tools: Lens in mm sets the field of view, Close frames the picked box from in front, over the
      // shoulder of a second box; the limits line; the environment pictures (one for each preset).
      QJsonObject two = box3d;
      two["objects"] = QJsonArray{box3d["objects"].toArray()[0], QJsonObject{{"shape", "cube"}, {"id", "near"}, {"x", 0.6}, {"z", 1.6}}};
      QString limitsText;
      int pictures = -1;
      QJsonObject closeCam;
      bool changed = false;
      QTimer::singleShot(300, [&] {
        for (auto *w : QApplication::topLevelWidgets())
          if (w->objectName() == "scene3dEditor" && w->isVisible()) {
            w->findChild<QListWidget *>("scene3dObjects")->setCurrentRow(0);
            w->findChild<QSpinBox *>("scene3dLens")->setValue(85);
            w->findChild<QPushButton *>("scene3dFrameClose")->click();
            limitsText = w->findChild<QLabel *>("scene3dLimits")->text();
            QTimer::singleShot(400, [&] {
              for (auto *g : QApplication::topLevelWidgets())
                if (g->objectName() == "scene3dGallery" && g->isVisible()) {
                  pictures = g->findChild<QListWidget *>("scene3dGalleryGrid")->count();
                  qobject_cast<QDialog *>(g)->reject();
                }
            });
            w->findChild<QPushButton *>("scene3dEnvironmentPictures")->click();
            auto *shoulder = w->findChild<QComboBox *>("scene3dShoulder");
            shoulder->setCurrentIndex(shoulder->findData("near"));
            w->findChild<QPushButton *>("scene3dShoulderLeft")->click();
            w->findChild<QDialogButtonBox *>()->button(QDialogButtonBox::Ok)->click();
          }
      });
      const QJsonObject out = editScene3d(nullptr, two, scene({two}), 4, 0, &changed);
      const QJsonObject cam = out["camera"].toObject();
      check(changed && std::abs(cam["fov"].toDouble() - 16.07) < 0.05 && cam["z"].toDouble() > 2 && limitsText.contains("/ " + QLocale().toString(1024)) &&
                limitsText.contains("Triangles") && pictures == 61,
            QString("3D editor: Lens 85 mm = fov %1, over the shoulder of the near box (camera z %2, behind it at 1.6), limits shown, "
                    "%3 environment pictures").arg(cam["fov"].toDouble()).arg(cam["z"].toDouble()).arg(pictures));
    }
    { // A height that follows the music (♪): editing it moves its resting value and keeps it on the beat.
      QJsonObject bound = box3d;
      QJsonArray objs = bound["objects"].toArray();
      QJsonObject box = objs[0].toObject();
      box["y"] = QJsonObject{{"audio", "kick"}, {"channel", "beat"}, {"base", box["y"].toDouble(0.5)}, {"amount", 0.4}, {"release", 0.1}};
      objs[0] = box;
      bound["objects"] = objs;
      QString label;
      const QJsonObject out = inEditor(bound, 1, [&](QWidget *w, QWidget *, const auto &) {
        auto *y = w->findChild<QDoubleSpinBox *>("scene3d_y");
        label = qobject_cast<QLabel *>(qobject_cast<QFormLayout *>(y->parentWidget()->layout())->labelForField(y))->text();
        y->setValue(1.25);
      });
      check(label.startsWith(QStringLiteral("♪")) && out["y"].toObject()["audio"] == "kick" && out["y"].toObject()["base"].toDouble() == 1.25 &&
                out["y"].toObject()["amount"].toDouble() == 0.4,
            "3D editor: a setting that follows the music shows ♪, and editing it changes its resting value, still on the beat");
    }
    {
      // The new settings: a cast shadow on the picked box, a lamp aimed at it as a spot, a biome, its weather made heavier.
      QJsonObject withLamp{{"type", "scene3d"}, {"id", "w"}, {"x", 0}, {"y", 0}, {"width", 1}, {"height", 1},
                           {"camera", QJsonObject{{"x", 0}, {"y", 1.6}, {"z", 4.5}, {"look_y", 0.4}}},
                           {"objects", QJsonArray{QJsonObject{{"shape", "cube"}, {"id", "box"}, {"y", 0.6}, {"color", "#e8643c"}},
                                                  QJsonObject{{"shape", "light"}, {"id", "lamp"}, {"y", 2}}}}};
      QTimer::singleShot(300, [&] {
        for (auto *w : QApplication::topLevelWidgets())
          if (w->objectName() == "scene3dEditor" && w->isVisible()) {
            auto *view = w->findChild<QWidget *>("scene3dView");
            const QPointF mid(view->width() / 2.0, view->height() / 2.0);
            QMouseEvent down(QEvent::MouseButtonPress, mid, view->mapToGlobal(mid), Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
            QMouseEvent up(QEvent::MouseButtonRelease, mid, view->mapToGlobal(mid), Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
            QApplication::sendEvent(view, &down);
            QApplication::sendEvent(view, &up);
            w->findChild<QComboBox *>("scene3dShadow")->setCurrentIndex(2);
            w->findChild<QListWidget *>("scene3dObjects")->setCurrentRow(1);
            w->findChild<QComboBox *>("scene3dLightKind")->setCurrentIndex(1);
            auto *aim = w->findChild<QComboBox *>("scene3dLightAim");
            aim->setCurrentIndex(aim->findData("box"));
            w->findChild<QComboBox *>("scene3dBiome")->setCurrentText("snowy");
            auto *weather = w->findChild<QComboBox *>("scene3dWeather");
            weather->setCurrentIndex(weather->findData("storm"));
            if (!artifacts.isEmpty()) {
              w->findChild<QTabWidget *>("scene3dTabs")->setCurrentIndex(1);
              w->grab().save(artifacts + "/scene3d_editor_scene.png");
              w->findChild<QTabWidget *>("scene3dTabs")->setCurrentIndex(0);
              w->grab().save(artifacts + "/scene3d_editor_lamp.png");
            }
            w->findChild<QDialogButtonBox *>()->button(QDialogButtonBox::Ok)->click();
          }
      });
      bool changed = false;
      const QJsonObject out = editScene3d(nullptr, withLamp, scene({withLamp}), 4, 0, &changed);
      const QJsonArray objs = out["objects"].toArray();
      check(changed && objs[0].toObject()["shadow"] == "cast" && objs[1].toObject()["kind"] == "spot" &&
                objs[1].toObject()["target"] == "box" && out["biome"] == "snowy" && out["weather"].toObject()["type"] == "storm",
            "3D editor: a cast shadow, a spot aimed at an object, a biome and its weather set from the controls");
    }
    if (!artifacts.isEmpty() && !film.isEmpty()) { // (a picture of the editor on the example's world)
      QTimer::singleShot(600, [&] {
        for (auto *w : QApplication::topLevelWidgets())
          if (w->objectName() == "scene3dEditor" && w->isVisible()) {
            auto *view = w->findChild<QWidget *>("scene3dView");
            const QPointF at(view->width() * 0.5, view->height() * 0.55);
            QMouseEvent down(QEvent::MouseButtonPress, at, view->mapToGlobal(at), Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
            QApplication::sendEvent(view, &down);
            QMouseEvent up(QEvent::MouseButtonRelease, at, view->mapToGlobal(at), Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
            QApplication::sendEvent(view, &up);
            w->grab().save(artifacts + "/scene3d_editor.png");
            w->findChild<QDialogButtonBox *>()->button(QDialogButtonBox::Cancel)->click();
          }
      });
      editScene3d(nullptr, film["layers"].toArray()[1].toObject(), film, 18, 3, nullptr);
    }
    if (!artifacts.isEmpty())
      for (double t : {0.5, 2.0, 5.0, 8.0, 10.0, 12.0, 15.0, 17.5})
        picture(film, t, QSize(1280, 720)).save(artifacts + QString("/retro3d_%1.png").arg(t, 4, 'f', 1, '0'));
    if (!artifacts.isEmpty()) { // (sheets of the 3D transitions and PiPs: a row each, at four moments)
      QImage a(480, 270, QImage::Format_ARGB32_Premultiplied), b = a;
      for (QImage *img : {&a, &b}) {
        QPainter g(img);
        const bool first = img == &a;
        for (int i = 0; i < 6; ++i)
          g.fillRect(i * 80, 0, 80, 270, QColor::fromHsv((i * 60 + (first ? 0 : 30)) % 360, first ? 200 : 120, first ? 230 : 150));
        g.setPen(QPen(Qt::white, 6));
        g.setFont(QFont("Arial", 60, QFont::Bold));
        g.drawText(img->rect(), Qt::AlignCenter, first ? "A" : "B");
      }
      auto sheet = [&](const std::vector<std::vector<QImage>> &rows, const QString &name) { // (10 rows a page: name_1.png, ...)
        for (size_t page = 0; page * 10 < rows.size(); ++page) {
          const size_t n = std::min<size_t>(10, rows.size() - page * 10);
          QImage s(4 * 484, int(n) * 274, QImage::Format_ARGB32_Premultiplied);
          s.fill(Qt::darkGray);
          QPainter g(&s);
          for (size_t r = 0; r < n; ++r)
            for (size_t c = 0; c < rows[page * 10 + r].size(); ++c)
              g.drawImage(int(c) * 484 + 2, int(r) * 274 + 2, rows[page * 10 + r][c]);
          s.save(artifacts + "/" + name + QString("_%1.png").arg(page + 1));
        }
      };
      std::vector<std::vector<QImage>> rows;
      for (const TransitionDef &def : transitions())
        if (def.id.startsWith("3d_")) {
          rows.emplace_back();
          const Params prm = resolveParams(def.params, defaultParams(def.params), 0);
          for (double pp : {0.15, 0.4, 0.6, 0.85}) {
            QImage out(a.size(), QImage::Format_ARGB32_Premultiplied);
            def.apply(out, &a, &b, pp, prm, RenderContext());
            QImage shown(out.size(), QImage::Format_ARGB32_Premultiplied);
            shown.fill(Qt::black);
            QPainter(&shown).drawImage(0, 0, out);
            rows.back().push_back(shown);
          }
        }
      sheet(rows, "transitions3d");
      rows.clear();
      for (const EffectDef &def : videoEffects())
        if (def.id.startsWith("pip_3d_")) {
          rows.emplace_back();
          const Params prm = resolveParams(def.params, defaultParams(def.params), 0);
          for (double sec : {0.3, 0.9, 1.6, 3.1}) {
            QImage img = b;
            RenderContext rc;
            rc.time = rc.timelineTime = TimeUs(sec * 1e6);
            std::unique_ptr<EffectState> st;
            def.apply(img, prm, rc, st);
            QImage shown = a;
            QPainter(&shown).drawImage(0, 0, img);
            rows.back().push_back(shown);
          }
        }
      sheet(rows, "pips3d");
      rows.clear();
      for (const EffectDef &def : videoEffects())
        if (def.id.startsWith("fx3d_")) {
          rows.emplace_back();
          const Params prm = resolveParams(def.params, defaultParams(def.params), 0);
          for (double sec : {0.3, 0.9, 1.6, 3.1}) {
            QImage img = b;
            RenderContext rc;
            rc.time = rc.timelineTime = TimeUs(sec * 1e6);
            std::unique_ptr<EffectState> st;
            def.apply(img, prm, rc, st);
            rows.back().push_back(img);
          }
        }
      sheet(rows, "fx3d");
    }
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
    // 3D drawn by the GPU: the CPU's picture (edges can differ by a pixel), PS1 and N64, as a layer and as an effect
    // (textures, fog, a see-through ball, a blob shadow, the N64's depth buffer).
    for (const QString style : {QString("ps1"), QString("n64")})
      for (const bool asEffect : {false, true}) {
        auto three = timeline;
        Clip *clip = three.findClip(eid);
        clip->generator.data = scene({QJsonObject{
            {"type", "scene3d"}, {"id", "w"}, {"x", 0}, {"y", 0}, {"width", 1}, {"height", 1}, {"style", style},
            {"camera", QJsonObject{{"x", 0.3}, {"y", 1.6}, {"z", 4.5}, {"look_y", 0.4}}},
            {"fog", QJsonObject{{"color", "#101826"}, {"near", 4}, {"far", 14}}},
            {"objects", QJsonArray{QJsonObject{{"shape", "plane"}, {"scale", 20}, {"segments", 8}, {"texture", "checker"},
                                               {"color2", "#3b4a6b"}, {"floor", true}},
                                   QJsonObject{{"shape", "cube"}, {"y", 0.6}, {"ry", 30}, {"color", "#e8643c"}, {"shadow", true}},
                                   QJsonObject{{"shape", "sphere"}, {"x", -1.2}, {"y", 0.6}, {"z", 0.6}, {"color", "#53e3d0"}, {"opacity", 0.5}},
                                   QJsonObject{{"shape", "cylinder"}, {"x", 1.6}, {"y", 0.5}, {"color", "#f0d040"}}}}}});
        clip->effects.clear();
        if (asEffect) {
          clip->effects.push_back(makeEffectOfType("fx3d_cube", three.allocId()));
          clip->effects.back().params["console"].value = style == "n64" ? 1 : 0;
        }
        project.applyEdit(three, "3D on the GPU");
        const QImage c = cpu.render(*project.snapshot(), 500000, {640, 360}).convertToFormat(QImage::Format_RGBA8888);
        const QImage g = gpu->render(*project.snapshot(), 500000, {640, 360}).convertToFormat(QImage::Format_RGBA8888);
        int off = 0, lit = 0;
        for (int y = 0; y < c.height(); ++y)
          for (int x = 0; x < c.width(); ++x) {
            const uchar *a = c.constScanLine(y) + x * 4, *b = g.constScanLine(y) + x * 4;
            int most = 0;
            for (int ch = 0; ch < 4; ++ch)
              most = std::max(most, std::abs(int(a[ch]) - int(b[ch])));
            off += most > 24;
            lit += a[3] > 0;
          }
        const QString what = QString("3D on the GPU as the CPU draws it, %1 %2: %3 of %4 pixels differ")
                                 .arg(style, asEffect ? "effect" : "layer").arg(off).arg(c.width() * c.height());
        check(lit > c.width() * c.height() / 3 && off < c.width() * c.height() / 100, what);
        if (!artifacts.isEmpty()) {
          c.save(artifacts + QString("/3d-%1-%2-cpu.png").arg(style).arg(asEffect));
          g.save(artifacts + QString("/3d-%1-%2-gpu.png").arg(style).arg(asEffect));
        }
      }
    project.applyEdit(timeline, "restore GPU fixture");
    {
      // The renderer itself, CPU and GPU, at its own low resolution: a textured box (some texels see-through) over a
      // checked floor, a see-through ball, a shadow, fog. Only triangle edges may differ.
      QOpenGLContext gl;
      gl.setFormat(surface->format());
      if (gl.create() && gl.makeCurrent(surface.get())) {
        QImage pic(32, 32, QImage::Format_ARGB32);
        for (int y = 0; y < 32; ++y)
          for (int x = 0; x < 32; ++x)
            pic.setPixel(x, y, (x / 8 + y / 8) % 4 == 3 ? qRgba(0, 0, 0, 0) : qRgb(40 + x * 6, 250 - y * 6, (x * y) & 255));
        const auto pictures = [&](const QJsonObject &o) { return o["texture"].toString() == "pic" ? pic : QImage(); };
        for (const QString style : {QString("ps1"), QString("n64")}) {
          const QJsonObject layer{
              {"style", style}, {"camera", QJsonObject{{"x", 0.4}, {"y", 1.5}, {"z", 4}, {"look_y", 0.4}}},
              {"fog", QJsonObject{{"color", "#203040"}, {"near", 3}, {"far", 12}}},
              {"sky", QJsonObject{{"top", "#20306a"}, {"horizon", "#c0a0d0"}, {"sun", "#fff0c0"}, {"stars", 40}}},
              {"weather", QJsonObject{{"type", "snow"}, {"amount", 0.1}}}, {"time", 1.5},
              {"objects", QJsonArray{QJsonObject{{"shape", "plane"}, {"scale", 16}, {"segments", 12}, {"texture", "checker"}, {"floor", true}, {"mirror", 0.3}},
                                     QJsonObject{{"shape", "cube"}, {"y", 0.7}, {"ry", 35}, {"rx", 15}, {"texture", "pic"}, {"shadow", true}},
                                     QJsonObject{{"shape", "sphere"}, {"x", -1}, {"y", 0.6}, {"z", 0.8}, {"color", "#53e3d0"}, {"opacity", 0.6}},
                                     QJsonObject{{"shape", "sphere"}, {"x", 1.4}, {"y", 0.6}, {"z", 0.9}, {"scale", 0.7}, {"chrome", true}},
                                     QJsonObject{{"shape", "cone"}, {"x", 1.3}, {"y", 0.5}, {"z", -0.5}, {"color", "#f0d040"}, {"shadow", "cast"}},
                                     QJsonObject{{"shape", "light"}, {"x", -1.5}, {"y", 0.8}, {"z", -0.5}, {"color", "#ff4020"}, {"range", 3}}}}};
          const QImage c = retro3d::render(layer, {320, 180}, pictures);
          QImage g;
          unsigned tex = 0;
          {
            const retro3d::GpuScope on;
            tex = retro3d::renderTexture(layer, {320, 180}, pictures);
            g = retro3d::render(layer, {320, 180}, pictures);
          }
          int off = 0;
          for (int y = 0; y < c.height(); ++y)
            for (int x = 0; x < c.width(); ++x) {
              const QRgb a = c.pixel(x, y), b = g.pixel(x, y);
              off += std::max({std::abs(qRed(a) - qRed(b)), std::abs(qGreen(a) - qGreen(b)), std::abs(qBlue(a) - qBlue(b)),
                               std::abs(qAlpha(a) - qAlpha(b))}) > 9;
            }
          check(tex != 0 && g.size() == c.size() && off < c.width() * c.height() / 50,
                QString("3D renderer on the GPU (%1): %2 of %3 pixels differ from the CPU's").arg(style).arg(off).arg(c.width() * c.height()));
          if (!artifacts.isEmpty()) {
            c.save(artifacts + QString("/retro3d-%1-cpu.png").arg(style));
            g.save(artifacts + QString("/retro3d-%1-gpu.png").arg(style));
          }
        }
        gl.doneCurrent();
      }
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
  // The Director (turned on in Preferences: off at first): a scene written as a script is built when the composer
  // opens, and Apply keeps the script with it.
  {
    // (settings need a name to be kept under: this test's own, given back after)
    const QString org = QCoreApplication::organizationName(), app = QCoreApplication::applicationName();
    QCoreApplication::setOrganizationName("Mutant Video Producer");
    QCoreApplication::setApplicationName("MvpMotionTest");
    QSettings().setValue("graphics/director", true);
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
    QSettings().remove("graphics/director");
    QCoreApplication::setOrganizationName(org);
    QCoreApplication::setApplicationName(app);
    const QJsonObject directed = project.timeline().findClip(eid)->generator.data;
    bool gus = false;
    for (auto v : directed["layers"].toArray())
      gus = gus || v.toObject()["id"].toString() == "gus";
    check(gus && directed["director"].toObject()["script"].toString().endsWith("GUS jumps.") && motion::validate(directed).isEmpty(),
          "the Director builds a scripted scene when the composer opens, and Apply keeps the edited script with it");
  }
  return failures;
}
