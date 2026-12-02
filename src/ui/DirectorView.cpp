#include "ui/DirectorView.h"

#include "core/Graphics.h"
#include "core/MotionGraphics.h"
#include "core/Project.h"
#include "ui/Theme.h"

#include <QComboBox>
#include <QDoubleSpinBox>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QJsonArray>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMessageBox>
#include <QMouseEvent>
#include <QPainter>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QRegularExpression>
#include <QSet>
#include <QSlider>
#include <QSplitter>
#include <QSyntaxHighlighter>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>

using scene_script::Beat;

namespace {
DirectorView::VoiceMaker& voiceMaker()
{
    static DirectorView::VoiceMaker maker;
    return maker;
}
QString clock(double t)
{
    return QStringLiteral("%1:%2").arg(int(t) / 60).arg(t - 60 * (int(t) / 60), 4, 'f', 1, QLatin1Char('0'));
}
} // namespace

// Names, SET and CAST, moods in brackets, and lines the script didn't understand.
class ScriptHighlighter : public QSyntaxHighlighter {
public:
    using QSyntaxHighlighter::QSyntaxHighlighter;
    QSet<int> problems;
    void highlightBlock(const QString& text) override
    {
        const theme::Colors& t = theme::c();
        static const QRegularExpression keyword(QStringLiteral("^\\s*(set|cast)\\s*:"), QRegularExpression::CaseInsensitiveOption);
        static const QRegularExpression name(QStringLiteral("^\\s*([A-Za-z][\\w'-]*)"));
        static const QRegularExpression mood(QStringLiteral("\\([^)]*\\)"));
        QTextCharFormat strong;
        strong.setFontWeight(QFont::Bold);
        if (const auto m = keyword.match(text); m.hasMatch()) {
            strong.setForeground(t.key);
            setFormat(0, int(m.capturedEnd()), strong);
        } else if (const auto n = name.match(text); n.hasMatch() && !text.trimmed().startsWith(QLatin1Char('#'))) {
            strong.setForeground(t.accent);
            setFormat(int(n.capturedStart(1)), int(n.capturedLength(1)), strong);
        }
        if (text.trimmed().startsWith(QLatin1Char('#'))) {
            QTextCharFormat note;
            note.setForeground(t.faint);
            setFormat(0, int(text.size()), note);
        }
        for (auto it = mood.globalMatch(text); it.hasNext();) {
            const auto m = it.next();
            QTextCharFormat f;
            f.setForeground(t.dim);
            f.setFontItalic(true);
            setFormat(int(m.capturedStart()), int(m.capturedLength()), f);
        }
        if (problems.contains(currentBlock().blockNumber())) {
            QTextCharFormat f;
            f.setUnderlineStyle(QTextCharFormat::WaveUnderline);
            f.setUnderlineColor(t.bad);
            setFormat(0, int(text.size()), f);
        }
    }
};

// The scene as it plays; clicking a character (or the empty stage) asks what to do.
class Stage : public QWidget {
public:
    QJsonObject scene;
    double time = 0;
    QSize frame{1920, 1080};
    QStringList cast; // character ids, to click on
    std::function<void(const QString& id, QPoint global)> clicked;
    Stage()
    {
        setMinimumSize(320, 180);
        setObjectName(QStringLiteral("directorStage"));
        setCursor(Qt::PointingHandCursor);
        setToolTip(tr("Click a character to tell them what to do; click the stage for the set or another character"));
    }
    QRect picture() const
    {
        const QSize s = frame.scaled(size(), Qt::KeepAspectRatio);
        return QRect(QPoint((width() - s.width()) / 2, (height() - s.height()) / 2), s);
    }
    void paintEvent(QPaintEvent*) override
    {
        QPainter p(this);
        p.fillRect(rect(), theme::c().deep);
        const QRect r = picture();
        p.fillRect(r, Qt::black);
        const qreal dpr = devicePixelRatioF();
        QImage img((QSizeF(r.size()) * dpr).toSize(), QImage::Format_ARGB32_Premultiplied);
        img.fill(Qt::transparent);
        graphics::drawScene(img, scene, time);
        p.drawImage(r, img);
    }
    void mousePressEvent(QMouseEvent* e) override
    {
        const QRect r = picture();
        const auto bounds = motion::allBounds(scene, time, r.size());
        const QPointF at = e->position() - r.topLeft();
        QString hit;
        for (const QString& id : cast)
            if (bounds.value(id).contains(at))
                hit = id; // (the last one listed is in front)
        if (clicked)
            clicked(hit, e->globalPosition().toPoint());
    }
};

// One row a character, a block a beat: drag a block to move it (the ones after it follow), its right edge to make it
// longer or shorter; lines timed by a voice stay where the voice is.
class BeatBoard : public QWidget {
public:
    const std::vector<Beat>* beats = nullptr;
    QStringList rows;
    double span = 10, time = 0, duration = 10;
    int selected = -1;
    std::function<void(double)> seek;
    std::function<void(int)> select;
    std::function<void(int, double, double, bool)> moved; // beat, start, length, done
    static constexpr int kLabel = 80, kRuler = 18, kRow = 28;
    BeatBoard()
    {
        setObjectName(QStringLiteral("directorBoard"));
        setMouseTracking(true);
    }
    QSize sizeHint() const override { return {600, kRuler + std::max<int>(2, int(rows.size())) * kRow + 8}; }
    double x(double t) const { return kLabel + t / span * std::max(1, width() - kLabel - 8); }
    double seconds(double px) const { return std::max(0., (px - kLabel) / std::max(1, width() - kLabel - 8) * span); }
    QRectF block(int i) const
    {
        const Beat& b = (*beats)[size_t(i)];
        const int row = int(rows.indexOf(b.who));
        if (row < 0 || b.kind == QLatin1String("set") || b.kind == QLatin1String("cast"))
            return {};
        const bool small = b.kind == QLatin1String("face") || b.kind == QLatin1String("hold") || b.kind == QLatin1String("drop");
        const double top = kRuler + row * kRow + (small ? kRow / 2 + 1 : 2);
        return QRectF(x(b.start), top, std::max(8., x(b.start + b.length) - x(b.start)), small ? kRow / 2 - 4 : kRow / 2 - 2);
    }
    void paintEvent(QPaintEvent*) override
    {
        const theme::Colors& t = theme::c();
        QPainter p(this);
        p.fillRect(rect(), t.base);
        p.setPen(t.faint);
        QFont small = font();
        small.setPointSizeF(font().pointSizeF() * .85);
        p.setFont(small);
        for (int s = 0; s <= int(span); s += span > 30 ? 5 : span > 12 ? 2 : 1) {
            p.drawLine(QPointF(x(s), kRuler - 4), QPointF(x(s), height()));
            p.drawText(QRectF(x(s) + 2, 0, 40, kRuler - 2), Qt::AlignLeft | Qt::AlignVCenter, QStringLiteral("%1s").arg(s));
        }
        if (duration < span) { // past the end of the event
            p.fillRect(QRectF(x(duration), kRuler, width() - x(duration), height() - kRuler), QColor(t.bad.red(), t.bad.green(), t.bad.blue(), 30));
        }
        p.setFont(font());
        for (int r = 0; r < rows.size(); ++r) {
            const QRectF lane(0, kRuler + r * kRow, width(), kRow);
            if (r % 2)
                p.fillRect(lane, t.panel);
            p.setPen(t.text);
            p.drawText(QRectF(6, lane.top(), kLabel - 10, kRow), Qt::AlignVCenter | Qt::AlignLeft, rows[r]);
        }
        if (!beats)
            return;
        for (int i = 0; i < int(beats->size()); ++i) {
            const QRectF r = block(i);
            if (r.isEmpty())
                continue;
            const Beat& b = (*beats)[size_t(i)];
            const QColor c = b.kind == QLatin1String("say") ? t.raised : b.kind == QLatin1String("face") ? t.warn
                           : b.kind == QLatin1String("hold") || b.kind == QLatin1String("drop") ? t.good
                           : b.kind == QLatin1String("camera")                                   ? t.info
                                                                                                 : t.accent;
            QColor fill = c;
            if (b.kind != QLatin1String("say"))
                fill.setAlpha(110);
            p.setPen(i == selected ? QPen(t.bright, 2) : QPen(c.darker(130), 1));
            p.setBrush(fill);
            p.drawRoundedRect(r, 3, 3);
            if (b.voiced) { // (timed by the voice: hatched)
                p.setBrush(QBrush(t.dim, Qt::BDiagPattern));
                p.setPen(Qt::NoPen);
                p.drawRoundedRect(r, 3, 3);
            }
            const QString label = b.kind == QLatin1String("say") ? QStringLiteral("“%1”").arg(b.text)
                                : b.kind == QLatin1String("hold") ? tr("holds %1").arg(b.what)
                                : b.kind == QLatin1String("drop") ? tr("drops %1").arg(b.what)
                                : b.kind == QLatin1String("camera")
                                    ? (b.text.isEmpty() ? b.what : b.what + QLatin1Char(' ') + QString(b.text).replace(QLatin1Char('|'), QStringLiteral(" & ")))
                                    : b.what;
            p.setPen(b.kind == QLatin1String("say") ? t.text : t.bright);
            p.drawText(r.adjusted(4, 0, -2, 0), Qt::AlignVCenter | Qt::AlignLeft, p.fontMetrics().elidedText(label, Qt::ElideRight, int(r.width()) - 6));
        }
        p.setPen(QPen(t.playhead, 2));
        p.drawLine(QPointF(x(time), 0), QPointF(x(time), height()));
    }
    int m_drag = -1;
    bool m_edge = false;
    double m_grab = 0, m_start = 0, m_length = 0;
    int hit(QPointF at) const
    {
        if (!beats)
            return -1;
        for (int i = int(beats->size()) - 1; i >= 0; --i)
            if (block(i).adjusted(-2, 0, 3, 0).contains(at))
                return i;
        return -1;
    }
    void mousePressEvent(QMouseEvent* e) override
    {
        const int i = hit(e->position());
        if (i < 0) {
            if (seek && e->position().x() >= kLabel)
                seek(seconds(e->position().x()));
            return;
        }
        if (select)
            select(i);
        const Beat& b = (*beats)[size_t(i)];
        if (b.voiced)
            return;
        m_drag = i;
        m_edge = e->position().x() > block(i).right() - 6;
        m_grab = seconds(e->position().x());
        m_start = b.start;
        m_length = b.length;
    }
    void mouseMoveEvent(QMouseEvent* e) override
    {
        if (m_drag < 0) {
            const int i = hit(e->position());
            const bool edge = i >= 0 && !(*beats)[size_t(i)].voiced && e->position().x() > block(i).right() - 6;
            setCursor(edge ? Qt::SizeHorCursor : i >= 0 && !(*beats)[size_t(i)].voiced ? Qt::OpenHandCursor : Qt::ArrowCursor);
            if (i >= 0 && (*beats)[size_t(i)].voiced)
                setToolTip(tr("Timed by %1's voice: move the line on the timeline").arg((*beats)[size_t(i)].who));
            else
                setToolTip(i >= 0 ? tr("Drag to move it (the beats after it follow); drag its right edge to make it longer") : QString());
            return;
        }
        const double d = seconds(e->position().x()) - m_grab;
        if (moved)
            m_edge ? moved(m_drag, m_start, std::max(.1, m_length + d), false) : moved(m_drag, std::max(0., m_start + d), m_length, false);
    }
    void mouseReleaseEvent(QMouseEvent*) override
    {
        if (m_drag >= 0 && moved) {
            const Beat& b = (*beats)[size_t(m_drag)];
            moved(m_drag, b.start, b.length, true);
        }
        m_drag = -1;
    }
};

void DirectorView::setVoiceMaker(VoiceMaker maker)
{
    voiceMaker() = std::move(maker);
}

DirectorView::DirectorView(Project* project, double duration, double eventStart, QSize frame, QWidget* parent)
    : QWidget(parent), m_project(project), m_duration(duration), m_eventStart(eventStart)
{
    setObjectName(QStringLiteral("directorView"));
    for (const auto& c : graphics::characterLibrary())
        m_library.characters.push_back(c.character);
    for (const auto& c : graphics::setLibrary())
        m_library.sets.push_back(c.character);
    for (const auto& c : graphics::propLibrary())
        m_library.props.push_back(c.character);

    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 0);
    auto* split = new QSplitter(Qt::Vertical);
    root->addWidget(split, 1);
    auto* top = new QWidget;
    auto* row = new QHBoxLayout(top);
    row->setContentsMargins(0, 0, 0, 0);
    split->addWidget(top);

    // The script, what it didn't understand, and the voices.
    auto* left = new QVBoxLayout;
    row->addLayout(left, 2);
    
    auto* intro = new QLabel(tr("Write the scene: <b>SET:</b> a place, then a line a beat. <b>GUS walks in.</b> "
                                "<b>GUS (excited): We have liftoff!</b> <b>MARA looks surprised.</b> Click a character on the stage "
                                "for what they can do."));
    intro->setWordWrap(true);
    left->addWidget(intro);
    m_script = new QPlainTextEdit;
    m_script->setObjectName(QStringLiteral("directorScript"));
    m_script->setPlaceholderText(tr("SET: Mission control\nGUS walks in from the left.\nGUS (excited): We have liftoff!\nMARA looks surprised.\n"
                                    "MARA: Already? It's not even lunch.\nGUS points, then shrugs."));
    QFont mono = m_script->font();
    mono.setFamilies({QStringLiteral("Cascadia Code"), QStringLiteral("Consolas"), QStringLiteral("DejaVu Sans Mono")});
    m_script->setFont(mono);
    m_highlighter = new ScriptHighlighter(m_script->document());
    left->addWidget(m_script, 1);
    m_problems = new QLabel;
    m_problems->setObjectName(QStringLiteral("directorProblems"));
    m_problems->setWordWrap(true);
    theme::style(m_problems, QStringLiteral("color: @bad;"));
    left->addWidget(m_problems);
    auto* tools = new QHBoxLayout;
    left->addLayout(tools);
    auto* words = new QToolButton;
    words->setText(tr("Words it knows"));
    words->setPopupMode(QToolButton::InstantPopup);
    auto* wordMenu = new QMenu(words);
    connect(wordMenu, &QMenu::aboutToShow, this, [this, wordMenu] {
        wordMenu->clear();
        const QStringList people = scene_script::cast(m_beats);
        const QString who = people.isEmpty() ? QStringLiteral("Gus") : people.front();
        QMenu* acts = wordMenu->addMenu(tr("Moves"));
        for (const QString& w : scene_script::actionWords())
            acts->addAction(w, this, [this, who, w] { insertLine(scene_script::actionLine(who, w)); });
        QMenu* faces = wordMenu->addMenu(tr("Faces"));
        for (const QString& m : scene_script::moodWords())
            faces->addAction(tr("looks %1").arg(m), this, [this, who, m] { insertLine(scene_script::actionLine(who, QStringLiteral("looks ") + m)); });
        wordMenu->addAction(tr("A line of dialogue"), this, [this, who] { insertLine(who.toUpper() + QStringLiteral(": Hello there.")); });
        wordMenu->addAction(tr("A mood on a line"), this, [this, who] { insertLine(who.toUpper() + QStringLiteral(" (angry): Who took my lunch?")); });
        QMenu* camera = wordMenu->addMenu(tr("Camera"));
        camera->addAction(tr("wide"), this, [this] { insertLine(QStringLiteral("CAMERA: wide")); });
        camera->addAction(tr("close on %1").arg(who), this, [this, who] { insertLine(QStringLiteral("CAMERA: close on %1").arg(who)); });
        camera->addAction(tr("cut to %1").arg(who), this, [this, who] { insertLine(QStringLiteral("CAMERA: cut to %1").arg(who)); });
        camera->addAction(tr("follows whoever talks"), this, [this] { insertLine(QStringLiteral("CAMERA: follows whoever talks")); });
        wordMenu->addAction(tr("Put a prop down"), this, [this, who] { insertLine(scene_script::actionLine(who, QStringLiteral("drops the mug"))); });
        wordMenu->addSeparator();
        auto* tip = wordMenu->addAction(tr("Join moves: \"walks in and waves\". Slower or bigger: \"slowly\", \"a lot\", \"a little\"."));
        tip->setEnabled(false);
    });
    words->setMenu(wordMenu);
    tools->addWidget(words);
    tools->addStretch(1);
    m_useVoices = new QPushButton(tr("Use voice tracks"));
    m_useVoices->setObjectName(QStringLiteral("directorUseVoices"));
    m_useVoices->setToolTip(tr("Lip sync from the audio tracks named after the characters (Gus's track for Gus), timed by their lines"));
    connect(m_useVoices, &QPushButton::clicked, this, [this] { useVoiceTracks(false); });
    tools->addWidget(m_useVoices);
    m_voices = new QPushButton(tr("Make voices..."));
    m_voices->setObjectName(QStringLiteral("directorMakeVoices"));
    m_voices->setToolTip(tr("Generate the lines with the voice engine (Generate Dialogue), each character on their own track, and lip sync them"));
    connect(m_voices, &QPushButton::clicked, this, [this] { makeVoices(); });
    tools->addWidget(m_voices);

    // The stage and its transport.
    auto* right = new QVBoxLayout;
    row->addLayout(right, 5);
    m_stage = new Stage;
    m_stage->frame = frame.isValid() ? frame : QSize(1920, 1080);
    m_stage->clicked = [this](const QString& id, QPoint global) { stageMenu(id, global); };
    right->addWidget(m_stage, 1);
    auto* transport = new QHBoxLayout;
    right->addLayout(transport);
    m_playButton = new QPushButton(tr("Play"));
    m_playButton->setObjectName(QStringLiteral("directorPlay"));
    m_playButton->setCheckable(true);
    transport->addWidget(m_playButton);
    m_scrub = new QSlider(Qt::Horizontal);
    m_scrub->setRange(0, int(m_duration * 100));
    transport->addWidget(m_scrub, 1);
    m_clock = new QLabel;
    transport->addWidget(m_clock);
    m_play = new QTimer(this);
    m_play->setInterval(40);
    connect(m_play, &QTimer::timeout, this, [this] { seek(m_time + .04 > m_duration ? 0 : m_time + .04); });
    connect(m_playButton, &QPushButton::toggled, this, [this](bool on) {
        on ? m_play->start() : m_play->stop();
        m_playButton->setText(on ? tr("Pause") : tr("Play"));
    });
    connect(m_scrub, &QSlider::valueChanged, this, [this](int v) {
        if (!m_loading)
            seek(v / 100.);
    });

    // The beats, and the one picked.
    auto* bottom = new QWidget;
    auto* below = new QVBoxLayout(bottom);
    below->setContentsMargins(0, 0, 0, 0);
    split->addWidget(bottom);
    m_board = new BeatBoard;
    m_board->beats = &m_beats;
    m_board->duration = m_duration;
    m_board->seek = [this](double t) { seek(t); };
    m_board->select = [this](int i) { select(i); };
    m_board->moved = [this](int i, double start, double length, bool done) {
        if (i < 0 || i >= int(m_beats.size()))
            return;
        Beat& b = m_beats[size_t(i)];
        QJsonObject o = m_timing.value(contentKey(b)).toObject();
        o["start"] = std::round(start * 100) / 100;
        o["length"] = std::round(length * 100) / 100;
        m_timing[contentKey(b)] = o;
        b.start = start;
        b.length = length;
        if (done)
            rebuild();
        else
            m_board->update();
    };
    below->addWidget(m_board, 1);
    m_settings = new QWidget;
    auto* settings = new QHBoxLayout(m_settings);
    settings->setContentsMargins(0, 0, 0, 0);
    m_beatName = new QLabel;
    settings->addWidget(m_beatName);
    m_words = new QLineEdit;
    m_words->setObjectName(QStringLiteral("directorWords"));
    settings->addWidget(m_words, 2);
    m_mood = new QComboBox;
    m_mood->addItems(scene_script::moodWords());
    settings->addWidget(m_mood);
    settings->addWidget(new QLabel(tr("Bigger")));
    m_amount = new QDoubleSpinBox;
    m_amount->setObjectName(QStringLiteral("directorAmount"));
    m_amount->setRange(-3, 3);
    m_amount->setSingleStep(.1);
    m_amount->setToolTip(tr("How big the move is (1: as it comes; negative: the other way)"));
    settings->addWidget(m_amount);
    settings->addWidget(new QLabel(tr("Length")));
    m_length = new QDoubleSpinBox;
    m_length->setObjectName(QStringLiteral("directorLength"));
    m_length->setRange(.1, 60);
    m_length->setSingleStep(.1);
    m_length->setSuffix(tr(" s"));
    settings->addWidget(m_length);
    auto* reset = new QPushButton(tr("Back in line"));
    reset->setToolTip(tr("Forget where it was dragged to: it follows the beat before it again"));
    settings->addWidget(reset);
    auto* remove = new QPushButton(tr("Delete line"));
    settings->addWidget(remove);
    settings->addStretch(1);
    below->addWidget(m_settings);
    m_settings->hide();
    split->setStretchFactor(0, 3);
    split->setStretchFactor(1, 1);

    auto changeTiming = [this](const char* key, double value) {
        if (m_loading || m_selected < 0)
            return;
        const QString k = contentKey(m_beats[size_t(m_selected)]);
        QJsonObject o = m_timing.value(k).toObject();
        o[QLatin1String(key)] = value;
        m_timing[k] = o;
        rebuild();
    };
    connect(m_amount, qOverload<double>(&QDoubleSpinBox::valueChanged), this, [changeTiming](double v) { changeTiming("amount", v); });
    connect(m_length, qOverload<double>(&QDoubleSpinBox::valueChanged), this, [changeTiming](double v) { changeTiming("length", v); });
    connect(reset, &QPushButton::clicked, this, [this] {
        if (m_selected < 0)
            return;
        m_timing.remove(contentKey(m_beats[size_t(m_selected)]));
        rebuild();
    });
    connect(remove, &QPushButton::clicked, this, [this] {
        if (m_selected < 0)
            return;
        QStringList lines = m_script->toPlainText().split(QLatin1Char('\n'));
        const int line = m_beats[size_t(m_selected)].line;
        if (line < lines.size())
            lines.removeAt(line);
        m_selected = -1;
        m_script->setPlainText(lines.join(QLatin1Char('\n')));
    });
    connect(m_words, &QLineEdit::editingFinished, this, [this] {
        if (m_loading || m_selected < 0 || m_beats[size_t(m_selected)].kind != QLatin1String("say"))
            return;
        const Beat& b = m_beats[size_t(m_selected)];
        const QString line = m_script->toPlainText().split(QLatin1Char('\n')).value(b.line);
        const qsizetype colon = line.indexOf(QLatin1Char(':'));
        if (colon > 0 && m_words->text().trimmed() != b.text)
            replaceLine(b.line, line.left(colon + 1) + QLatin1Char(' ') + m_words->text().trimmed());
    });
    connect(m_mood, &QComboBox::currentTextChanged, this, [this](const QString& mood) {
        if (m_loading || m_selected < 0 || m_beats[size_t(m_selected)].kind != QLatin1String("face"))
            return;
        const Beat& b = m_beats[size_t(m_selected)];
        const QString line = m_script->toPlainText().split(QLatin1Char('\n')).value(b.line);
        static const QRegularExpression bracket(QStringLiteral("\\([^)]*\\)"));
        if (line.contains(bracket) && line.contains(QLatin1Char(':')))
            replaceLine(b.line, QString(line).replace(bracket, QStringLiteral("(%1)").arg(mood)));
        else
            replaceLine(b.line, scene_script::actionLine(b.who, QStringLiteral("looks ") + mood));
    });

    m_debounce = new QTimer(this);
    m_debounce->setSingleShot(true);
    m_debounce->setInterval(350);
    connect(m_debounce, &QTimer::timeout, this, [this] { rebuild(); });
    connect(m_script, &QPlainTextEdit::textChanged, this, [this] {
        if (!m_loading)
            m_debounce->start();
    });
    m_voices->setVisible(m_eventStart >= 0);
    m_useVoices->setVisible(m_eventStart >= 0);
    seek(0);
}

bool DirectorView::directed() const
{
    return !m_script->toPlainText().trimmed().isEmpty();
}

QString DirectorView::contentKey(const Beat& b) const
{
    return m_script->toPlainText().split(QLatin1Char('\n')).value(b.line).trimmed() + QLatin1Char('|') + QString::number(b.part);
}

void DirectorView::setScene(const QJsonObject& scene)
{
    QJsonObject plain = scene;
    const QJsonObject d = plain.take(QStringLiteral("director")).toObject();
    m_loading = true;
    if (d.isEmpty()) {
        m_base = m_built = m_staged = plain;
        m_timing = {};
        m_script->setPlainText(QString());
    } else {
        m_base = d.value("base").toObject();
        if (plain.contains(QStringLiteral("audio"))) // (voice bindings follow their tracks: the scene has the latest)
            m_base["audio"] = plain.value("audio");
        m_timing = d.value("timing").toObject();
        m_script->setPlainText(d.value("script").toString());
    }
    m_loading = false;
    if (d.isEmpty()) {
        m_beats.clear();
        m_scene = plain;
        showBeats();
        return;
    }
    rebuild();
    // Changed somewhere else since it was built (the expert editor): those changes become what the script builds on.
    QJsonObject now = m_scene;
    now.remove(QStringLiteral("director"));
    if (now != plain) {
        m_base = scene_script::rebase(plain, m_built, m_staged);
        rebuild();
    }
}

void DirectorView::rebuild()
{
    std::vector<scene_script::Problem> problems;
    const QString text = m_script->toPlainText();
    m_beats = scene_script::parse(text, &problems);
    QJsonObject overrides;
    QJsonObject kept; // (only the timing of beats still in the script)
    for (const Beat& b : m_beats)
        if (const QString k = contentKey(b); m_timing.contains(k)) {
            overrides[b.key()] = m_timing.value(k);
            kept[k] = m_timing.value(k);
        }
    m_timing = kept;
    scene_script::time(m_beats, overrides, voiceLines());
    if (text.trimmed().isEmpty()) {
        m_built = m_staged = m_base;
        m_scene = m_base;
    } else {
        const auto built = scene_script::build(m_base, m_beats, m_library, &problems);
        m_built = built.scene;
        m_staged = built.staged;
        m_scene = m_built;
        m_scene["director"] = QJsonObject{{"script", text}, {"timing", m_timing}, {"base", m_base}};
    }
    QStringList messages;
    m_highlighter->problems.clear();
    for (const auto& p : problems) {
        messages << p.message;
        m_highlighter->problems.insert(p.line);
    }
    if (const double last = scene_script::end(m_beats); last > m_duration + .05)
        messages << tr("The beats run to %1 s, and the animation is %2 s long: make the event longer on the timeline.")
                        .arg(last, 0, 'f', 1)
                        .arg(m_duration, 0, 'f', 1);
    messages.removeDuplicates();
    m_problems->setText(messages.mid(0, 4).join(QLatin1Char('\n')));
    m_problems->setVisible(!messages.isEmpty());
    {
        const QSignalBlocker block(m_script);
        m_highlighter->rehighlight();
    }
    if (m_selected >= int(m_beats.size()))
        m_selected = -1;
    showBeats();
    emit sceneChanged();
}

void DirectorView::showBeats()
{
    m_stage->scene = m_scene;
    m_stage->cast.clear();
    for (const QString& who : castInScene())
        m_stage->cast << scene_script::characterId(who);
    m_stage->time = m_time;
    m_stage->update();
    QStringList rows = scene_script::cast(m_beats);
    for (const QString& who : castInScene())
        if (!rows.contains(who))
            rows << who;
    for (const Beat& b : m_beats)
        if (b.kind == QLatin1String("camera") && !rows.contains(b.who))
            rows << b.who; // ("Camera": its own row)
    m_board->rows = rows;
    m_board->span = std::max(m_duration, scene_script::end(m_beats) + .5);
    m_board->time = m_time;
    m_board->selected = m_selected;
    m_board->setMinimumHeight(m_board->sizeHint().height());
    m_board->update();
    select(m_selected);
}

QStringList DirectorView::castInScene() const
{
    // The characters in the scene: groups with a face (a library character's mood variable), or named in the script.
    QStringList names = scene_script::cast(m_beats);
    const QJsonObject vars = m_scene.value("variables").toObject();
    for (const auto& v : m_scene.value("layers").toArray()) {
        const QJsonObject o = v.toObject();
        const QString id = o.value("id").toString();
        if (o.value("type") == QLatin1String("group") && vars.contains(id + QStringLiteral("_mood"))) {
            const QString name = o.value("name").toString(id);
            bool known = false;
            for (const QString& n : names)
                known = known || scene_script::characterId(n) == id;
            if (!known)
                names << name;
        }
    }
    return names;
}

void DirectorView::select(int beat)
{
    m_selected = beat >= 0 && beat < int(m_beats.size()) ? beat : -1;
    m_board->selected = m_selected;
    m_board->update();
    m_settings->setVisible(m_selected >= 0);
    if (m_selected < 0)
        return;
    const Beat& b = m_beats[size_t(m_selected)];
    m_loading = true;
    const bool say = b.kind == QLatin1String("say"), move = b.kind == QLatin1String("move"), face = b.kind == QLatin1String("face");
    m_beatName->setText(QStringLiteral("<b>%1</b> %2").arg(b.who, say ? tr("says") : face ? tr("looks") : b.kind == QLatin1String("hold") ? tr("holds") : b.what));
    m_words->setVisible(say);
    m_words->setText(b.text);
    m_mood->setVisible(face);
    m_mood->setCurrentText(b.what);
    m_amount->setVisible(move);
    m_amount->setValue(b.amount);
    m_length->setEnabled(!b.voiced);
    m_length->setValue(b.length);
    m_loading = false;
}

void DirectorView::seek(double t)
{
    m_time = std::clamp(t, 0., m_duration);
    m_loading = true;
    m_scrub->setValue(int(m_time * 100));
    m_loading = false;
    m_clock->setText(clock(m_time) + QStringLiteral(" / ") + clock(m_duration));
    m_stage->time = m_time;
    m_stage->update();
    m_board->time = m_time;
    m_board->update();
}

void DirectorView::replaceLine(int line, const QString& text)
{
    QStringList lines = m_script->toPlainText().split(QLatin1Char('\n'));
    if (line < 0 || line >= lines.size())
        return;
    lines[line] = text;
    m_script->setPlainText(lines.join(QLatin1Char('\n')));
    rebuild();
}

void DirectorView::insertLine(const QString& line)
{
    // After the beat playing at the playhead (or the last one before it); at the top, after SET and CAST, if none.
    QStringList lines = m_script->toPlainText().split(QLatin1Char('\n'));
    if (lines.size() == 1 && lines.front().trimmed().isEmpty())
        lines.clear();
    int after = -1;
    double latest = -1;
    for (const Beat& b : m_beats)
        if (b.kind != QLatin1String("set") && b.kind != QLatin1String("cast") && b.start <= m_time + .001 && b.start >= latest) {
            latest = b.start;
            after = std::max(after, b.line);
        }
    if (after < 0)
        for (const Beat& b : m_beats)
            if (b.kind == QLatin1String("set") || b.kind == QLatin1String("cast"))
                after = std::max(after, b.line);
    const bool top = line.startsWith(QLatin1String("SET:")) || line.startsWith(QLatin1String("CAST:"));
    lines.insert(top ? 0 : std::min<qsizetype>(after + 1, lines.size()), line);
    m_script->setPlainText(lines.join(QLatin1Char('\n')));
    rebuild();
}

void DirectorView::stageMenu(const QString& id, QPoint global)
{
    QMenu menu(this);
    QString who;
    for (const QString& n : castInScene())
        if (scene_script::characterId(n) == id)
            who = n;
    if (!id.isEmpty() && !who.isEmpty()) {
        auto* title = menu.addAction(tr("What does %1 do?").arg(who));
        title->setEnabled(false);
        QMenu* moves = menu.addMenu(tr("Move"));
        for (const QString& w : scene_script::actionWords())
            moves->addAction(w, this, [this, who, w] { insertLine(scene_script::actionLine(who, w)); });
        QMenu* faces = menu.addMenu(tr("Look"));
        for (const QString& m : scene_script::moodWords())
            faces->addAction(m, this, [this, who, m] { insertLine(scene_script::actionLine(who, QStringLiteral("looks ") + m)); });
        menu.addAction(tr("Say..."), this, [this, who] {
            bool ok = false;
            const QString words = QInputDialog::getText(this, tr("Say"), tr("What does %1 say?").arg(who), QLineEdit::Normal, QString(), &ok);
            if (ok && !words.trimmed().isEmpty())
                insertLine(who.toUpper() + QStringLiteral(": ") + words.trimmed());
        });
        QMenu* hold = menu.addMenu(tr("Hold"));
        for (const auto& p : m_library.props) {
            const QString name = p.value("name").toString().toLower();
            hold->addAction(name, this, [this, who, name] { insertLine(scene_script::actionLine(who, QStringLiteral("holds a ") + name)); });
        }
        menu.addAction(tr("Put down what they hold"), this, [this, who] {
            QString held;
            for (const Beat& b : m_beats)
                if (b.who == who && b.kind == QLatin1String("hold"))
                    held = b.what;
            if (!held.isEmpty())
                insertLine(scene_script::actionLine(who, QStringLiteral("drops the ") + held));
        });
        QMenu* look = menu.addMenu(tr("Change who they are"));
        for (const auto& c : m_library.characters) {
            const QString name = c.value("name").toString();
            look->addAction(name, this, [this, who, name, id] {
                // Out of the scene they build on, and cast again.
                QJsonArray kept;
                for (const auto& v : m_base.value("layers").toArray()) {
                    const QString lid = v.toObject().value("id").toString();
                    if (lid != id && !lid.startsWith(id + QLatin1Char('_')))
                        kept.append(v);
                }
                m_base["layers"] = kept;
                QJsonObject vars = m_base.value("variables").toObject();
                for (const QString& k : vars.keys())
                    if (k.startsWith(id + QLatin1Char('_')))
                        vars.remove(k);
                m_base["variables"] = vars;
                QStringList lines = m_script->toPlainText().split(QLatin1Char('\n'));
                const QString cast = QStringLiteral("CAST: %1 is %2").arg(who, name.toLower());
                bool replaced = false;
                for (QString& l : lines)
                    if (l.trimmed().startsWith(QLatin1String("CAST:"), Qt::CaseInsensitive) && scene_script::parse(l).size() == 1
                        && scene_script::parse(l).front().who == who) {
                        l = cast;
                        replaced = true;
                    }
                if (!replaced)
                    lines.prepend(cast);
                m_script->setPlainText(lines.join(QLatin1Char('\n')));
                rebuild();
            });
        }
    } else {
        QMenu* set = menu.addMenu(tr("Set"));
        for (const auto& s : m_library.sets) {
            const QString name = s.value("name").toString();
            set->addAction(name, this, [this, name] {
                QStringList lines = m_script->toPlainText().split(QLatin1Char('\n'));
                bool replaced = false;
                for (QString& l : lines)
                    if (l.trimmed().startsWith(QLatin1String("SET:"), Qt::CaseInsensitive)) {
                        l = QStringLiteral("SET: ") + name;
                        replaced = true;
                    }
                if (!replaced)
                    lines.prepend(QStringLiteral("SET: ") + name);
                m_script->setPlainText(lines.join(QLatin1Char('\n')).trimmed());
                rebuild();
            });
        }
        QMenu* camera = menu.addMenu(tr("Camera"));
        camera->addAction(tr("Wide"), this, [this] { insertLine(QStringLiteral("CAMERA: wide")); });
        for (const QString& who : castInScene()) {
            camera->addAction(tr("Close on %1").arg(who), this, [this, who] { insertLine(QStringLiteral("CAMERA: close on %1").arg(who)); });
            camera->addAction(tr("Cut to %1").arg(who), this, [this, who] { insertLine(QStringLiteral("CAMERA: cut to %1").arg(who)); });
        }
        camera->addAction(tr("Follow whoever talks"), this, [this] { insertLine(QStringLiteral("CAMERA: follows whoever talks")); });
        QMenu* add = menu.addMenu(tr("Add a character"));
        for (const auto& c : m_library.characters) {
            const QString look = c.value("name").toString();
            add->addAction(look, this, [this, look] {
                bool ok = false;
                const QString name = QInputDialog::getText(this, tr("Add a character"), tr("Their name"), QLineEdit::Normal, QString(), &ok).trimmed();
                if (!ok || name.isEmpty())
                    return;
                insertLine(QStringLiteral("CAST: %1 is %2").arg(name, look.toLower()));
                insertLine(scene_script::actionLine(name, QStringLiteral("walks in")));
            });
        }
    }
    menu.exec(global);
}

QHash<QString, QVector<QPair<double, double>>> DirectorView::voiceLines() const
{
    QHash<QString, QVector<QPair<double, double>>> voices;
    if (!m_project || m_eventStart < 0)
        return voices;
    const Timeline tl = m_project->timeline();
    for (const QString& who : scene_script::cast(m_beats))
        for (const Track& track : tl.tracks)
            if (track.type == TrackType::Audio && track.name.trimmed().compare(who, Qt::CaseInsensitive) == 0) {
                auto& lines = voices[scene_script::characterId(who)];
                for (const Clip& c : track.clips) {
                    const double s = double(c.start) / kUsPerSecond - m_eventStart, e = s + double(c.length) / kUsPerSecond;
                    if (e > 0 && s < m_duration)
                        lines.append({std::max(0., s), e});
                }
            }
    return voices;
}

void DirectorView::useVoiceTracks(bool quiet)
{
    if (!m_project || m_eventStart < 0)
        return;
    const Timeline tl = m_project->timeline();
    QStringList used, missing;
    QJsonObject audio = m_base.value("audio").toObject();
    for (const QString& who : scene_script::cast(m_beats)) {
        const Track* found = nullptr;
        for (const Track& track : tl.tracks)
            if (track.type == TrackType::Audio && track.name.trimmed().compare(who, Qt::CaseInsensitive) == 0)
                found = &track;
        if (!found) {
            missing << who;
            continue;
        }
        QString error;
        const QJsonObject envelope = graphics::trackEnvelope(*found, m_project->snapshot()->media, m_eventStart, m_duration, 4096, &error);
        if (envelope.isEmpty()) {
            missing << QStringLiteral("%1 (%2)").arg(who, error);
            continue;
        }
        audio[scene_script::characterId(who)] = envelope;
        used << who;
    }
    if (!used.isEmpty()) {
        m_base["version"] = 2;
        m_base["audio"] = audio;
        rebuild();
    }
    if (!quiet && !missing.isEmpty())
        QMessageBox::information(this, tr("Voices"),
                                 used.isEmpty() ? tr("There's no audio track named after %1. Make their voices first (Make voices...), or name "
                                                     "their voice tracks after them.").arg(missing.join(tr(" or ")))
                                                : tr("Lip sync for %1. No voice track for %2.").arg(used.join(tr(", ")), missing.join(tr(", "))));
}

void DirectorView::makeVoices()
{
    if (!voiceMaker())
        return;
    // The lines in order, "Name: words", with a pause where the characters act between them.
    std::vector<const Beat*> order;
    for (const Beat& b : m_beats)
        order.push_back(&b);
    std::stable_sort(order.begin(), order.end(), [](const Beat* a, const Beat* b) { return a->start < b->start; });
    QStringList lines;
    double previousEnd = -1, first = -1;
    for (const Beat* b : order) {
        if (b->kind != QLatin1String("say"))
            continue;
        if (first < 0)
            first = b->start;
        if (previousEnd >= 0 && b->start - previousEnd > .6)
            lines << QStringLiteral("(pause %1)").arg(b->start - previousEnd - .3, 0, 'f', 1);
        lines << QStringLiteral("%1: %2").arg(b->who, b->text);
        previousEnd = b->start + b->length;
    }
    if (lines.isEmpty()) {
        QMessageBox::information(this, tr("Voices"), tr("Write some lines first: GUS: Hello there."));
        return;
    }
    if (voiceMaker()(this, lines.join(QLatin1Char('\n')), m_eventStart + first))
        useVoiceTracks(true);
}
