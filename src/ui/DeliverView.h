#pragma once
// The Deliver tab: everything for getting a finished edit out, in one place. A header with how ready
// the edit is, an overview strip of the edit (frames, chapters, gaps; click a frame for the thumbnail),
// checks with fixes and a loudness meter, outputs rendered together through the render queue (with
// size estimates, packs and progress), the publish pack (title, thumbnail, description, tags,
// captions) and every render made before.

#include "core/AudioFinishing.h"
#include "core/Time.h"

#include <QImage>
#include <QJsonArray>
#include <QJsonObject>
#include <QStringList>
#include <QWidget>

#include <functional>
#include <map>
#include <atomic>
#include <memory>
#include <optional>
#include <vector>

class Project;
class RenderQueue;
class QComboBox;
class QElapsedTimer;
class QLabel;
class QLineEdit;
class QPlainTextEdit;
class QProgressBar;
class QPushButton;
class QTreeWidget;
class QVBoxLayout;
struct ExportPreset;

class DeliverView : public QWidget {
    Q_OBJECT
public:
    struct Hooks {
        std::function<RenderQueue*()> queue;
        std::function<TimeUs()> cursor;
        std::function<void(TimeUs)> seek;
        std::function<bool()> save;
        std::function<void()> audioFinishing;
        std::function<std::pair<TimeUs, TimeUs>()> region; // the timeline's region (start, end); end <= start: none
    };
    DeliverView(Project* project, Hooks hooks, QWidget* parent = nullptr);
    ~DeliverView() override;

    void refresh(); // the checks, outputs, strip and history, for the project as it is now

    // A render to list in History (any render: the queue, Render As, AI control).
    static void remember(const QString& projectPath, const QString& file, const QString& templateName = {}, double seconds = 0);
    // The template names listed for a project (saved per project file), ticked or not.
    QStringList outputs() const;
    void setOutputs(const QStringList& templateNames);
    QString outputPath(const ExportPreset& preset) const;
    int renderOutputs(QString* error = nullptr); // queues the ticked outputs and starts the queue; returns how many
    bool savePack(QString* error = nullptr);      // description, thumbnail and captions into the output folder
    int problems() const { return m_problems; }   // checks worth a look
    // The description with {title}, {chapters}, {tracklist}, {length} and {date} filled in.
    QString expandedDescription() const;
    // A file size estimate for a template over `length`, in bytes; `exact` false when it depends on the picture.
    static double estimateBytes(const ExportPreset& p, int width, int height, double fps, TimeUs length, bool* exact = nullptr);

    // For AI control (and the Add a Pack menu).
    struct Pack {
        QString id, label;
        QStringList templates;
    };
    static const std::vector<Pack>& packs();
    bool addPack(const QString& id);
    void setTicked(const QString& templateName, bool ticked);
    void setTrim(const QString& templateName, TimeUs limit); // 0: the whole edit
    void setFolder(const QString& folder);
    void setPackText(const std::optional<QString>& title, const std::optional<QString>& description, const std::optional<QString>& tags);
    void pickThumbnail(TimeUs t);
    void measureLoudness();
    QJsonObject report() const;     // readiness, checks, outputs, the pack, loudness
    QJsonArray historyJson() const; // the History list

protected:
    void showEvent(class QShowEvent* e) override;

private:
    struct OutputRow;
    void runChecks();
    void fillOutputs();
    void fillHistory();
    void updateHeader();
    void updateTotals();
    void pollQueue();
    void rebuildStrip();
    QString baseName() const;
    // This project's Deliver choices (kept in the project: see Project::deliver).
    void setChoice(const QString& key, const QJsonValue& value);
    QStringList storedList(const QString& key, const QStringList& fallback = {}) const;
    TimeUs limitFor(const ExportPreset& p) const; // the trim a check set for a template, or 0
    // An output's own size, quality and range (its gear menu), kept in the project.
    ExportPreset tuned(const ExportPreset& p) const;
    // What an output renders: its range or the whole edit, cut to a trim (unless `trimmed` is false).
    std::pair<TimeUs, TimeUs> rangeFor(const ExportPreset& p, bool trimmed = true) const;
    void setTuning(const QString& templateName, const QString& key, const QJsonValue& value); // null: the template's own
    void showFirstCheck(); // scrolls to the first check worth a look
    void pickDefaultThumbnail();

    Project* m_project;
    Hooks m_hooks;
    std::optional<finishing::Report> m_loudness;
    // Measuring in the background (started when the tab is shown and the loudness isn't known): set to stop it.
    std::shared_ptr<std::atomic<bool>> m_measuring;
    void measureInBackground();
    std::map<QString, TimeUs> m_trim; // template name -> render only the first part
    std::vector<std::unique_ptr<OutputRow>> m_rows;
    int m_problems = 0;
    QJsonArray m_checkData; // the checks, as AI control reads them
    double m_totalBytes = 0, m_freeBytes = -1;
    bool m_totalExact = true;
    QString m_shownPath; // the project file the outputs were named for

    // Header
    QLabel *m_projectName, *m_projectInfo, *m_renderStatus;
    QPushButton* m_readiness;
    class QScrollArea* m_page;
    QString m_renderAnyway; // the project whose checks were rendered past once (asked only once)
    QPushButton *m_render, *m_openFolder;
    QProgressBar* m_overall;
    // Strip
    class DeliverStrip* m_strip;
    // Checks
    QVBoxLayout* m_checkList;
    QComboBox* m_target;
    class LoudnessMeter* m_meter;
    // Outputs
    QVBoxLayout* m_outputList;
    QLineEdit* m_folder;
    QLabel* m_totals;
    // Publish pack
    QLineEdit *m_title, *m_tags;
    QPlainTextEdit* m_description;
    QComboBox* m_listingTrack;
    QLabel *m_thumbLabel, *m_descCount, *m_tagCount, *m_packStatus;
    QImage m_thumbFrame, m_thumb; // the chosen frame, and it as a 1280x720 thumbnail with the title
    TimeUs m_thumbTime = -1;
    // History
    QTreeWidget* m_history;
    QWidget *m_historyCard, *m_historyButtons;
    QLabel* m_historyEmpty;

    std::unique_ptr<class Compositor> m_stripRenderer; // the strip's frames (its own decoders)
    int m_stripGeneration = 0;                         // a newer strip stops the frames of an older one
    class QTimer *m_poll = nullptr, *m_again = nullptr;
    QElapsedTimer* m_renderClock;
    std::map<QString, std::pair<QString, double>> m_pending; // queued file -> template name, seconds
    int m_batch = 0;                                          // outputs in the batch being rendered
    bool m_queueConnected = false, m_filling = false;
};
