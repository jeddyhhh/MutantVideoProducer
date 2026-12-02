#include "core/SceneScript.h"

#include "core/MotionGraphics.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QSet>
#include <algorithm>

namespace scene_script {

namespace {

struct Phrase {
    const char* words; // what the line says (after the name, lower case, without "slowly" and the like)
    const char* kind;  // move, face, hold
    const char* what;
    double amount = 1;
    double to = std::nan("");
};

// Longest first: "walks in from the right" before "walks in" before "walks".
const std::vector<Phrase>& phrases()
{
    static const std::vector<Phrase> list = [] {
        std::vector<Phrase> p = {
            {"walks in from the right", "move", "walk in", -1},
            {"walks in from the left", "move", "walk in"},
            {"comes in from the right", "move", "walk in", -1},
            {"comes in from the left", "move", "walk in"},
            {"walks in", "move", "walk in"},
            {"comes in", "move", "walk in"},
            {"enters", "move", "walk in"},
            {"walks out to the right", "move", "walk out", -1},
            {"walks out to the left", "move", "walk out"},
            {"walks out", "move", "walk out"},
            {"leaves", "move", "walk out"},
            {"exits", "move", "walk out"},
            {"walks to the left", "move", "walk", 1, .12},
            {"walks to the right", "move", "walk", 1, .72},
            {"walks to the middle", "move", "walk", 1, .43},
            {"walks to the centre", "move", "walk", 1, .43},
            {"walks to the center", "move", "walk", 1, .43},
            {"walks", "move", "walk"},
            {"waves", "move", "wave"},
            {"points", "move", "point"},
            {"shrugs", "move", "shrug"},
            {"cheers", "move", "arms up"},
            {"panics", "move", "arms up"},
            {"throws arms up", "move", "arms up"},
            {"raises arms", "move", "arms up"},
            {"jumps", "move", "jump"},
            {"hops", "move", "hop"},
            {"nods", "move", "nod"},
            {"shakes", "move", "shake"},
            {"shivers", "move", "shake"},
            {"spins", "move", "spin"},
            {"turns around", "move", "spin"},
            {"sits down", "move", "sit"},
            {"sits", "move", "sit"},
            {"stands up", "move", "stand"},
            {"stands", "move", "stand"},
            {"falls over", "move", "fall"},
            {"falls down", "move", "fall"},
            {"falls", "move", "fall"},
            {"gets up", "move", "get up"},
            {"floats", "move", "float"},
            {"blinks", "move", "blink"},
            {"pops up", "move", "pop"},
            {"appears", "move", "pop"},
            {"squashes", "move", "squash"},
            {"frowns", "face", "angry"},
            {"scowls", "face", "angry"},
            {"smirks", "face", "smug"},
            {"gasps", "face", "surprised"},
            {"cries", "face", "sad"},
            {"sulks", "face", "sad"},
            {"calms down", "face", "neutral"},
            {"smiles", "face", "neutral"},
        };
        std::stable_sort(p.begin(), p.end(), [](const Phrase& a, const Phrase& b) { return qstrlen(a.words) > qstrlen(b.words); });
        return p;
    }();
    return list;
}

// A mood word to one of the library characters' faces (motion::expressions).
QString moodOf(QString word)
{
    word = word.trimmed().toLower();
    static const QHash<QString, QString> map = {
        {"angry", "angry"},         {"cross", "angry"},     {"mad", "angry"},          {"furious", "angry"},  {"annoyed", "angry"},
        {"grumpy", "angry"},        {"sad", "sad"},         {"upset", "sad"},          {"unhappy", "sad"},    {"crying", "sad"},
        {"gloomy", "sad"},          {"worried", "sad"},     {"surprised", "surprised"}, {"shocked", "surprised"},
        {"amazed", "surprised"},    {"excited", "surprised"}, {"scared", "surprised"}, {"afraid", "surprised"},
        {"astonished", "surprised"}, {"smug", "smug"},      {"proud", "smug"},         {"sly", "smug"},       {"pleased", "smug"},
        {"neutral", "neutral"},     {"calm", "neutral"},    {"happy", "neutral"},      {"relaxed", "neutral"}, {"fine", "neutral"},
    };
    return map.value(word);
}

QString titled(const QString& name)
{
    QString out = name.trimmed().toLower();
    bool start = true;
    for (QChar& c : out) {
        if (start && c.isLetter())
            c = c.toUpper();
        start = c.isSpace() || c == QLatin1Char('-');
    }
    return out;
}

// "slowly", "a lot"... taken out of an action, as a speed (a length factor) and an amount.
QString modifiers(QString text, double* speed, double* amount)
{
    static const std::vector<std::tuple<const char*, double, double>> words = {
        {"very slowly", 2.5, 1}, {"slowly", 1.8, 1}, {"quickly", .6, 1}, {"fast", .6, 1},  {"a lot", 1, 1.6},
        {"wildly", 1, 1.6},      {"a little", 1, .5}, {"slightly", 1, .5}, {"a bit", 1, .5}, {"gently", 1, .5},
    };
    for (const auto& [w, s, a] : words) {
        const QRegularExpression re(QStringLiteral("\\b%1\\b").arg(QRegularExpression::escape(QLatin1String(w))));
        if (text.contains(re)) {
            text.remove(re);
            *speed *= s;
            *amount *= a;
        }
    }
    static const QRegularExpression possessive(QStringLiteral("\\b(his|her|their|its)\\b"));
    text.remove(possessive);
    return text.simplified();
}

bool matches(const QString& name, const QString& words)
{
    const QString n = name.toLower();
    for (const QString& w : words.toLower().split(QRegularExpression(QStringLiteral("[^a-z0-9]+")), Qt::SkipEmptyParts))
        if (w.size() > 2 && !QStringList{"the", "and", "with"}.contains(w) && n.contains(w))
            return true;
    return n == words.toLower().trimmed();
}

// The library file whose name says it best (every word of `words` found in it scores).
const QJsonObject* findIn(const std::vector<QJsonObject>& list, const QString& words)
{
    const QStringList want = words.toLower().split(QRegularExpression(QStringLiteral("[^a-z0-9]+")), Qt::SkipEmptyParts);
    const QJsonObject* best = nullptr;
    int bestScore = 0;
    for (const auto& item : list) {
        const QString name = item.value("name").toString().toLower();
        if (name == words.toLower().trimmed())
            return &item;
        int score = 0;
        for (const QString& w : want)
            if (w.size() > 1 && !QStringList{"the", "a", "an", "with", "in"}.contains(w) && name.contains(w))
                score += int(w.size());
        if (score > bestScore) {
            best = &item;
            bestScore = score;
        }
    }
    return best;
}

QJsonObject layerById(const QJsonObject& scene, const QString& id)
{
    for (const auto& v : scene.value("layers").toArray())
        if (v.toObject().value("id").toString() == id)
            return v.toObject();
    return {};
}

} // namespace

QString characterId(const QString& who)
{
    QString key; // (as motion::withCharacter names a character)
    for (QChar c : who.trimmed().toLower())
        if (c.isLetterOrNumber())
            key += c;
        else if (!key.isEmpty() && !key.endsWith(QLatin1Char('_')))
            key += QLatin1Char('_');
    while (key.endsWith(QLatin1Char('_')))
        key.chop(1);
    return key;
}

std::vector<Beat> parse(const QString& script, std::vector<Problem>* problems)
{
    std::vector<Beat> beats;
    auto problem = [&](int line, const QString& message) {
        if (problems)
            problems->push_back({line, message});
    };
    static const QRegularExpression setLine(QStringLiteral("^set\\s*:\\s*(.+)$"), QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression castLine(QStringLiteral("^cast\\s*:\\s*(.+?)\\s+(?:is|as)\\s+(?:the\\s+|a\\s+|an\\s+)?(.+?)\\.?$"),
                                             QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression cameraLine(QStringLiteral("^camera\\s*:\\s*(.+)$"), QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression sayLine(
        QStringLiteral("^([A-Za-z][\\w'-]*(?:\\s[A-Za-z][\\w'-]*){0,2})\\s*(?:\\(([^)]*)\\))?\\s*:\\s*(.+)$"));
    static const QRegularExpression saysLine(QStringLiteral("^(.+?)\\s+says\\s*[\"“](.+?)[\"”]?\\.?$"), QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression joins(QStringLiteral("\\s*(?:,\\s*and then|,\\s*then|\\band then\\b|\\bthen\\b|,\\s*and\\b|\\band\\b|,)\\s*"));
    const QStringList lines = script.split(QLatin1Char('\n'));
    // Names first (from the lines people say and the cast lines), so an action line can start with a name of two words.
    QStringList names;
    for (const QString& raw : lines) {
        const QString line = raw.trimmed();
        if (setLine.match(line).hasMatch() || cameraLine.match(line).hasMatch())
            continue;
        if (const auto m = castLine.match(line); m.hasMatch())
            names << titled(m.captured(1));
        else if (const auto s = sayLine.match(line); s.hasMatch())
            names << titled(s.captured(1));
    }
    names.removeDuplicates();
    std::sort(names.begin(), names.end(), [](const QString& a, const QString& b) { return a.size() > b.size(); });
    for (int n = 0; n < lines.size(); ++n) {
        const QString line = lines[n].trimmed();
        if (line.isEmpty() || line.startsWith(QLatin1Char('#')))
            continue;
        if (const auto m = setLine.match(line); m.hasMatch()) {
            Beat b;
            b.line = n;
            b.kind = QStringLiteral("set");
            b.what = m.captured(1).trimmed().remove(QRegularExpression(QStringLiteral("\\.$")));
            beats.push_back(b);
            continue;
        }
        if (const auto m = cameraLine.match(line); m.hasMatch()) {
            // CAMERA: wide / close on Gus / cut to Mara / on Gus and Mara / follows whoever talks
            Beat b;
            b.line = n;
            b.who = QStringLiteral("Camera");
            b.kind = QStringLiteral("camera");
            QString how = m.captured(1).trimmed().toLower();
            while (how.endsWith(QLatin1Char('.')))
                how.chop(1);
            how = modifiers(how, &b.speed, &b.amount);
            static const QRegularExpression onTwo(QStringLiteral("^(?:two shot |two-shot )?(?:close(?:-up| up)? on |on |of )?(.+?) and (.+)$"));
            static const QRegularExpression onOne(
                QStringLiteral("^(?:(cut)s? to|close(?:-up| up)? on|zooms? in on|closes in on|goes to|on|cut to)\\s+(.+)$"));
            if (how.contains(QLatin1String("follow")) || how.contains(QLatin1String("whoever"))) {
                b.what = QStringLiteral("follow");
            } else if (how.startsWith(QLatin1String("wide")) || how.contains(QLatin1String("zooms out")) || how == QLatin1String("pulls back")) {
                b.what = QStringLiteral("wide");
            } else if (const auto two = onTwo.match(how); two.hasMatch()) {
                b.what = QStringLiteral("two");
                b.text = titled(two.captured(1)) + QLatin1Char('|') + titled(two.captured(2));
            } else if (const auto one = onOne.match(how); one.hasMatch()) {
                b.what = one.captured(1).isEmpty() ? QStringLiteral("close") : QStringLiteral("cut");
                b.text = titled(one.captured(2));
            } else {
                problem(n, QStringLiteral("Line %1: the camera can go wide, close on someone, cut to someone, be on two people "
                                          "(on Gus and Mara) or follow whoever talks.").arg(n + 1));
                continue;
            }
            beats.push_back(b);
            continue;
        }
        if (const auto m = castLine.match(line); m.hasMatch()) {
            Beat b;
            b.line = n;
            b.kind = QStringLiteral("cast");
            b.who = titled(m.captured(1));
            b.what = m.captured(2).trimmed();
            beats.push_back(b);
            continue;
        }
        if (const auto m = sayLine.match(line); m.hasMatch()) {
            int part = 0;
            const QString who = titled(m.captured(1));
            if (!m.captured(2).trimmed().isEmpty()) {
                if (const QString mood = moodOf(m.captured(2)); !mood.isEmpty()) {
                    Beat f;
                    f.line = n;
                    f.part = part++;
                    f.who = who;
                    f.kind = QStringLiteral("face");
                    f.what = mood;
                    beats.push_back(f);
                }
            }
            Beat b;
            b.line = n;
            b.part = part;
            b.who = who;
            b.kind = QStringLiteral("say");
            b.text = m.captured(3).trimmed();
            if (b.text.size() > 1 && (b.text.startsWith(QLatin1Char('"')) || b.text.startsWith(QChar(0x201C))))
                b.text = b.text.mid(1, b.text.size() - (b.text.endsWith(QLatin1Char('"')) || b.text.endsWith(QChar(0x201D)) ? 2 : 1));
            beats.push_back(b);
            continue;
        }
        if (const auto m = saysLine.match(line); m.hasMatch()) {
            Beat b;
            b.line = n;
            b.who = titled(m.captured(1));
            b.kind = QStringLiteral("say");
            b.text = m.captured(2).trimmed();
            beats.push_back(b);
            continue;
        }
        // An action line: the name, then what they do ("walks in and waves", "looks surprised", "holds a mug").
        QString who, rest;
        for (const QString& name : names)
            if (line.toLower().startsWith(name.toLower() + QLatin1Char(' '))) {
                who = name;
                rest = line.mid(name.size());
                break;
            }
        if (who.isEmpty()) {
            const qsizetype space = line.indexOf(QLatin1Char(' '));
            if (space <= 0 || !line.at(0).isLetter()) {
                problem(n, QStringLiteral("Line %1: start with a name (GUS waves.), a name and a colon (GUS: Hello.), SET: or CAST:.").arg(n + 1));
                continue;
            }
            who = titled(line.left(space));
            rest = line.mid(space);
        }
        rest = rest.trimmed().toLower();
        while (rest.endsWith(QLatin1Char('.')) || rest.endsWith(QLatin1Char('!')))
            rest.chop(1);
        int part = 0;
        for (QString action : rest.split(joins, Qt::SkipEmptyParts)) {
            Beat b;
            b.line = n;
            b.part = part;
            b.who = who;
            action = modifiers(action, &b.speed, &b.amount);
            static const QRegularExpression face(QStringLiteral("^(?:looks|is|gets|seems|feels|becomes|turns)\\s+(?:very\\s+|really\\s+)?([a-z]+)$"));
            static const QRegularExpression hold(QStringLiteral("^(?:holds|picks up|grabs|takes|has)\\s+(?:a|an|the|some)?\\s*(.+)$"));
            static const QRegularExpression drop(QStringLiteral("^(?:drops|puts down|puts away|lets go of)\\s+(?:a|an|the|their|his|her)?\\s*(.+)$"));
            if (const auto f = face.match(action); f.hasMatch() && !moodOf(f.captured(1)).isEmpty()) {
                b.kind = QStringLiteral("face");
                b.what = moodOf(f.captured(1));
            } else if (const auto d = drop.match(QString(action).replace(QLatin1String("puts the"), QLatin1String("puts down the"))); d.hasMatch()) {
                b.kind = QStringLiteral("drop");
                b.what = d.captured(1).trimmed();
                for (const char* end : {" down", " away"})
                    if (b.what.endsWith(QLatin1String(end)))
                        b.what.chop(qstrlen(end));
            } else if (const auto h = hold.match(action); h.hasMatch()) {
                b.kind = QStringLiteral("hold");
                b.what = h.captured(1).trimmed();
            } else {
                const Phrase* found = nullptr;
                for (const Phrase& p : phrases()) {
                    const QString w = QLatin1String(p.words);
                    if (action == w || action.startsWith(w + QLatin1Char(' '))) { // ("points at the screen", "nods twice")
                        found = &p;
                        break;
                    }
                }
                if (!found) {
                    problem(n, QStringLiteral("Line %1: \"%2\" isn't a move yet. Try: %3.").arg(n + 1).arg(action, actionWords().mid(0, 12).join(QStringLiteral(", "))));
                    continue;
                }
                b.kind = QLatin1String(found->kind);
                b.what = QLatin1String(found->what);
                b.amount *= found->amount;
                b.to = found->to;
            }
            beats.push_back(b);
            ++part;
        }
    }
    return beats;
}

QStringList cast(const std::vector<Beat>& beats)
{
    QStringList names;
    for (const Beat& b : beats)
        if (!b.who.isEmpty() && b.kind != QLatin1String("set") && b.kind != QLatin1String("camera") && !names.contains(b.who))
            names << b.who;
    return names;
}

void time(std::vector<Beat>& beats, const QJsonObject& overrides, const QHash<QString, QVector<QPair<double, double>>>& voices, double gap)
{
    double cursor = 0;
    QHash<QString, int> used; // each character's voice lines taken so far
    for (Beat& b : beats) {
        if (b.kind == QLatin1String("set") || b.kind == QLatin1String("cast")) {
            b.start = b.length = 0;
            continue;
        }
        const QJsonObject o = overrides.value(b.key()).toObject();
        if (o.contains("amount"))
            b.amount = o.value("amount").toDouble(b.amount);
        if (b.kind == QLatin1String("say")) {
            const QString id = characterId(b.who);
            const auto lines = voices.value(id);
            const int k = used.value(id);
            if (k < lines.size()) { // its voice decides
                used[id] = k + 1;
                b.voiced = true;
                b.start = lines[k].first;
                b.length = std::max(.1, lines[k].second - lines[k].first);
                cursor = std::max(cursor, b.start + b.length + gap);
                continue;
            }
            b.voiced = false;
            const auto words = b.text.split(QLatin1Char(' '), Qt::SkipEmptyParts).size();
            b.length = std::max(1.2, double(words) * .4);
        } else if (b.kind == QLatin1String("move")) {
            b.length = (b.what == QLatin1String("wave") ? 1.6 : motion::naturalLength(b.what)) * b.speed;
        } else if (b.kind == QLatin1String("camera")) {
            b.length = (b.what == QLatin1String("cut") || b.what == QLatin1String("follow") ? .1 : 1.2) * b.speed; // (it moves while the next beat plays)
        } else {
            b.length = .5; // (a face or a prop changes at once: shown half a second long)
        }
        b.start = o.contains("start") ? std::max(0., o.value("start").toDouble()) : cursor;
        if (o.contains("length"))
            b.length = std::max(.1, o.value("length").toDouble());
        if (b.kind == QLatin1String("say") || b.kind == QLatin1String("move"))
            cursor = b.start + b.length + gap;
    }
}

double end(const std::vector<Beat>& beats)
{
    double last = 0;
    for (const Beat& b : beats)
        last = std::max(last, b.start + b.length);
    return last;
}

Built build(const QJsonObject& base, const std::vector<Beat>& beats, const Library& library, std::vector<Problem>* problems)
{
    auto problem = [&](int line, const QString& message) {
        if (problems)
            problems->push_back({line, message});
    };
    QJsonObject s = base;
    s["version"] = 2;
    if (!s.value("layers").isArray())
        s["layers"] = QJsonArray{};
    QString error;
    // The set (the last SET line).
    for (const Beat& b : beats)
        if (b.kind == QLatin1String("set")) {
            const QJsonObject* set = findIn(library.sets, b.what);
            if (!set) {
                QStringList names;
                for (const auto& x : library.sets)
                    names << x.value("name").toString();
                problem(b.line, QStringLiteral("Line %1: there's no set called \"%2\". Sets: %3.").arg(b.line + 1).arg(b.what, names.join(QStringLiteral(", "))));
                continue;
            }
            if (const QJsonObject with = motion::withSet(s, *set, &error); !with.isEmpty())
                s = with;
        }
    // The cast: those the base doesn't have come from the library (CAST picks one, a name like a library character's
    // takes it, the others take the next one not used yet), spread out along the floor.
    QHash<QString, QString> castAs;
    for (const Beat& b : beats)
        if (b.kind == QLatin1String("cast"))
            castAs[b.who] = b.what;
    const QStringList names = cast(beats);
    QSet<const QJsonObject*> taken;
    for (int i = 0; i < names.size(); ++i) {
        const QString id = characterId(names[i]);
        if (id.isEmpty() || !layerById(s, id).isEmpty())
            continue;
        const QJsonObject* who = nullptr;
        if (castAs.contains(names[i])) {
            who = findIn(library.characters, castAs[names[i]]);
            if (!who)
                problem(0, QStringLiteral("There's no character like \"%1\" for %2.").arg(castAs[names[i]], names[i]));
        }
        if (!who)
            for (const auto& c : library.characters)
                if (matches(c.value("name").toString(), names[i]) && !taken.contains(&c)) {
                    who = &c;
                    break;
                }
        // (the next one not used yet: one with arms first, since most scripts have someone point, wave or shrug)
        for (const bool needArms : {true, false})
            for (const auto& c : library.characters)
                if (!who && !taken.contains(&c) &&
                    (!needArms || QJsonDocument(c).toJson(QJsonDocument::Compact).contains("armR_pose")))
                    who = &c;
        if (!who && !library.characters.empty())
            who = &library.characters[size_t(i) % library.characters.size()];
        if (!who) {
            problem(0, QStringLiteral("The character library is missing, so %1 can't be in the scene.").arg(names[i]));
            continue;
        }
        taken.insert(who);
        const double w = who->value("width").toDouble(.15);
        const double x = .1 + .8 * (i + .5) / names.size() - w / 2;
        if (const QJsonObject with = motion::withCharacter(s, *who, names[i], x, .92, &error); !with.isEmpty())
            s = with;
        else
            problem(0, QStringLiteral("%1: %2").arg(names[i], error));
    }
    Built out;
    out.staged = s;
    // The beats, in time order.
    std::vector<const Beat*> order;
    for (const Beat& b : beats)
        order.push_back(&b);
    std::stable_sort(order.begin(), order.end(), [](const Beat* a, const Beat* b) { return a->start < b->start; });
    const QJsonObject audio = s.value("audio").toObject();
    int bubbles = 0;
    for (const Beat* bp : order) {
        const Beat& b = *bp;
        if (b.kind == QLatin1String("set") || b.kind == QLatin1String("cast"))
            continue;
        if (b.kind == QLatin1String("camera")) {
            if (b.what == QLatin1String("follow")) { // (for the whole scene: the speaker camera)
                QJsonObject camera = s.value("camera").toObject();
                camera["speaker"] = QJsonObject{{"zoom", 1.7}};
                s["camera"] = camera;
                continue;
            }
            // Where to look: the picture's middle (wide), someone's head and shoulders, or between two people.
            double x = .5, y = .5, zoom = 1;
            QStringList who = b.text.split(QLatin1Char('|'), Qt::SkipEmptyParts);
            bool found = b.what == QLatin1String("wide");
            if (!who.isEmpty()) {
                double sx = 0, sy = 0, lo = 1e9, hi = -1e9;
                int n = 0;
                for (const QString& w : who)
                    if (const QJsonObject g = layerById(s, characterId(w)); !g.isEmpty()) {
                        const double gx = motion::evaluate(g.value("x"), b.start, s).toDouble(.4), gy = motion::evaluate(g.value("y"), b.start, s).toDouble(.4);
                        const double gw = g.value("width").toDouble(.15), gh = g.value("height").toDouble(.5);
                        sx += gx + gw / 2;
                        sy += gy + gh * .3;
                        lo = std::min(lo, gx);
                        hi = std::max(hi, gx + gw);
                        ++n;
                    }
                if (n == 0) {
                    problem(b.line, QStringLiteral("Line %1: %2 isn't in the scene.").arg(b.line + 1).arg(who.join(QStringLiteral(" and "))));
                    continue;
                }
                found = true;
                x = sx / n;
                y = sy / n;
                zoom = n > 1 ? std::clamp(.8 / std::max(.1, hi - lo), 1.1, 2.5) : 2.2 * std::clamp(b.amount, .5, 2.);
            }
            if (!found)
                continue;
            // From where it is at that moment to there, over the beat (a cut: at once).
            const QJsonObject camera = s.value("camera").toObject();
            const bool cut = b.what == QLatin1String("cut");
            QJsonObject next = s;
            for (const auto& [property, to, fallback] : {std::tuple{"x", x, .5}, std::tuple{"y", y, .5}, std::tuple{"zoom", zoom, 1.}}) {
                const double from = motion::evaluate(camera.value(QLatin1String(property)), b.start, s).toDouble(fallback);
                if (!next.isEmpty())
                    next = motion::withKeyframe(next, QStringLiteral("$camera"), QLatin1String(property), b.start, cut ? to : from,
                                                cut ? QStringLiteral("hold") : QStringLiteral("ease_in_out"), &error);
                if (!next.isEmpty() && !cut)
                    next = motion::withKeyframe(next, QStringLiteral("$camera"), QLatin1String(property), b.start + b.length, to, QStringLiteral("hold"), &error);
            }
            if (next.isEmpty())
                problem(b.line, QStringLiteral("Line %1: %2").arg(b.line + 1).arg(error));
            else
                s = next;
            continue;
        }
        const QString id = characterId(b.who);
        const QJsonObject group = layerById(s, id);
        if (group.isEmpty()) {
            problem(b.line, QStringLiteral("Line %1: %2 isn't in the scene.").arg(b.line + 1).arg(b.who));
            continue;
        }
        QJsonObject next;
        if (b.kind == QLatin1String("drop")) {
            // The prop in their hand (id: theirs, then the prop's name) is gone from then on.
            const QString prefix = id + QLatin1Char('_') + characterId(b.what);
            QString prop;
            for (const auto& v : s.value("layers").toArray()) {
                const QJsonObject o = v.toObject();
                const QString lid = o.value("id").toString();
                if ((lid == prefix || lid.startsWith(prefix + QLatin1Char('_'))) && o.value("parent").toString().startsWith(id + QStringLiteral("_arm")))
                    prop = lid;
            }
            if (prop.isEmpty()) {
                problem(b.line, QStringLiteral("Line %1: %2 isn't holding a %3.").arg(b.line + 1).arg(b.who, b.what));
                continue;
            }
            next = motion::withKeyframe(s, prop, QStringLiteral("opacity"), b.start, 0, QStringLiteral("hold"), &error);
            if (next.isEmpty())
                problem(b.line, QStringLiteral("Line %1: %2").arg(b.line + 1).arg(error));
            else
                s = next;
            continue;
        }
        if (b.kind == QLatin1String("move")) {
            const QString arm = id + QStringLiteral("_armR_pose"), eyes = id + QStringLiteral("_eyes");
            if (b.what == QLatin1String("wave") && !layerById(s, arm).isEmpty()) {
                // The right arm up, a few waves, and down again.
                next = s;
                const double t = b.start, d = std::max(.6, b.length), up = -140 * b.amount;
                QVector<std::tuple<double, double, const char*>> keys{{0, 0, "ease_out"}, {.2, up, "ease_in_out"}};
                for (double at = .2 + .25; at < d - .3; at += .25)
                    keys.append({at, up + (keys.size() % 2 ? 22 : -22) * b.amount, "ease_in_out"});
                keys.append({d - .2, up, "ease_in_out"});
                keys.append({d, 0, "linear"});
                for (const auto& [at, v, easing] : keys)
                    if (!next.isEmpty())
                        next = motion::withKeyframe(next, arm, QStringLiteral("rotation"), t + at, v, QString::fromLatin1(easing), &error);
            } else if (b.what == QLatin1String("blink") && !layerById(s, eyes).isEmpty()) {
                next = motion::withMove(s, eyes, b.what, b.start, b.length, b.amount, b.to, &error);
            } else {
                next = motion::withMove(s, id, b.what, b.start, b.length, b.amount, b.to, &error);
            }
        } else if (b.kind == QLatin1String("face")) {
            next = motion::withExpression(s, id, b.what, b.start, &error);
        } else if (b.kind == QLatin1String("hold")) {
            const QJsonObject* prop = findIn(library.props, b.what);
            if (!prop) {
                QStringList known;
                for (const auto& x : library.props)
                    known << x.value("name").toString().toLower();
                problem(b.line, QStringLiteral("Line %1: there's no %2 to hold. Props: %3.").arg(b.line + 1).arg(b.what, known.join(QStringLiteral(", "))));
                continue;
            }
            next = motion::withProp(s, *prop, id, QStringLiteral("R"), &error);
            if (!next.isEmpty() && b.start > 0) { // (in their hand from that beat on: hidden until then)
                QSet<QString> before, added;
                for (const auto& v : s.value("layers").toArray())
                    before.insert(v.toObject().value("id").toString());
                for (const auto& v : next.value("layers").toArray())
                    if (const QString lid = v.toObject().value("id").toString(); !before.contains(lid))
                        added.insert(lid);
                for (const auto& v : next.value("layers").toArray()) {
                    const QJsonObject o = v.toObject();
                    if (added.contains(o.value("id").toString()) && !added.contains(o.value("parent").toString())) {
                        next = motion::withKeyframe(next, o.value("id").toString(), QStringLiteral("opacity"), 0, 0, QStringLiteral("hold"), &error);
                        if (!next.isEmpty())
                            next = motion::withKeyframe(next, o.value("id").toString(), QStringLiteral("opacity"), b.start, 1, QStringLiteral("hold"), &error);
                        break;
                    }
                }
            }
        } else if (b.kind == QLatin1String("say")) {
            if (b.voiced || audio.contains(id))
                continue; // (the voice moves the mouth)
            // A speech bubble over their head while the line lasts.
            const double gx = motion::evaluate(group.value("x"), b.start, s).toDouble(.4);
            const double gy = motion::evaluate(group.value("y"), b.start, s).toDouble(.4);
            const double gw = group.value("width").toDouble(.15);
            const double bw = std::clamp(.06 + .011 * b.text.size(), .12, .46);
            const double bx = std::clamp(gx + gw / 2 - bw / 2, .01, .99 - bw), by = std::max(.02, gy - .1);
            const QJsonArray shown = b.start > 0 ? QJsonArray{QJsonArray{0, 0, "hold"}, QJsonArray{b.start, 1, "hold"},
                                                              QJsonArray{b.start + b.length, 0, "hold"}}
                                                 : QJsonArray{QJsonArray{0, 1, "hold"}, QJsonArray{b.length, 0, "hold"}};
            const QString bid = QStringLiteral("say_%1").arg(++bubbles);
            QJsonArray layers = s.value("layers").toArray();
            layers.append(QJsonObject{{"type", "rect"}, {"id", bid}, {"name", QStringLiteral("%1's speech bubble").arg(b.who)}, {"x", bx},
                                      {"y", by}, {"width", bw}, {"height", .075}, {"radius", .02}, {"fill", "#f4ffffff"},
                                      {"stroke", "#ff222222"}, {"stroke_width", .002}, {"opacity", QJsonObject{{"keyframes", shown}}}});
            layers.append(QJsonObject{{"type", "text"}, {"id", bid + QStringLiteral("_t")}, {"name", QStringLiteral("%1's words").arg(b.who)},
                                      {"x", bx + .01}, {"y", by + .016}, {"width", bw - .02}, {"height", .05}, {"text", b.text},
                                      {"fill", "#ff111111"}, {"font_size", .026}, {"align", "center"},
                                      {"opacity", QJsonObject{{"keyframes", shown}}}});
            s["layers"] = layers;
            continue;
        }
        if (next.isEmpty())
            problem(b.line, QStringLiteral("Line %1: %2").arg(b.line + 1).arg(error));
        else
            s = next;
    }
    out.scene = s;
    return out;
}

QJsonObject rebase(const QJsonObject& edited, const QJsonObject& built, const QJsonObject& staged)
{
    auto byId = [](const QJsonObject& scene) {
        QHash<QString, QJsonObject> map;
        for (const auto& v : scene.value("layers").toArray())
            map.insert(v.toObject().value("id").toString(), v.toObject());
        return map;
    };
    const auto made = byId(built), before = byId(staged);
    // What the beats made goes back to how it was before them, unless it was edited since.
    auto undo = [](QJsonObject now, const QJsonObject& made, const QJsonObject& before) {
        QStringList keys = now.keys() + made.keys();
        keys.removeDuplicates();
        for (const QString& k : keys)
            if (now.value(k) == made.value(k) && made.value(k) != before.value(k)) {
                if (before.contains(k))
                    now[k] = before.value(k);
                else
                    now.remove(k);
            }
        return now;
    };
    QJsonArray layers;
    for (const auto& v : edited.value("layers").toArray()) {
        const QJsonObject layer = v.toObject();
        const QString id = layer.value("id").toString();
        if (made.contains(id) && !before.contains(id)) {
            if (layer != made.value(id))
                layers.append(layer); // (one the beats made, a bubble or a prop, edited by hand: it stays)
            continue;
        }
        layers.append(made.contains(id) ? undo(layer, made.value(id), before.value(id)) : layer);
    }
    QJsonObject out = edited;
    out["layers"] = layers;
    out["variables"] = undo(edited.value("variables").toObject(), built.value("variables").toObject(), staged.value("variables").toObject());
    if (edited.contains("camera") || built.contains("camera")) // (the camera's moves, as the variables)
        out["camera"] = undo(edited.value("camera").toObject(), built.value("camera").toObject(), staged.value("camera").toObject());
    if (out.value("variables").toObject().isEmpty() && !edited.contains("variables"))
        out.remove("variables");
    return out;
}

QStringList actionWords()
{
    return {QStringLiteral("walks in"),  QStringLiteral("walks out"), QStringLiteral("walks to the left"), QStringLiteral("walks to the right"),
            QStringLiteral("waves"),     QStringLiteral("points"),    QStringLiteral("shrugs"),            QStringLiteral("cheers"),
            QStringLiteral("jumps"),     QStringLiteral("hops"),      QStringLiteral("nods"),              QStringLiteral("shakes"),
            QStringLiteral("spins"),     QStringLiteral("sits down"), QStringLiteral("stands up"),         QStringLiteral("falls over"),
            QStringLiteral("gets up"),   QStringLiteral("floats"),    QStringLiteral("blinks"),            QStringLiteral("pops up")};
}

QStringList cameraWords()
{
    return {QStringLiteral("wide"), QStringLiteral("close on"), QStringLiteral("cut to"), QStringLiteral("follows whoever talks")};
}

QStringList moodWords()
{
    return {QStringLiteral("neutral"), QStringLiteral("angry"), QStringLiteral("sad"), QStringLiteral("surprised"), QStringLiteral("smug")};
}

QString actionLine(const QString& who, const QString& phrase)
{
    return QStringLiteral("%1 %2.").arg(who.toUpper(), phrase);
}

} // namespace scene_script
