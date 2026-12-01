#pragma once

#include "core/SceneScript.h"

#include <QJsonObject>
#include <QWidget>
#include <functional>

class Project;
class QLabel;
class QPlainTextEdit;
class QSlider;
class QTimer;
class QPushButton;
class QDoubleSpinBox;
class QComboBox;
class QLineEdit;

// The animation composer's Director: write the scene like a screenplay, see it on the stage, click a character on the
// stage for what they can do, and drag the beats about on the board under it. The script and the beats' timing are kept
// in the scene ("director": its script, the timing of beats moved by hand and the scene it builds on), so the scene is
// built again the same way next time.
class DirectorView : public QWidget {
    Q_OBJECT
public:
    // Makes the voices for a dialogue script ("Name: words" lines) from `start` seconds on the timeline: true when made.
    using VoiceMaker = std::function<bool(QWidget* parent, const QString& script, double start)>;
    static void setVoiceMaker(VoiceMaker maker);

    DirectorView(Project* project, double duration, double eventStart, QSize frame, QWidget* parent = nullptr);

    // The composer's scene comes in (shown, or after the expert editor changed it) and goes out (scene()).
    void setScene(const QJsonObject& scene);
    QJsonObject scene() const { return m_scene; }
    // Whether it has a script (and so builds the scene).
    bool directed() const;

signals:
    void sceneChanged();

private:
    void rebuild();
    void showBeats();
    void select(int beat);
    QString contentKey(const scene_script::Beat& b) const;
    void insertLine(const QString& line);
    void replaceLine(int line, const QString& text);
    void stageMenu(const QString& who, QPoint global);
    QHash<QString, QVector<QPair<double, double>>> voiceLines() const;
    void useVoiceTracks(bool quiet);
    void makeVoices();
    void seek(double t);
    QStringList castInScene() const;

    Project* m_project;
    double m_duration, m_eventStart;
    QJsonObject m_scene;  // what the composer has (with "director")
    QJsonObject m_base;   // the scene the script builds on
    QJsonObject m_built, m_staged;
    QJsonObject m_timing; // beats moved by hand: content key -> {start, length, amount}
    std::vector<scene_script::Beat> m_beats;
    scene_script::Library m_library;
    int m_selected = -1;
    double m_time = 0;
    bool m_loading = false;

    QPlainTextEdit* m_script;
    QLabel* m_problems;
    class Stage* m_stage;
    class BeatBoard* m_board;
    QSlider* m_scrub;
    QLabel* m_clock;
    QTimer* m_play;
    QTimer* m_debounce;
    QPushButton *m_playButton, *m_voices, *m_useVoices;
    QWidget* m_settings;
    QLabel* m_beatName;
    QDoubleSpinBox *m_amount, *m_length;
    QComboBox* m_mood;
    QLineEdit* m_words;
    class ScriptHighlighter* m_highlighter;
};
