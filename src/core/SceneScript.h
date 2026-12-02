#pragma once

#include <QHash>
#include <QJsonObject>
#include <QPair>
#include <QStringList>
#include <QVector>
#include <cmath>
#include <vector>

// An animation scene written like a screenplay, one beat a line:
//
//     SET: Mission control
//     CAST: Mara is the woman
//     GUS walks in from the left.
//     GUS (excited): We have liftoff!
//     MARA looks surprised.
//     GUS points, then shrugs.
//     CAMERA: close on Mara.
//     GUS drops the mug.
//
// The beats play one after another (or where they were dragged to), and are built into a scene on top of a starting
// scene (its base): the set, the characters (from the library, if the base doesn't have them), their moves, faces and
// props, and a speech bubble for every line that has no voice yet.
namespace scene_script {

struct Beat {
    int line = 0; // the script line (from 0)
    int part = 0; // its place among the beats of that line
    QString who;  // a character's name as it reads ("Gus"); empty for SET and CAST
    QString kind; // set, cast, say, move, face, hold, drop, camera ("Camera" is its who)
    QString what; // the move, mood, set, prop or library character
    QString text; // say: the words
    double start = 0, length = 0;
    double amount = 1, speed = 1;
    double to = std::nan(""); // walk: where to (the left edge, 0 to 1 across the picture)
    bool voiced = false;      // say: timed by the character's voice track
    QString key() const { return QStringLiteral("%1:%2").arg(line).arg(part); }
};
struct Problem {
    int line = 0;
    QString message;
};

std::vector<Beat> parse(const QString& script, std::vector<Problem>* problems = nullptr);
// A character's layer id and voice binding ("Gus" -> "gus"), as motion::withCharacter makes them.
QString characterId(const QString& who);
// The characters the beats name, in the order they first appear.
QStringList cast(const std::vector<Beat>& beats);
// Times the beats one after another, `gap` seconds apart: a line as long as its words take (or as its voice: `voices`
// holds each character's lines, by character id, as start and end seconds in order), a move its natural length, a face
// or a prop at once. `overrides` ("line:part" -> {start, length, amount}) put a beat somewhere else, and the beats after
// it follow it.
void time(std::vector<Beat>& beats, const QJsonObject& overrides, const QHash<QString, QVector<QPair<double, double>>>& voices,
          double gap = .25);
// When the last beat ends.
double end(const std::vector<Beat>& beats);

// The libraries the script picks from, each a list of character / set / prop files (with their "name").
struct Library {
    std::vector<QJsonObject> characters, sets, props;
};
struct Built {
    QJsonObject scene;
    QJsonObject staged; // the base with the set and the cast in it, before any beat
};
Built build(const QJsonObject& base, const std::vector<Beat>& beats, const Library& library, std::vector<Problem>* problems = nullptr);
// A built scene edited by hand, as a new base: what the beats made is taken out again (the next build makes it again),
// and every edit stays.
QJsonObject rebase(const QJsonObject& edited, const QJsonObject& built, const QJsonObject& staged);

// The script's words, for a cheat sheet and the stage's menu.
QStringList actionWords();
QStringList moodWords();
// CAMERA: wide / close on NAME / cut to NAME / on NAME and NAME / follows whoever talks.
QStringList cameraWords();
// A line for an action picked on the stage: ("Gus", "waves") -> "GUS waves."
QString actionLine(const QString& who, const QString& phrase);

} // namespace scene_script
