// MainWindow: building the window: layout, menus and actions, signal wiring.
#include "ui/Splash.h"
#include "core/Brand.h"
#include "core/ProjectFormat.h"
#include "core/Profiles.h"
#include "core/Voice.h"
#include "core/LiveRecorder.h"
#include <QUuid>
#include "ui/MainWindow.h"
#include "ui/RenderQueue.h"
#include "ui/DeliverView.h"
#include "core/Compositor.h"
#include "core/Exporter.h"
#include "core/FFmpeg.h"
#include "core/FrameRenderer.h"
#include "core/Hardware.h"
#include "core/FormatRegistry.h"
#include "core/Project.h"
#include "engine/MediaCache.h"
#include "engine/PlaybackEngine.h"
#include "ui/AudioMeter.h"
#include "ui/AudioFinishingWindow.h"
#include "ui/DeviceChainView.h"
#include "ui/EffectEditor.h"
#include "ui/KeyframeEditor.h"
#include "ui/EventPropertiesDialog.h"
#include "ui/EffectsBrowser.h"
#include "ui/CrashReport.h"
#include "ui/ExportDialog.h"
#include "ui/StoryPanel.h"
#include "ui/Vst3Window.h"
#include "../../tests/transport.h"
#include "../../tests/collection-ui.h"
#include "core/Story.h"
#include "ui/RenderStatusDialog.h"
#include "ui/Help.h"
#include "ui/LiveClipsBrowser.h"
#include "ui/DirectorView.h"
#include "ui/CleanUpDialog.h"
#include "ui/LivePadPanel.h"
#include "ui/LiveView.h"
#include "engine/LiveEngine.h"
#include "ui/MediaBin.h"
#include "ui/MixerWindow.h"
#include "ui/PreviewWidget.h"
#include "ui/ProjectSettingsDialog.h"
#include "ui/RelinkDialog.h"
#include "ui/ShortcutsDialog.h"
#include "ui/SystemStats.h"
#include "ui/Theme.h"
#include "ui/TempoLane.h"
#include "ui/TimelineWidget.h"
#include <QAction>
#include <QActionGroup>
#include <QApplication>
#include <QClipboard>
#include <QSlider>
#include <QCloseEvent>
#include <QComboBox>
#include <QDate>
#include <QDateTime>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocale>
#include <QLockFile>
#include <QPushButton>
#include <QToolButton>
#include <QButtonGroup>
#include <QStackedWidget>
#include <QMenu>
#include <QDesktopServices>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFileDialog>
#include <QFile>
#include <QFileInfo>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QOffscreenSurface>
#include <QMenuBar>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QListWidget>
#include <QCheckBox>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QProgressDialog>
#include "core/BeatMarkers.h"
#include "core/Captions.h"
#include "core/Vst3Host.h"
#include "core/Proxy.h"
#include "core/Scopes.h"
#include "ui/ProxyQueue.h"
#include "ui/McpServer.h"
#include "core/AudioEffects.h"
#include "core/MediaInfo.h"
#include <QHostAddress>
#include <QJsonArray>
#include <QProcess>
#include <QTcpSocket>
#include <QRegularExpression>
#include <random>
#include <QGuiApplication>
#include <QSpinBox>
#include <QTabWidget>
#include <QTabBar>
#include <QUndoView>
#include <QDoubleSpinBox>
#include <QWheelEvent>
#include "core/Generators.h"
#include "core/TimelineOps.h"
#include "ui/ScopesWidget.h"
#include "core/Stabilizer.h"
#include "core/NodeGraph.h"
#include <atomic>
#include <thread>
#ifdef Q_OS_WIN
#include <windows.h>
#endif
#include <QProgressDialog>
#include <QSettings>
#include <QSplitter>
#include <QStandardPaths>
#include <QScrollBar>
#include <QStatusBar>
#include <QTabWidget>
#include <QDoubleSpinBox>
#include <QTextBrowser>
#include <QTimer>
#include <QTreeWidget>
#include <QToolBar>
#include <QUndoStack>
#include <QUrl>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QGroupBox>
#include <QWidgetAction>
#include <atomic>
#include <thread>
#include <cmath>
#include <functional>
#include <optional>

// Every command with a keyboard shortcut says it in its tooltip ("Play (Space)"), and keeps saying it when the shortcut
// or the command's words change (Undo Move Events).
static void showShortcutsInTips(QWidget* window)
{
    for (QAction* a : window->findChildren<QAction*>()) {
        if (a->isSeparator() || a->property("tipHooked").toBool())
            continue;
        const QString plain = QString(a->text()).remove(QLatin1Char('&')).remove(QStringLiteral("...")).trimmed();
        a->setProperty("tipHooked", true);
        a->setProperty("tipBase", a->toolTip() == plain || a->toolTip() == QString(a->text()).remove(QLatin1Char('&')) ? QString() : a->toolTip());
        auto update = [a] {
            const QString keys = a->shortcut().toString(QKeySequence::NativeText);
            QString base = a->property("tipBase").toString();
            if (base.isEmpty())
                base = QString(a->text()).remove(QLatin1Char('&')).remove(QStringLiteral("...")).trimmed();
            const QString tip = keys.isEmpty() ? base : QStringLiteral("%1 (%2)").arg(base, keys);
            if (a->toolTip() != tip)
                a->setToolTip(tip);
        };
        update();
        QObject::connect(a, &QAction::changed, a, update);
    }
}

void MainWindow::createLayout()
{
    // Media/FX tabs and the preview on top, the transport bar and timeline
    // below them, and the effect device chain docked along the bottom.
    splash::step(tr("Timeline"));
    m_timeline = new TimelineWidget(m_project, m_cache);

    auto* timelinePane = new QWidget;
    auto* tl = new QVBoxLayout(timelinePane);
    tl->setContentsMargins(0, 0, 0, 0);
    tl->setSpacing(0);
    auto* transport = new QToolBar;
    transport->setObjectName(QStringLiteral("transport"));
    transport->setIconSize(QSize(18, 18));
    tl->addWidget(transport);
    // The tempo lane (shown while the project's tempo map is on: Options > Enable Tempo Map), lined up with the tracks.
    m_tempoLane = new TempoLane(m_project, m_timeline);
    m_tempoLane->setVisible(false);
    tl->addWidget(m_tempoLane);
    tl->addWidget(m_timeline, 1);

    splash::step(tr("Media, sounds and story"));
    m_bin = new MediaBin(m_project, m_cache);
    auto* tabs = new QTabWidget;
    tabs->setObjectName(QStringLiteral("dockTabs"));
    tabs->tabBar()->setStyleSheet(QStringLiteral("QTabBar::tab { padding-left: 6px; padding-right: 6px; }")); // (more tabs fit)
    {
        auto* media = new QWidget; // the filter bar over the files
        auto* v = new QVBoxLayout(media);
        v->setContentsMargins(0, 0, 0, 0);
        v->setSpacing(0);
        v->addWidget(m_bin->createFilterBar());
        v->addWidget(m_bin, 1);
        tabs->addTab(media, tr("Project Media"));
    }
    {
        auto* page = new QWidget; auto* layout = new QVBoxLayout(page); layout->setContentsMargins(0, 0, 0, 0);
        auto* shared = new MediaBin(m_project, m_cache); shared->setObjectName(QStringLiteral("profileMedia")); shared->setSharedProfile(true);
        auto* manage = new QPushButton(tr("Profiles && Home Folders..."));
        connect(manage, &QPushButton::clicked, this, &MainWindow::profilesDialog);
        layout->addWidget(manage); layout->addWidget(shared->createFilterBar()); layout->addWidget(shared, 1);
        tabs->addTab(page, tr("Profile Media"));
        connect(shared, &MediaBin::importRequested, this, [this](const QStringList& paths) { importFiles(paths); });
        connect(shared, &MediaBin::addToTimelineRequested, this, [this](int id) { m_timeline->insertMediaAtCursor(id); });
        connect(shared, &MediaBin::sharedToTimelineRequested, this, [this](const QString& path) { importFiles({path}, m_timeline->cursorTime(), -1, true); });
    }
    tabs->addTab(createSoundsTab(), tr("Sounds"));
    {
        // Video FX, Audio FX, Transitions and Generators share one tab, picked with the buttons along its top.
        auto* page = new QWidget;
        page->setObjectName(QStringLiteral("effectsTab"));
        auto* v = new QVBoxLayout(page);
        v->setContentsMargins(0, 0, 0, 0);
        v->setSpacing(0);
        auto* kinds = new QHBoxLayout;
        kinds->setContentsMargins(2, 2, 2, 2);
        kinds->setSpacing(2);
        auto* stack = new QStackedWidget;
        auto* group = new QButtonGroup(page);
        const struct {
            EffectsBrowser::Kind kind;
            const char* name;
            const char* label;
            const char* tip;
        } browsers[] = {
            {EffectsBrowser::Kind::Effects, "fxBrowser", QT_TR_NOOP("Video FX"), QT_TR_NOOP("Effects for the picture")},
            {EffectsBrowser::Kind::AudioEffects, "audioFxBrowser", QT_TR_NOOP("Audio FX"), QT_TR_NOOP("Effects for the sound")},
            {EffectsBrowser::Kind::Transitions, "transitionBrowser", QT_TR_NOOP("Transitions"), QT_TR_NOOP("Transitions between events")},
            {EffectsBrowser::Kind::Generators, "generatorBrowser", QT_TR_NOOP("Generators"), QT_TR_NOOP("Media generators: text, titles, credits, solid colours")},
            {EffectsBrowser::Kind::Pip, "pipBrowser", QT_TR_NOOP("PiP"),
             QT_TR_NOOP("Picture-in-picture moves timed to the beat: drag one onto an event, then set it in the event's effects. "
                        "Events showing one together (strips, tiles) each take a different Slot.")},
        };
        for (const auto& b : browsers) {
            auto* browser = new EffectsBrowser(b.kind);
            browser->setObjectName(QString::fromLatin1(b.name));
            auto* button = new QToolButton;
            button->setObjectName(QString::fromLatin1(b.name) + QStringLiteral("Button"));
            button->setText(tr(b.label));
            button->setToolTip(tr(b.tip));
            button->setCheckable(true);
            button->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
            group->addButton(button, stack->addWidget(browser));
            kinds->addWidget(button);
        }
        group->button(0)->setChecked(true);
        connect(group, &QButtonGroup::idClicked, stack, &QStackedWidget::setCurrentIndex);
        v->addLayout(kinds);
        v->addWidget(stack, 1);
        tabs->addTab(page, tr("Effects"));
        tabs->setTabToolTip(tabs->count() - 1, tr("Video effects, audio effects, transitions and generators: drag one onto an event"));
    }
    {
        auto* page = new QWidget;
        auto* v = new QVBoxLayout(page);
        v->setContentsMargins(0, 0, 0, 0);
        v->setSpacing(0);
        m_liveClips = new LiveClipsBrowser;
        m_liveClips->setObjectName(QStringLiteral("liveClips"));
        v->addWidget(m_liveClips->createFilterBar());
        v->addWidget(m_liveClips, 1);
        tabs->addTab(page, tr("From Live"));
        tabs->setTabToolTip(tabs->count() - 1, tr("Clips recorded on the Live tab: drag onto the timeline"));
    }
    {
        auto* youtube = new QWidget;
        auto* v = new QVBoxLayout(youtube); v->setContentsMargins(0, 0, 0, 0); v->setSpacing(0);
        auto* download = new QPushButton(tr("Download from YouTube..."));
        download->setObjectName(QStringLiteral("downloadFromYouTube"));
        connect(download, &QPushButton::clicked, this, &MainWindow::createClipFromYouTube);
        m_youtubeBin = new MediaBin(m_project, m_cache); m_youtubeBin->setObjectName(QStringLiteral("youtubeMedia"));
        m_youtubeBin->setOriginFilter(QStringLiteral("youtube"));
        // Only this project's downloads by default; the profile library holds every project's.
        auto* others = new QCheckBox(tr("Show downloads from other projects"));
        others->setObjectName(QStringLiteral("youtubeOtherProjects"));
        connect(others, &QCheckBox::toggled, m_youtubeBin, &MediaBin::setSharedProfile);
        auto* row = new QHBoxLayout; row->addWidget(download, 1); row->addWidget(others);
        v->addLayout(row); v->addWidget(m_youtubeBin->createFilterBar()); v->addWidget(m_youtubeBin, 1);
        tabs->addTab(youtube, tr("From YouTube"));
        tabs->setTabToolTip(tabs->count() - 1, tr("Clips imported through the YouTube downloader"));
    }
    {
        auto* history = new QUndoView(m_project->undoStack()); // click a step to go back (or forward) to it
        history->setObjectName(QStringLiteral("history"));
        history->setEmptyLabel(tr("(the project as opened)"));
        tabs->addTab(history, tr("History"));
    }
    {
        // Every tab in a list at the end of the tab row (they don't all fit in a narrow panel).
        auto* all = new QToolButton;
        all->setObjectName(QStringLiteral("dockTabList"));
        all->setText(QStringLiteral("\u25BE"));
        all->setToolTip(tr("All the tabs"));
        all->setAutoRaise(true);
        all->setPopupMode(QToolButton::InstantPopup);
        auto* menu = new QMenu(all);
        connect(menu, &QMenu::aboutToShow, tabs, [tabs, menu] {
            menu->clear();
            for (int i = 0; i < tabs->count(); ++i) {
                QAction* a = menu->addAction(tabs->tabText(i), tabs, [tabs, i] { tabs->setCurrentIndex(i); });
                a->setCheckable(true);
                a->setChecked(i == tabs->currentIndex());
            }
        });
        all->setMenu(menu);
        tabs->setCornerWidget(all, Qt::TopRightCorner);
    }
    tabs->addTab(new StoryPanel(m_project,m_timeline,[this](const std::vector<Caption>& caps,const QJsonObject& options){narrationStudio(caps,options);}),tr("Story"));
    connect(m_timeline,&TimelineWidget::sequenceRequested,this,[this](int id){editCompound(id);});
    splash::step(tr("Effects, transitions and generators"));
    m_fxEditor = new EffectEditor(m_project, [this] { return m_timeline->cursorTime(); }, this);

    auto* previewPane = new QWidget;
    auto* pl = new QVBoxLayout(previewPane);
    pl->setContentsMargins(0, 0, 0, 0);
    pl->setSpacing(2);
    auto* previewBar = new QToolBar;
    m_quality = new QComboBox;
    m_quality->addItem(tr("Best (Full)"), 1);
    m_quality->addItem(tr("Good (Half)"), 2);
    m_quality->addItem(tr("Draft (Quarter)"), 4);
    m_quality->setCurrentIndex(1);
    m_quality->setToolTip(tr("Preview resolution"));
    previewBar->addWidget(new QLabel(tr(" Video Preview  ")));
    previewBar->addWidget(m_quality);
    previewBar->addSeparator();
    QAction* outputFx = previewBar->addAction(tr("Output FX"));
    outputFx->setToolTip(tr("Video output FX: effects applied to the whole final picture"));
    connect(outputFx, &QAction::triggered, this, [this] { m_devices->setTarget({FxTarget::Kind::Output, 0}); });
    previewBar->addSeparator();
    m_proxyAction = previewBar->addAction(tr("Proxies"));
    m_proxyAction->setObjectName(QStringLiteral("proxyToggle"));
    m_proxyAction->setCheckable(true);
    m_proxyAction->setChecked(QSettings().value(QStringLiteral("proxy/enabled"), true).toBool());
    proxy::setEnabled(m_proxyAction->isChecked());
    m_proxyAction->setToolTip(tr("Play light proxy copies of heavy files in the preview (make them with Tools > Create Proxies). "
                                 "Renders use the originals."));
    connect(m_proxyAction, &QAction::toggled, this, [this](bool on) {
        proxy::setEnabled(on);
        QSettings().setValue(QStringLiteral("proxy/enabled"), on);
        refreshPreview();
    });
    m_scopesAction = previewBar->addAction(tr("Scopes"));
    m_scopesAction->setObjectName(QStringLiteral("scopesToggle"));
    m_scopesAction->setCheckable(true);
    m_scopesAction->setShortcut(QKeySequence(QStringLiteral("Ctrl+Alt+S")));
    m_scopesAction->setToolTip(tr("Video scopes beside the preview: waveform, RGB parade, vectorscope, histogram (Ctrl+Alt+S)"));
    // Guides over the preview (not rendered): safe areas, thirds, the centre, crops for other shapes.
    m_guidesMenu = new QMenu(tr("&Guides"), this);
    {
        const std::pair<int, QString> guides[] = {
            {PreviewWidget::SafeAreas, tr("&Safe Areas (title 90%, action 93%)")}, {PreviewWidget::Thirds, tr("Rule of &Thirds")},
            {PreviewWidget::Centre, tr("&Centre")},
            {PreviewWidget::Crop9x16, tr("Crop &9:16 (Shorts, Reels, TikTok)")}, {PreviewWidget::Crop4x5, tr("Crop &4:5 (feed posts)")},
            {PreviewWidget::Crop1x1, tr("Crop &1:1 (square)")}};
        for (const auto& [flag, name] : guides) {
            QAction* a = m_guidesMenu->addAction(name);
            a->setCheckable(true);
            a->setData(flag);
            connect(a, &QAction::toggled, this, [this, flag](bool on) {
                const int g = on ? m_preview->guides() | flag : m_preview->guides() & ~flag;
                m_preview->setGuides(g);
                QSettings().setValue(QStringLiteral("preview/guides"), g);
            });
        }
        m_guidesMenu->addSeparator();
        m_guidesMenu->addAction(tr("&None"), this, [this] {
            for (QAction* a : m_guidesMenu->actions())
                a->setChecked(false);
        });
        auto* button = new QToolButton;
        button->setObjectName(QStringLiteral("guidesButton"));
        button->setText(tr("Guides"));
        button->setToolTip(tr("Lines over the preview to frame by (not rendered): safe areas, thirds, the centre, and crops "
                              "for vertical, 4:5 and square versions"));
        button->setMenu(m_guidesMenu);
        button->setPopupMode(QToolButton::InstantPopup);
        previewBar->addWidget(button);
    }
    pl->addWidget(previewBar);
    splash::step(tr("Preview and scopes"));
    m_preview = new PreviewWidget;
    pl->addWidget(m_preview, 1);
    {
        const int saved = QSettings().value(QStringLiteral("preview/guides"), 0).toInt();
        for (QAction* a : m_guidesMenu->actions())
            if (a->isCheckable())
                a->setChecked(saved & a->data().toInt());
    }
    m_previewInfo = new QLabel;
    m_previewInfo->setContentsMargins(6, 2, 6, 2);
    theme::style(m_previewInfo, QStringLiteral("color: @dim;"));
    pl->addWidget(m_previewInfo);

    m_scopes = new ScopesWidget;
    m_scopes->setVisible(false);
    m_topSplit = new QSplitter(Qt::Horizontal);
    m_topSplit->setObjectName(QStringLiteral("editorTopSplit"));
    m_topSplit->addWidget(tabs);
    m_topSplit->addWidget(previewPane);
    m_topSplit->addWidget(m_scopes);
    m_topSplit->setStretchFactor(0, 1);
    m_topSplit->setStretchFactor(1, 2);
    m_topSplit->setStretchFactor(2, 1);
    connect(m_scopesAction, &QAction::toggled, this, [this](bool on) {
        m_scopes->setVisible(on);
        QSettings().setValue(QStringLiteral("scopes/visible"), on);
        if (on) {
            m_scopes->setPicture(m_preview->image());
            const QList<int> sizes = m_topSplit->sizes();
            if (sizes.size() == 3 && sizes[2] < 120) { // room for it, from the preview
                const int w = std::max(260, sizes[1] / 3);
                m_topSplit->setSizes({sizes[0], std::max(200, sizes[1] - w), w});
            }
        }
    });
    m_scopesAction->setChecked(QSettings().value(QStringLiteral("scopes/visible"), false).toBool());

    splash::step(tr("Devices and keyframes"));
    m_devices = new DeviceChainView(m_project, [this] { return m_timeline->cursorTime(); });
    m_devices->setObjectName(QStringLiteral("editorDevices"));
    m_devices->setPreview(m_preview); // effect masks are drawn and dragged on the preview
    m_keyframes = new KeyframeEditor(m_project, [this] { return m_timeline->cursorTime(); });

    m_mainSplit = new QSplitter(Qt::Vertical);
    m_mainSplit->setObjectName(QStringLiteral("editorMainSplit"));
    m_mainSplit->addWidget(m_topSplit);
    m_mainSplit->addWidget(timelinePane);
    // The bottom section: the device chain, and the properties of a transition,
    // generated media or Pan/Crop (no separate window).
    m_bottomTabs = new QTabWidget;
    m_bottomTabs->setObjectName(QStringLiteral("editorBottomTabs"));
    m_bottomTabs->setDocumentMode(true);
    m_fxEditor->setEmbedded(true);
    m_fxEditor->setPreview(m_preview);
    m_bottomTabs->addTab(m_devices, tr("Effects"));
    m_bottomTabs->setTabToolTip(0, tr("The effect chain of the selected event or track, the video output or the audio master"));
    m_bottomTabs->addTab(m_fxEditor, tr("Properties"));
    m_bottomTabs->setTabToolTip(1, tr("A transition, generated media (text, titles, colours) or an event's Pan/Crop: "
                                      "click a transition's label or select a text event"));
    m_bottomTabs->addTab(m_keyframes, tr("Keyframes"));
    m_bottomTabs->setTabToolTip(2, tr("Every keyframe of the event, track or output shown in Effects: a dope sheet "
                                      "and a graph of the curves"));
    m_mainSplit->addWidget(m_bottomTabs);
    m_mainSplit->setStretchFactor(0, 4);
    m_mainSplit->setStretchFactor(1, 5);
    m_mainSplit->setStretchFactor(2, 0);
    m_mainSplit->setCollapsible(1, false);

    // Editor (everything above) and Live (capture + effects) modes.
    splash::step(tr("Live"));
    m_live = new LiveView(m_project);
    m_live->pads()->editorPlayhead = [this] { return std::make_pair(m_engine->position(), m_engine->isPlaying()); };
    connect(m_live->engine(), &LiveEngine::started, this, [this] { feedLive(); });
    connect(m_live->engine(), &LiveEngine::stopped, this, [this] {
        if (std::exchange(m_playingForLive, false) && m_engine->isPlaying())
            stopPlayback(false);
    });
    connect(m_live->engine(), &LiveEngine::layerStatus, this, [this](int, const QString& description) {
        if (!description.isEmpty())
            feedLive();
    });
    connect(m_live->engine(), &LiveEngine::recordingStarted, m_liveClips, [this](const QString& path) { m_liveClips->setRecordingPath(path); });
    connect(m_live->engine(), &LiveEngine::recordingFinished, m_liveClips, [this] { m_liveClips->setRecordingPath(QString()); });
    connect(m_liveClips, &LiveClipsBrowser::addToTimelineRequested, this,
            [this](const QString& path) { importFiles({path}, m_timeline->cursorTime()); });
    connect(m_liveClips, &LiveClipsBrowser::addToMediaRequested, this, [this](const QString& path) { importFiles({path}); });
    m_modes = new QTabWidget;
    m_modes->setObjectName(QStringLiteral("modeTabs"));
    m_modes->setDocumentMode(true);
    m_modes->addTab(m_mainSplit, tr("Editor"));
    m_modes->addTab(m_live, tr("Live"));
    m_modes->setTabToolTip(1, tr("Capture a camera, capture card, screen or window and play with effects in real time"));
    splash::step(tr("Deliver"));
    m_deliver = new DeliverView(m_project, {[this] { return renderQueue(); }, [this] { return m_timeline->cursorTime(); },
                                            [this](TimeUs t) { m_modes->setCurrentIndex(0); seekTo(t); }, [this] { return save(); },
                                            [this] { showAudioFinishing(this, m_project); },
                                            [this] { return std::make_pair(m_timeline->regionStart(), m_timeline->regionEnd()); }});
    m_modes->addTab(m_deliver, tr("Deliver"));
    m_modes->setTabToolTip(2, tr("Check the edit, render every output at once, and make the title, description, thumbnail and captions"));
    connect(m_modes, &QTabWidget::currentChanged, this, [this](int index) {
        const bool live = index == 1;
        updateLiveWatched();
        if (live && m_engine->isPlaying() && !m_live->usesEditor())
            stopPlayback(false);
        m_live->setActive(live);
        if (live)
            feedLive();
    });
    setCentralWidget(m_modes);
    statusBar()->showMessage(tr("Ready. Import media with Ctrl+I or drag files in."), 5000);
    m_rendererLabel = new QLabel;
    theme::style(m_rendererLabel, QStringLiteral("color: @dim; padding: 0 6px;"));
    // Proxies being made: which, how far, a button to stop.
    m_proxies = new ProxyQueue(this);
    m_proxyStatus = new QLabel;
    m_proxyStatus->setObjectName(QStringLiteral("proxyStatus"));
    theme::style(m_proxyStatus, QStringLiteral("color: @info; padding: 0 6px;"));
    m_proxyStatus->setVisible(false);
    m_proxyCancel = new QToolButton;
    m_proxyCancel->setText(QStringLiteral("✕"));
    m_proxyCancel->setToolTip(tr("Stop making proxies"));
    m_proxyCancel->setAutoRaise(true);
    m_proxyCancel->setVisible(false);
    m_mcpLabel = new QLabel;
    m_mcpLabel->setObjectName(QStringLiteral("aiControlStatus"));
    theme::style(m_mcpLabel, QStringLiteral("color: @cue; padding: 0 6px;"));
    m_mcpLabel->setVisible(false);
    statusBar()->addPermanentWidget(m_mcpLabel);
    statusBar()->addPermanentWidget(m_proxyStatus);
    statusBar()->addPermanentWidget(m_proxyCancel);
    statusBar()->addPermanentWidget(m_rendererLabel);
    // The computer's load, once a second.
    auto* systemLabel = new QLabel;
    systemLabel->setObjectName(QStringLiteral("systemStats"));
    theme::style(systemLabel, QStringLiteral("color: @dim; padding: 0 6px;"));
    statusBar()->addPermanentWidget(systemLabel);
    auto* systemTimer = new QTimer(this);
    connect(systemTimer, &QTimer::timeout, this, [this, systemLabel, stats = std::make_shared<SystemStats>()] {
        if (isMinimized())
            return;
        const SystemStats::Reading r = stats->read();
        QStringList parts, tip;
        if (r.cpu >= 0)
            parts << tr("CPU %1%").arg(qRound(r.cpu));
        if (r.ramTotal > 0)
            parts << tr("RAM %1/%2 GB").arg(r.ramUsed, 0, 'f', 1).arg(r.ramTotal, 0, 'f', 1);
        if (r.gpu >= 0)
            parts << (r.gpuTemp >= 0 ? tr("GPU %1% %2°C").arg(qRound(r.gpu)).arg(qRound(r.gpuTemp)) : tr("GPU %1%").arg(qRound(r.gpu)));
        if (r.vramTotal > 0)
            parts << tr("VRAM %1/%2 GB").arg(r.vramUsed, 0, 'f', 1).arg(r.vramTotal, 0, 'f', 1);
        if (!r.gpuName.isEmpty())
            tip << r.gpuName;
        if (r.gpuWatts >= 0)
            tip << tr("GPU power %1 W").arg(qRound(r.gpuWatts));
        tip << tr("CPU temperature isn't shown: Windows only gives it to programs with a driver of their own.");
        systemLabel->setText(parts.join(QStringLiteral("   ")));
        systemLabel->setToolTip(tip.join(QLatin1Char('\n')));
    });
    systemTimer->start(1000);
    connect(m_proxyCancel, &QToolButton::clicked, m_proxies, &ProxyQueue::cancelAll);
    connect(m_proxies, &ProxyQueue::progress, this, [this](const QString& name, double f, int left) {
        m_proxyStatus->setText(left > 0 ? tr("Proxy: %1 %2% (%3 more)").arg(name).arg(int(f * 100)).arg(left)
                                        : tr("Proxy: %1 %2%").arg(name).arg(int(f * 100)));
        m_proxyStatus->setVisible(true);
        m_proxyCancel->setVisible(true);
    });
    connect(m_proxies, &ProxyQueue::finished, this, [this](int mediaId, bool ok, const QString& error) {
        auto m = m_project->mediaItem(mediaId);
        const QString name = m ? m->displayName() : QString();
        if (!ok && error != QLatin1String("cancelled"))
            statusBar()->showMessage(tr("No proxy for %1: %2").arg(name, error), 8000);
        else if (ok)
            statusBar()->showMessage(tr("Proxy ready: %1").arg(name), 4000);
        m_bin->refreshIcons();
        refreshPreview();
    });
    connect(m_proxies, &ProxyQueue::idle, this, [this] {
        m_proxyStatus->setVisible(false);
        m_proxyCancel->setVisible(false);
    });
}

void MainWindow::createActions()
{
    auto* undo = m_project->undoStack();
    QToolBar* transport = findChild<QToolBar*>(QStringLiteral("transport"));

    auto act = [this](const QString& text, const QKeySequence& key, auto slot) {
        auto* a = new QAction(text, this);
        if (!key.isEmpty())
            a->setShortcut(key);
        connect(a, &QAction::triggered, this, slot);
        addAction(a); // shortcuts work wherever focus is in the window
        return a;
    };

    // Every menu is grouped under headings (labels, not actions).
    auto heading = [](QMenu* menu, const QString& text) {
        auto* label = new QLabel(text.toUpper());
        label->setObjectName(QStringLiteral("menuHeading"));
        label->setStyleSheet(QStringLiteral("QLabel { font-size: 8pt; font-weight: bold; padding: 7px 12px 3px 12px; }")); // (its colour: the theme's)
        auto* action = new QWidgetAction(menu);
        action->setDefaultWidget(label);
        action->setEnabled(false); // (skipped by the mouse and the keyboard)
        menu->addAction(action);
    };

    // File
    QMenu* file = menuBar()->addMenu(tr("&File"));
    heading(file, tr("Project"));
    QAction* newAction = act(tr("&New..."), QKeySequence::New, [this] { newProjectDialog(); });
    newAction->setObjectName(QStringLiteral("newProject"));
    file->addAction(newAction);
    file->addAction(act(tr("&Open..."), QKeySequence::Open, [this] { openProjectDialog(); }));
    m_recentMenu = file->addMenu(tr("Open &Recent"));
    m_recentMenu->setToolTipsVisible(true);
    m_recentMenu->setProperty("rebuilt", true); // (no shortcuts for what's in it)
    connect(m_recentMenu, &QMenu::aboutToShow, this, &MainWindow::rebuildRecentMenu);
    rebuildRecentMenu();
    file->addAction(act(tr("&Save"), QKeySequence::Save, [this] { saveInBackground(); }));
    file->addAction(act(tr("Save &As..."), QKeySequence(QStringLiteral("Ctrl+Shift+S")), [this] { saveAs(); }));
    file->addAction(act(tr("Collect Project and Media..."), {}, [this] { collectProjectDialog(); }));
    file->addAction(act(tr("&Properties..."), QKeySequence(QStringLiteral("Alt+Return")), [this] { projectProperties(); }));
    heading(file, tr("Media"));
    file->addAction(act(tr("&Import Media..."), QKeySequence(QStringLiteral("Ctrl+I")), [this] { importDialog(); }));
    file->addAction(act(tr("Create Clip from &YouTube..."), QKeySequence(QStringLiteral("Ctrl+Shift+Y")), [this] {
        if (editorActive())
            createClipFromYouTube();
    }));
    file->addAction(act(tr("Relink &Missing Media..."), QKeySequence(), [this] { relinkMissing(); }));
    heading(file, tr("Export"));
    file->addAction(act(tr("Export &Frame as Image..."), QKeySequence(QStringLiteral("Ctrl+Shift+F")), [this] { exportFrame(false); }));
    file->addAction(act(tr("Copy Frame to Clipboard"), QKeySequence(QStringLiteral("Ctrl+Shift+C")), [this] { exportFrame(true); }));
    file->addAction(act(tr("&Render As..."), QKeySequence(QStringLiteral("Ctrl+R")), [this] { renderAs(); }));
    file->addAction(act(tr("Export &Stems..."), QKeySequence(), [this] {
        if (editorActive())
            exportStems();
    }));
    file->addAction(act(tr("Render &Queue..."), QKeySequence(), [this] {
        renderQueue()->show();
        renderQueue()->raise();
    }));
    heading(file, tr("Program"));
    auto* profilesAction = act(tr("Profiles && Home Folders..."), QKeySequence(), [this] { profilesDialog(); });
    profilesAction->setObjectName(QStringLiteral("profiles")); file->addAction(profilesAction);
    file->addAction(act(tr("E&xit"), QKeySequence(QStringLiteral("Alt+F4")), [this] { close(); }));
    // Edit
    QMenu* edit = menuBar()->addMenu(tr("&Edit"));
    heading(edit, tr("History"));
    QAction* undoAct = undo->createUndoAction(this, tr("&Undo"));
    undoAct->setProperty("commandName", tr("Undo")); // (its text names the step)
    undoAct->setShortcut(QKeySequence::Undo);
    QAction* redoAct = undo->createRedoAction(this, tr("&Redo"));
    redoAct->setProperty("commandName", tr("Redo"));
    redoAct->setShortcuts({QKeySequence(QStringLiteral("Ctrl+Y")), QKeySequence(QStringLiteral("Ctrl+Shift+Z"))});
    addAction(undoAct);
    addAction(redoAct);
    edit->addAction(undoAct);
    edit->addAction(redoAct);
    heading(edit, tr("Clipboard"));
    edit->addAction(act(tr("Cu&t"), QKeySequence::Cut, [this] { m_timeline->cutSelection(); }));
    edit->addAction(act(tr("&Copy"), QKeySequence::Copy, [this] { m_timeline->copySelection(); }));
    edit->addAction(act(tr("&Paste"), QKeySequence::Paste, [this] { m_timeline->paste(); }));
    edit->addAction(act(tr("Paste Event &Attributes"), QKeySequence(QStringLiteral("Ctrl+Shift+V")), [this] {
        if (editorActive())
            m_timeline->pasteAttributes(ops::AttrAll);
    }));
    edit->addAction(act(tr("Selectively Paste Event Attributes..."), QKeySequence(), [this] {
        if (editorActive())
            m_timeline->selectivelyPasteAttributes();
    }));
    edit->addAction(act(tr("&Duplicate"), QKeySequence(QStringLiteral("Ctrl+D")), [this] {
        if (editorActive())
            m_timeline->duplicateSelection();
    }));
    edit->addAction(act(tr("&Delete"), QKeySequence::Delete, [this] { m_timeline->deleteSelection(false); }));
    edit->addAction(act(tr("Ripple De&lete"), QKeySequence(QStringLiteral("Ctrl+Del")), [this] { m_timeline->deleteSelection(true); }));
    heading(edit, tr("Events"));
    edit->addAction(act(tr("&Split"), QKeySequence(QStringLiteral("S")), [this] { m_timeline->splitAtCursor(); }));
    // Three-point editing: the files selected in Project Media (their In / Out part) at the cursor.
    auto editAtCursor = [this](bool insert) {
        if (!editorActive())
            return;
        QList<int> ids = m_bin->selectedMediaIds();
        if (m_youtubeBin && m_youtubeBin->isVisible() && !m_youtubeBin->selectedMediaIds().isEmpty())
            ids = m_youtubeBin->selectedMediaIds();
        if (ids.isEmpty()) {
            statusBar()->showMessage(tr("Select files in Project Media first (with Mark In / Out for a part of one)"), 5000);
            return;
        }
        m_timeline->editAtCursor(std::vector<int>(ids.begin(), ids.end()), insert);
    };
    edit->addAction(act(tr("&Insert at Cursor"), QKeySequence(QStringLiteral(",")), [editAtCursor] { editAtCursor(true); }));
    edit->addAction(act(tr("&Overwrite at Cursor"), QKeySequence(QStringLiteral(".")), [editAtCursor] { editAtCursor(false); }));
    edit->addAction(act(tr("Select &All"), QKeySequence::SelectAll, [this] { m_timeline->selectAll(); }));
    edit->addAction(act(tr("&Group Selected Events"), QKeySequence(QStringLiteral("G")), [this] { m_timeline->groupSelection(); }));
    edit->addAction(act(tr("&Ungroup Selected Events"), QKeySequence(QStringLiteral("U")), [this] { m_timeline->ungroupSelection(); }));
    edit->addAction(act(tr("&Mute / Unmute Event"), QKeySequence(), [this] { m_timeline->toggleMuteSelection(); }));
    heading(edit, tr("Nudge and trim"));
    edit->addAction(act(tr("Nudge Left (1 frame)"), QKeySequence(QStringLiteral("Alt+Left")), [this] { m_timeline->nudgeSelection(-1); }));
    edit->addAction(act(tr("Nudge Right (1 frame)"), QKeySequence(QStringLiteral("Alt+Right")), [this] { m_timeline->nudgeSelection(1); }));
    edit->addAction(act(tr("Nudge Left (10 frames)"), QKeySequence(QStringLiteral("Shift+Alt+Left")), [this] { m_timeline->nudgeSelection(-10); }));
    edit->addAction(act(tr("Nudge Right (10 frames)"), QKeySequence(QStringLiteral("Shift+Alt+Right")), [this] { m_timeline->nudgeSelection(10); }));
    edit->addAction(act(tr("Trim Start to Cursor"), QKeySequence(QStringLiteral("Alt+[")), [this] { m_timeline->trimSelectionToCursor(true); }));
    edit->addAction(act(tr("Trim End to Cursor"), QKeySequence(QStringLiteral("Alt+]")), [this] { m_timeline->trimSelectionToCursor(false); }));
    heading(edit, tr("Time selection"));
    edit->addAction(act(tr("Set &In Point"), QKeySequence(Qt::Key_I), [this] {
        if (editorActive())
            m_timeline->setInPoint(currentTime());
    }));
    edit->addAction(act(tr("Set &Out Point"), QKeySequence(Qt::Key_O), [this] {
        if (editorActive())
            m_timeline->setOutPoint(currentTime());
    }));
    heading(edit, tr("Effects and properties"));
    edit->addAction(act(tr("&Event FX..."), QKeySequence(QStringLiteral("Ctrl+E")), [this] {
        if (const int id = m_timeline->firstSelectedClip())
            m_devices->setTarget({FxTarget::Kind::Clip, id});
        else
            statusBar()->showMessage(tr("Select an event first."), 4000);
    }));
    edit->addAction(act(tr("Audio &Master FX..."), QKeySequence(), [this] { m_devices->setTarget({FxTarget::Kind::AudioMaster, 0}); }));
    edit->addAction(act(tr("&Normalize Audio Events"), QKeySequence(), [this] { m_timeline->normalizeSelection(); }));
    edit->addAction(act(tr("Video &Output FX..."), QKeySequence(), [this] { m_devices->setTarget({FxTarget::Kind::Output, 0}); }));
    edit->addAction(act(tr("Event &Pan/Crop..."), QKeySequence(QStringLiteral("Ctrl+Shift+P")), [this] {
        if (const int id = m_timeline->firstSelectedVideoClip())
            m_fxEditor->setTarget({FxTarget::Kind::PanCrop, id});
        else
            statusBar()->showMessage(tr("Select a video event first."), 4000);
    }));
    edit->addAction(act(tr("Event P&roperties..."), QKeySequence(QStringLiteral("Ctrl+Shift+E")), [this] {
        const auto& sel = m_timeline->selection();
        if (sel.empty()) {
            statusBar()->showMessage(tr("Select an event first."), 4000);
            return;
        }
        EventPropertiesDialog dlg(m_project, sel, this);
        if (dlg.exec() == QDialog::Accepted)
            dlg.apply();
    }));

    // View
    QMenu* view = menuBar()->addMenu(tr("&View"));
    heading(view, tr("Timeline zoom"));
    view->addAction(act(tr("Zoom &In"), QKeySequence(Qt::Key_Up), [this] { m_timeline->zoomIn(); }));
    view->addAction(act(tr("Zoom &Out"), QKeySequence(Qt::Key_Down), [this] { m_timeline->zoomOut(); }));
    view->addAction(act(tr("Zoom to &Fit"), QKeySequence(QStringLiteral("Ctrl+0")), [this] { m_timeline->zoomToFit(); }));
    // The look: every theme switches at once and is remembered.
    heading(view, tr("Look"));
    QMenu* themes = view->addMenu(tr("&Theme"));
    themes->setObjectName(QStringLiteral("themeMenu"));
    auto* themeGroup = new QActionGroup(themes);
    for (const theme::Colors& t : theme::themes()) {
        const QLatin1String id(t.id);
        if (id == QLatin1String("classic"))
            heading(themes, tr("Modern"));
        else if (id == QLatin1String("terminal"))
            heading(themes, tr("Retro"));
        else if (id == QLatin1String("ninetyfive"))
            heading(themes, tr("Old desktops"));
        QAction* a = themes->addAction(tr(t.name));
        a->setCheckable(true);
        a->setChecked(&t == &theme::c());
        a->setData(QString::fromLatin1(t.id));
        themeGroup->addAction(a);
        connect(a, &QAction::triggered, this, [id = QString::fromLatin1(t.id)] { theme::apply(*qApp, id); });
    }
    QMenu* textSize = view->addMenu(tr("Text &Size"));
    textSize->setObjectName(QStringLiteral("textSizeMenu"));
    auto* sizeGroup = new QActionGroup(textSize);
    for (const auto& [key, name] : {std::pair{"", QT_TR_NOOP("The Theme's Own")}, std::pair{"small", QT_TR_NOOP("Small")},
                                    std::pair{"normal", QT_TR_NOOP("Normal")}, std::pair{"large", QT_TR_NOOP("Large")}}) {
        QAction* a = textSize->addAction(tr(name));
        a->setCheckable(true);
        a->setChecked(QSettings().value(QStringLiteral("ui/textSize")).toString() == QLatin1String(key));
        sizeGroup->addAction(a);
        connect(a, &QAction::triggered, this, [k = QString::fromLatin1(key)] {
            QSettings().setValue(QStringLiteral("ui/textSize"), k);
            theme::apply(*qApp);
        });
    }
    heading(view, tr("Panels"));
    QMenu* heights = view->addMenu(tr("Track &Height"));
    heights->setObjectName(QStringLiteral("trackHeightMenu"));
    heights->setToolTip(tr("Ctrl + mouse wheel over the track headers makes them taller or shorter"));
    auto* heightGroup = new QActionGroup(heights);
    for (const auto& [percent, name] : {std::pair{55, QT_TR_NOOP("Compact")}, std::pair{100, QT_TR_NOOP("Normal")}, std::pair{150, QT_TR_NOOP("Tall")}}) {
        QAction* a = heights->addAction(tr(name), this, [this, p = percent] { m_timeline->setTrackScale(p); });
        a->setCheckable(true);
        a->setData(percent);
        heightGroup->addAction(a);
    }
    connect(heights, &QMenu::aboutToShow, this, [this, heights] {
        for (QAction* a : heights->actions())
            a->setChecked(a->data().toInt() == m_timeline->trackScale());
    });
    QMenu* layouts = view->addMenu(tr("&Layout"));
    layouts->setObjectName(QStringLiteral("layoutMenu"));
    // Panel sizes (fractions of the window) for a kind of work: the top, the timeline and the bottom panel; the media
    // panel, the preview and the scopes.
    struct Preset {
        const char* name;
        double top, timeline, bottom, media, preview, scopes;
        int trackScale;
        int bottomTab; // (Effects, Properties)
        bool mixer;
    };
    static const Preset presets[] = {
        {QT_TR_NOOP("Edit"), .36, .40, .24, .25, .75, 0, 100, 0, false},
        {QT_TR_NOOP("Colour"), .48, .26, .26, .2, .5, .3, 55, 0, false},
        {QT_TR_NOOP("Audio"), .26, .56, .18, .25, .75, 0, 150, 0, true},
        {QT_TR_NOOP("Animation"), .40, .26, .34, .22, .78, 0, 55, 1, false},
    };
    auto applyLayout = [this](const Preset& p) {
        m_modes->setCurrentIndex(0);
        m_scopesAction->setChecked(p.scopes > 0);
        const auto fit = [](QSplitter* s, std::initializer_list<double> parts) {
            const QList<int> now = s->sizes();
            int total = 0;
            for (int v : now)
                total += v;
            QList<int> sizes;
            for (double f : parts)
                sizes << int(total * f);
            s->setSizes(sizes);
        };
        fit(m_mainSplit, {p.top, p.timeline, p.bottom});
        fit(m_topSplit, {p.media, p.preview, p.scopes});
        m_timeline->setTrackScale(p.trackScale);
        m_bottomTabs->setCurrentIndex(std::min(p.bottomTab, m_bottomTabs->count() - 1));
        if (p.mixer)
            showMixer();
    };
    for (const Preset& p : presets)
        layouts->addAction(tr(p.name), this, [applyLayout, &p] { applyLayout(p); });
    layouts->addSeparator();
    layouts->addAction(tr("Reset"), this, [applyLayout] {
        applyLayout({"", 330. / 960, 360. / 960, 270. / 960, .25, .75, 0, 100, 0, false});
    });
    heading(view, tr("Windows and overlays"));
    view->addAction(act(tr("Audio &Mixer..."), QKeySequence(QStringLiteral("Ctrl+Shift+M")), [this] { showMixer(); }));
    view->addAction(m_scopesAction);
    view->addMenu(m_guidesMenu);
    heading(view, tr("Markers"));
    view->addAction(act(tr("Previous Marker"), QKeySequence(Qt::Key_BracketLeft), [this] {
        if (editorActive()) {
            stopPlayback(false);
            m_timeline->jumpToMarker(-1);
        }
    }));
    view->addAction(act(tr("Next Marker"), QKeySequence(Qt::Key_BracketRight), [this] {
        if (editorActive()) {
            stopPlayback(false);
            m_timeline->jumpToMarker(1);
        }
    }));
    view->addAction(act(tr("Previous Hit (kick or snare)"), QKeySequence(QStringLiteral("Shift+[")), [this] {
        if (editorActive()) {
            stopPlayback(false);
            m_timeline->jumpToHit(-1);
        }
    }));
    view->addAction(act(tr("Next Hit (kick or snare)"), QKeySequence(QStringLiteral("Shift+]")), [this] {
        if (editorActive()) {
            stopPlayback(false);
            m_timeline->jumpToHit(1);
        }
    }));
    heading(view, tr("Shuttle"));
    view->addAction(act(tr("Shuttle Backward (press again: faster)"), QKeySequence(Qt::Key_J), [this] { shuttle(-1); }));
    view->addAction(act(tr("Pause"), QKeySequence(Qt::Key_K), [this] { shuttle(0); }));
    view->addAction(act(tr("Shuttle Forward (press again: faster)"), QKeySequence(Qt::Key_L), [this] { shuttle(1); }));

    // Insert
    QMenu* insert = menuBar()->addMenu(tr("&Insert"));
    heading(insert, tr("Tracks"));
    insert->addAction(act(tr("&Video Track"), QKeySequence(QStringLiteral("Ctrl+Shift+Q")),
                          [this] { m_timeline->insertTrack(TrackType::Video); }));
    insert->addAction(act(tr("&Audio Track"), QKeySequence(QStringLiteral("Ctrl+Q")),
                          [this] { m_timeline->insertTrack(TrackType::Audio); }));
    heading(insert, tr("Envelopes"));
    insert->addAction(act(tr("&Volume Envelope (or Composite Level for video)"), QKeySequence(QStringLiteral("V")),
                          [this] { m_timeline->toggleEnvelope(EnvelopeKind::Volume); }));
    insert->addAction(act(tr("&Pan Envelope"), QKeySequence(QStringLiteral("P")), [this] { m_timeline->toggleEnvelope(EnvelopeKind::Pan); }));
    insert->addAction(act(tr("Velocity Envelope (&Speed Ramp)"), QKeySequence(QStringLiteral("Shift+V")),
                          [this] { m_timeline->toggleVelocityEnvelope(); }));
    heading(insert, tr("Markers"));
    insert->addAction(act(tr("&Marker (at the cursor, or where playback is)"), QKeySequence(Qt::Key_M), [this] {
        if (!editorActive())
            return;
        const TimeUs t = currentTime();
        m_timeline->addMarker(t);
        statusBar()->showMessage(tr("Marker at %1").arg(formatTimecode(t, m_project->settings().fps)), 2500);
    }));
    insert->addAction(act(tr("&Region (from the time selection)"), QKeySequence(Qt::Key_R), [this] {
        if (editorActive())
            m_timeline->addRegionFromSelection();
    }));
    heading(insert, tr("Time"));
    insert->addAction(act(tr("Insert &Time at the Cursor..."), QKeySequence(), [this] {
        if (editorActive())
            insertTime();
    }));
    insert->addAction(act(tr("&Freeze Frame (2 s at the cursor)"), QKeySequence(QStringLiteral("Shift+F")), [this] {
        if (!editorActive())
            return;
        stopPlayback(false);
        if (m_timeline->insertFreezeFrame(2 * kUsPerSecond))
            statusBar()->showMessage(tr("Freeze frame added: trim its end to change how long it holds."), 5000);
    }));
    insert->addAction(act(tr("Freeze Frame in &Place (2 s over what follows)"), QKeySequence(QStringLiteral("Alt+Shift+F")), [this] {
        if (!editorActive())
            return;
        stopPlayback(false);
        if (m_timeline->insertFreezeFrame(2 * kUsPerSecond, true))
            statusBar()->showMessage(tr("Freeze frame added in place: the picture holds for 2 s, the sound and everything after stay put."), 5000);
    }));
    heading(insert, tr("Titles and colour"));
    auto insertGenerated = [this](const char* preset) {
        stopPlayback(false);
        if (const int id = m_timeline->insertGeneratorAtCursor(QString::fromLatin1(preset)))
            m_fxEditor->setTarget({FxTarget::Kind::Generator, id});
    };
    insert->addAction(act(tr("&Text / Title"), QKeySequence(QStringLiteral("Ctrl+T")), [insertGenerated] { insertGenerated("title"); }));
    insert->addAction(act(tr("&Lower Third"), QKeySequence(), [insertGenerated] { insertGenerated("lower_third"); }));
    insert->addAction(act(tr("&Credits Roll"), QKeySequence(), [insertGenerated] { insertGenerated("credits"); }));
    insert->addAction(act(tr("&Solid Colour"), QKeySequence(), [insertGenerated] { insertGenerated("solid_black"); }));
    heading(insert, tr("Graphics and adjustment"));
    insert->addAction(act(tr("Graphics Overlay"), QKeySequence(), [insertGenerated] { insertGenerated("graphics_broadcast"); }));
    insert->addAction(act(tr("Animation"), QKeySequence(), [insertGenerated] { insertGenerated("animation_blank"); }));
    insert->addAction(act(tr("Audio Waveform Graphic"), QKeySequence(), [insertGenerated] { insertGenerated("audio_waveform"); }));
    insert->addAction(act(tr("Adjustment &Layer"), QKeySequence(), [this] {
        stopPlayback(false);
        if (const int id = m_timeline->insertGeneratorAtCursor(QStringLiteral("adjustment"))) {
            // (its effects are what it is: the Effects tab, with the event's chain)
            m_devices->setTarget({FxTarget::Kind::Clip, id});
            m_bottomTabs->setCurrentWidget(m_devices);
            statusBar()->showMessage(tr("Adjustment layer: add effects to it (Effects tab, or drag them on); they change everything below it while it lasts."), 8000);
        }
    }));

    // Tools
    QMenu* tools = menuBar()->addMenu(tr("&Tools"));
    heading(tools, tr("Editing"));
    tools->addAction(act(tr("&Split Selected Events at Markers"), QKeySequence(), [this] {
        if (editorActive())
            splitAtMarkers();
    }));
    tools->addAction(act(tr("Split Selected Events at Scene &Changes..."), QKeySequence(), [this] {
        if (editorActive())
            splitAtSceneChanges();
    }));
    tools->addAction(act(tr("Match &Colour to the Cursor Frame"), QKeySequence(), [this] {
        if (editorActive())
            matchColour();
    }));
    tools->addAction(act(tr("&Auto Colour"), QKeySequence(), [this] {
        if (editorActive())
            autoColour();
    }));
    tools->addAction(act(tr("Get Screen &Shaders (RetroArch's)..."), QKeySequence(), [this] { getScreenShaders(); }));
    tools->addAction(act(tr("Spectrogram of the Selected Audio Event..."), QKeySequence(), [this] {
        if (!editorActive())
            return;
        const Timeline& tl = m_project->timeline();
        for (int id : m_timeline->selection()) {
            int ti = -1;
            if (tl.findClip(id, &ti) && tl.tracks[size_t(ti)].type == TrackType::Audio) {
                showSpectrogram(id);
                return;
            }
        }
        statusBar()->showMessage(tr("Select an audio event first"), 4000);
    }));
    tools->addAction(act(tr("Sound from a &Picture..."), QKeySequence(), [this] {
        if (editorActive())
            soundFromPicture();
    }));
    tools->addAction(act(tr("&Making-of Replay..."), QKeySequence(), [this] {
        if (editorActive())
            makingOfReplay();
    }));
    tools->addAction(act(tr("Render Selection to &New Track"), QKeySequence(), [this] {
        if (editorActive())
            renderInPlace();
    }));
    tools->addAction(act(tr("S&ync Selected Events by Audio"), QKeySequence(), [this] {
        if (editorActive())
            syncByAudio();
    }));
    QMenu* multicamMenu = tools->addMenu(tr("&Multicam"));
    multicamMenu->addAction(act(tr("&Make Multicam from Selected Events"), QKeySequence(), [this] {
        if (editorActive())
            makeMulticam();
    }));
    multicamMenu->addAction(act(tr("Show &Angles"), QKeySequence(), [this] { showMulticam(); }));
    tools->addAction(act(tr("&Remove Silences..."), QKeySequence(), [this] {
        if (editorActive())
            removeSilences();
    }));
    tools->addAction(act(tr("Edit by &Transcript..."), QKeySequence(), [this] {
        if (editorActive())
            editByTranscript();
    }));
    tools->addAction(act(tr("Auto Re&frame for Vertical..."), QKeySequence(), [this] {
        if (editorActive())
            autoReframe();
    }));
    tools->addAction(act(tr("Director's Dice..."),QKeySequence(),[this]{if(editorActive())directorsDice();}));
    heading(tools, tr("Music and beats"));
    tools->addAction(act(tr("Detect &Beats (Markers)..."), QKeySequence(QStringLiteral("Ctrl+B")), [this] {
        if (editorActive())
            detectBeats();
    }));
    tools->addAction(act(tr("Find &Hits (Kick, Snare, Hi-Hat)"), QKeySequence(), [this] {
        if (editorActive())
            findHits();
    }));
    tools->addAction(act(tr("Clear Hits"), QKeySequence(), [this] {
        if (editorActive() && !m_project->timeline().hits.empty()) {
            Timeline tl = m_project->timeline();
            tl.hits = {};
            m_project->applyEdit(tl, tr("Clear Hits"));
        }
    }));
    // (the project's: the hits used on the tempo map's 16ths and triplets where they're close)
    QAction* hitsOnBeat = tools->addAction(tr("Hits on the Beat"));
    hitsOnBeat->setObjectName(QStringLiteral("hitsOnBeat"));
    hitsOnBeat->setCheckable(true);
    hitsOnBeat->setToolTip(tr("Hits within 35 ms of the grid snap onto it; off: exactly where heard"));
    connect(hitsOnBeat, &QAction::triggered, this, [this](bool on) {
        if (editorActive())
            m_timeline->setHitsOnBeat(on);
    });
    connect(tools, &QMenu::aboutToShow, this, [this, hitsOnBeat] {
        hitsOnBeat->setChecked(m_project->timeline().hits.onBeat);
        hitsOnBeat->setEnabled(!m_project->timeline().hits.empty() && m_project->timeline().tempo.active());
    });
    tools->addAction(act(tr("Make Beat &Montage..."), QKeySequence(), [this] {
        if (editorActive())
            beatMontage();
    }));
    heading(tools, tr("Voices and captions"));
    tools->addAction(act(tr("Narration Studio..."),QKeySequence(),[this]{if(editorActive())narrationStudio();}));
    tools->addAction(act(tr("Record &Voice-Over..."), QKeySequence(), [this] {
        if (editorActive())
            recordVoiceOver();
    }));
    QMenu* captionsMenu = tools->addMenu(tr("&Captions"));
    captionsMenu->addAction(act(tr("&Auto Captions (Speech to Text)..."), QKeySequence(QStringLiteral("Ctrl+Shift+T")), [this] {
        if (editorActive())
            autoCaptions();
    }));
    captionsMenu->addAction(act(tr("&Import Subtitles (SRT / VTT)..."), QKeySequence(), [this] { importSubtitles(); }));
    captionsMenu->addAction(act(tr("&Export Subtitles (SRT / VTT)..."), QKeySequence(), [this] { exportSubtitles(); }));
    auto* voiceAction = act(tr("Generate &Voice from Captions..."), QKeySequence(), [this] { if (editorActive()) generateVoice(); });
    voiceAction->setObjectName(QStringLiteral("generateVoice"));
    captionsMenu->addAction(voiceAction);
    auto* dialogueAction = act(tr("Generate &Dialogue from a Script..."), QKeySequence(), [this] { if (editorActive()) generateDialogue(); });
    dialogueAction->setObjectName(QStringLiteral("generateDialogue"));
    // The animation Director's Make voices: this dialog, with its lines.
    DirectorView::setVoiceMaker([this](QWidget* over, const QString& lines, double start) { return generateDialogue(lines, start, over); });
    captionsMenu->addAction(dialogueAction);
    heading(tools, tr("Effects"));
    auto* builderAction = act(tr("Effect &Builder (Node Graph)..."), QKeySequence(), [this] { effectBuilder(); });
    builderAction->setObjectName(QStringLiteral("effectBuilder"));
    builderAction->setToolTip(tr("Make your own video effect by wiring nodes together, with the result live as you go"));
    tools->addAction(builderAction);
    QMenu* userEffectsMenu = tools->addMenu(tr("Edit User Effect"));
    userEffectsMenu->setProperty("rebuilt", true);
    connect(userEffectsMenu, &QMenu::aboutToShow, this, [this, userEffectsMenu] {
        userEffectsMenu->clear();
        const QDir dir(nodes::userEffectsFolder());
        for (const QFileInfo& fi : dir.entryInfoList({QStringLiteral("*.mvpfx")}, QDir::Files, QDir::Name))
            userEffectsMenu->addAction(fi.completeBaseName(), this, [this, path = fi.absoluteFilePath()] { effectBuilder(path); });
        if (userEffectsMenu->isEmpty())
            userEffectsMenu->addAction(tr("(none yet)"))->setEnabled(false);
        // The examples that come with the program: open one to see how it's made, or start from it.
        QMenu* examples = userEffectsMenu->addMenu(tr("Examples"));
        // (their folders as menus: Broken VGS > Analogue Circuit Emu, as in the effect menus)
        std::function<void(QMenu*, const QString&)> addFolder = [&](QMenu* menu, const QString& folder) {
            for (const QFileInfo& sub : QDir(folder).entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name))
                addFolder(menu->addMenu(QString(sub.fileName()).replace(QLatin1Char('&'), QStringLiteral("&&"))), sub.absoluteFilePath());
            for (const QFileInfo& fi : QDir(folder).entryInfoList({QStringLiteral("*.mvpfx")}, QDir::Files, QDir::Name))
                menu->addAction(fi.completeBaseName(), this, [this, path = fi.absoluteFilePath()] { effectBuilder(path); });
        };
        addFolder(examples, nodes::examplesFolder());
        examples->setEnabled(!examples->isEmpty());
        userEffectsMenu->addSeparator();
        userEffectsMenu->addAction(tr("Open the Folder"), this, [] {
            QDir().mkpath(nodes::userEffectsFolder());
            QDesktopServices::openUrl(QUrl::fromLocalFile(nodes::userEffectsFolder()));
        });
    });
    heading(tools, tr("Sequences"));
    tools->addAction(act(tr("Create Compound Sequence..."),QKeySequence("Ctrl+Shift+G"),[this]{if(editorActive())createCompound();}));
    tools->addAction(act(tr("Edit Compound Sequence..."),QKeySequence(),[this]{if(editorActive())editCompound();}));
    tools->addAction(act(tr("Unpack Compound Sequence"),QKeySequence(),[this]{if(editorActive())unpackCompound();}));
    heading(tools, tr("Finishing and publishing"));
    auto* finishingAction = act(tr("Audio &Finishing..."), QKeySequence(), [this] {
        if (editorActive()) { stopPlayback(false); showAudioFinishing(this, m_project); }
    });
    finishingAction->setObjectName(QStringLiteral("audioFinishing"));
    tools->addAction(finishingAction);
    QMenu* youtube = tools->addMenu(tr("&YouTube"));
    youtube->addAction(act(tr("&Chapters for the Description..."), QKeySequence(), [this] { if (editorActive()) youtubeChapters(); }));
    youtube->addAction(act(tr("&Thumbnail from the Cursor Frame..."), QKeySequence(), [this] { if (editorActive()) youtubeThumbnail(); }));
    heading(tools, tr("Proxies"));
    tools->addAction(act(tr("Create &Proxies for Heavy Files"), QKeySequence(), [this] {
        QList<int> all;
        for (const auto& [id, m] : m_project->media())
            all << id;
        createProxies(all, true);
    }));
    tools->addAction(act(tr("Create Proxies for Selected Media"), QKeySequence(), [this] { createProxies(m_bin->selectedMediaIds(), false); }));
    QMenu* proxySize = tools->addMenu(tr("Proxy Size"));
    auto* sizes = new QActionGroup(proxySize);
    for (int lines : {360, 540, 720}) {
        QAction* a = proxySize->addAction(tr("%1p").arg(lines));
        a->setCheckable(true);
        a->setChecked(ProxyQueue::height() == lines);
        sizes->addAction(a);
        connect(a, &QAction::triggered, this, [lines] { ProxyQueue::setHeight(lines); });
    }
    QAction* autoProxy = tools->addAction(tr("Make Proxies on Import (heavy files)"));
    autoProxy->setCheckable(true);
    autoProxy->setChecked(QSettings().value(QStringLiteral("proxy/auto"), true).toBool());
    autoProxy->setToolTip(tr("4K, HEVC, AV1, ProRes and 10-bit files get a proxy in the background when imported"));
    connect(autoProxy, &QAction::toggled, this, [](bool on) { QSettings().setValue(QStringLiteral("proxy/auto"), on); });
    tools->addAction(act(tr("Delete All Proxies..."), QKeySequence(), [this] {
        const qint64 bytes = proxy::totalBytes();
        if (QMessageBox::question(this, tr("Delete All Proxies"),
                                  tr("Delete every proxy in the cache (%1 MB)? They can be made again.").arg(bytes / (1024 * 1024)))
            != QMessageBox::Yes)
            return;
        m_proxies->cancelAll();
        const int n = proxy::removeAll();
        statusBar()->showMessage(tr("Deleted %1 proxies").arg(n), 4000);
        m_bin->refreshIcons();
        refreshPreview();
    }));
    {
        auto* cleanUp = act(tr("Clean Up Disk Space..."), QKeySequence(), [this] {
            showCleanUp(this, m_engine->preRenderStore().dir(), [this] { m_engine->preRenderStore().clear(); });
        });
        cleanUp->setObjectName(QStringLiteral("cleanUpDiskSpace"));
        cleanUp->setToolTip(tr("Old AI engines, download and preview caches, thumbnails, proxies and crash reports: their sizes, to take away"));
        tools->addAction(cleanUp);
    }
#ifdef _WIN32
    heading(tools, tr("AI"));
    auto* aiAction = act(tr("AI Components..."), QKeySequence(), [this] { aiComponents(); });
    aiAction->setObjectName(QStringLiteral("aiComponents"));
    tools->addAction(aiAction);
#endif
    heading(tools, tr("Plugins"));
    QMenu* pluginsMenu = tools->addMenu(tr("Plu&gins"));
    pluginsMenu->setObjectName(QStringLiteral("pluginsMenu"));
    pluginsMenu->setToolTipsVisible(true); // (each command's plugin, version and author)
    pluginsMenu->setProperty("rebuilt", true);
    connect(pluginsMenu, &QMenu::aboutToShow, this, [this, pluginsMenu] { fillPluginsMenu(pluginsMenu); });
    fillPluginsMenu(pluginsMenu); // (filled now too, for the shortcuts list and tests)

    // Commands that need a selection are greyed out while their menu is open when there is none, the reason as their
    // tooltip (and back to normal when it closes, so their shortcuts still say what they need in the status bar).
    {
        auto selected = [this](bool (*fits)(TrackType)) {
            const Timeline& tl = m_project->timeline();
            for (int id : m_timeline->selection()) {
                int ti = -1;
                if (tl.findClip(id, &ti) && fits(tl.tracks[size_t(ti)].type))
                    return true;
            }
            return false;
        };
        auto anyEvent = [](TrackType) { return true; };
        auto video = [](TrackType t) { return t != TrackType::Audio; };
        auto audio = [](TrackType t) { return t == TrackType::Audio; };
        const QString needEvent = tr("Select an event on the timeline first"), needVideo = tr("Select a video event on the timeline first"),
                      needAudio = tr("Select an audio event on the timeline first");
        const std::vector<std::pair<QString, std::function<QString()>>> rules = {
            {tr("&Insert at Cursor"), [this] {
                 return m_bin->selectedMediaIds().isEmpty() && !(m_youtubeBin && m_youtubeBin->isVisible() && !m_youtubeBin->selectedMediaIds().isEmpty())
                            ? tr("Select files in Project Media first") : QString(); }},
            {tr("&Overwrite at Cursor"), [this] {
                 return m_bin->selectedMediaIds().isEmpty() && !(m_youtubeBin && m_youtubeBin->isVisible() && !m_youtubeBin->selectedMediaIds().isEmpty())
                            ? tr("Select files in Project Media first") : QString(); }},
            {tr("&Group Selected Events"), [=] { return m_timeline->selection().size() < 2 ? tr("Select two or more events first") : QString(); }},
            {tr("&Ungroup Selected Events"), [=] { return selected(anyEvent) ? QString() : needEvent; }},
            {tr("&Mute / Unmute Event"), [=] { return selected(anyEvent) ? QString() : needEvent; }},
            {tr("Nudge Left (1 frame)"), [=] { return selected(anyEvent) ? QString() : needEvent; }},
            {tr("Nudge Right (1 frame)"), [=] { return selected(anyEvent) ? QString() : needEvent; }},
            {tr("Nudge Left (10 frames)"), [=] { return selected(anyEvent) ? QString() : needEvent; }},
            {tr("Nudge Right (10 frames)"), [=] { return selected(anyEvent) ? QString() : needEvent; }},
            {tr("Trim Start to Cursor"), [=] { return selected(anyEvent) ? QString() : needEvent; }},
            {tr("Trim End to Cursor"), [=] { return selected(anyEvent) ? QString() : needEvent; }},
            {tr("&Event FX..."), [=] { return selected(anyEvent) ? QString() : needEvent; }},
            {tr("&Normalize Audio Events"), [=] { return selected(audio) ? QString() : needAudio; }},
            {tr("Event &Pan/Crop..."), [=] { return selected(video) ? QString() : needVideo; }},
            {tr("Event P&roperties..."), [=] { return selected(anyEvent) ? QString() : needEvent; }},
            {tr("&Split Selected Events at Markers"), [=] { return selected(anyEvent) ? QString() : needEvent; }},
            {tr("Split Selected Events at Scene &Changes..."), [=] { return selected(video) ? QString() : needVideo; }},
            {tr("Match &Colour to the Cursor Frame"), [=] { return selected(video) ? QString() : needVideo; }},
            {tr("&Auto Colour"), [=] { return selected(video) ? QString() : needVideo; }},
            {tr("Spectrogram of the Selected Audio Event..."), [=] { return selected(audio) ? QString() : needAudio; }},
            {tr("Auto Re&frame for Vertical..."), [=] { return selected(video) ? QString() : needVideo; }},
            {tr("S&ync Selected Events by Audio"), [=] { return m_timeline->selection().size() < 2 ? tr("Select two or more events first") : QString(); }},
            {tr("&Make Multicam from Selected Events"), [=] { return m_timeline->selection().size() < 2 ? tr("Select two or more video events first") : QString(); }},
            {tr("Render Selection to &New Track"), [=] {
                 return selected(anyEvent) || m_timeline->hasRegion() ? QString() : tr("Make a time selection or select events first"); }},
            {tr("Create Proxies for Selected Media"), [this] { return m_bin->selectedMediaIds().isEmpty() ? tr("Select files in Project Media first") : QString(); }},
        };
        std::function<void(QMenu*)> watch = [&](QMenu* menu) {
            std::vector<std::pair<QAction*, std::function<QString()>>> mine;
            for (QAction* a : menu->actions()) {
                if (a->menu())
                    watch(a->menu());
                for (const auto& [text, why] : rules)
                    if (a->text() == text)
                        mine.emplace_back(a, why);
            }
            if (mine.empty())
                return;
            menu->setToolTipsVisible(true);
            connect(menu, &QMenu::aboutToShow, menu, [mine] {
                for (const auto& [a, why] : mine) {
                    if (!a->property("usualTip").isValid())
                        a->setProperty("usualTip", a->toolTip());
                    const QString reason = why();
                    a->setEnabled(reason.isEmpty());
                    a->setToolTip(reason.isEmpty() ? a->property("usualTip").toString() : reason);
                }
            });
            connect(menu, &QMenu::aboutToHide, menu, [mine] {
                for (const auto& [a, why] : mine) {
                    a->setEnabled(true);
                    a->setToolTip(a->property("usualTip").toString());
                }
            });
        };
        watch(edit);
        watch(tools);
    }

    // Options
    QMenu* options = menuBar()->addMenu(tr("&Options"));
    m_mcp = new McpServer(this, this);
    refreshPluginTabs(); // (after the server: a canvas tab's script calls its commands as it starts)
    QAction* aiControl = options->addAction(tr("Allow AI Control (MCP)"));
    aiControl->setObjectName(QStringLiteral("aiControlToggle"));
    aiControl->setCheckable(true);
    aiControl->setToolTip(tr("Let an AI assistant (Claude Code, Claude Desktop, any MCP client) on this computer edit the project and play the Live tab"));
    connect(aiControl, &QAction::toggled, this, [this](bool on) {
        QSettings().setValue(QStringLiteral("mcp/enabled"), on);
        setAiControl(on);
    });
    QAction* aiSetup = options->addAction(tr("AI Control Setup..."), this, &MainWindow::showAiControlSetup);
    QMenu* liveLayout = options->addMenu(tr("Live Tab Layout"));
    auto* liveLayouts = new QActionGroup(liveLayout);
    for (int i = 0; i < LiveView::kLayoutCount; ++i) {
        QAction* a = liveLayout->addAction(LiveView::layoutName(i));
        a->setCheckable(true);
        a->setChecked(m_live && m_live->layoutMode() == i);
        liveLayouts->addAction(a);
        connect(a, &QAction::triggered, this, [this, i] { m_live->setLayoutMode(i); });
        connect(m_live, &LiveView::layoutChanged, a, [a, i](int layout) { a->setChecked(layout == i); });
    }
    connect(m_mcp, &McpServer::activity, this, [this](const QString& tool) {
        statusBar()->showMessage(tr("AI: %1").arg(tool), 3000);
    });
    aiControl->setChecked(QSettings().value(QStringLiteral("mcp/enabled"), false).toBool());
    m_snapAction = act(tr("Enable &Snapping"), QKeySequence(Qt::Key_F8), [this](bool on) { m_timeline->setSnapping(on); });
    m_snapAction->setCheckable(true);
    m_snapAction->setChecked(true);
    options->addAction(m_snapAction);
    // The project's tempo map on or off. On: it has one (120 BPM from the start if it had none), its lane shows, the ruler
    // counts bars and beats and the grid and snapping follow it. Off: it's kept for next time, but none of that.
    m_tempoAction = new QAction(tr("Enable &Tempo Map"), this);
    m_tempoAction->setObjectName(QStringLiteral("tempoEnabled"));
    m_tempoAction->setCheckable(true);
    m_tempoAction->setToolTip(tr("Use a tempo map: bars and beats on the ruler, and a beat grid to snap to"));
    connect(m_tempoAction, &QAction::triggered, this, [this](bool on) {
        Timeline tl = m_project->timeline();
        if (tl.tempo.active() == on)
            return;
        tl.tempo.off = !on;
        if (on && tl.tempo.empty())
            tl.tempo.points.push_back({0, 120, false});
        m_project->applyEdit(tl, on ? tr("Tempo Map On") : tr("Tempo Map Off"));
    });
    addAction(m_tempoAction);
    options->addAction(m_tempoAction);
    QAction* shortcuts = options->addAction(tr("&Keyboard Shortcuts..."), this, [this] {
        ShortcutsDialog dlg(ShortcutsDialog::commands(this), this);
        dlg.exec();
        showShortcutsInTips(this);
    });
    // Automatic crossfades on overlaps (off: an edit cuts what it lands on).
    QAction* crossfades = options->addAction(tr("Automatic &Crossfades"));
    crossfades->setObjectName(QStringLiteral("autoCrossfades"));
    crossfades->setCheckable(true);
    crossfades->setToolTip(tr("Events overlapping on a track crossfade; off, an event moved, trimmed or placed over another cuts it"));
    connect(crossfades, &QAction::toggled, this, [this](bool on) {
        m_timeline->setAutoCrossfade(on);
        QSettings().setValue(QStringLiteral("edit/autoCrossfade"), on);
    });
    crossfades->setChecked(QSettings().value(QStringLiteral("edit/autoCrossfade"), true).toBool());
    m_timeline->setAutoCrossfade(crossfades->isChecked());
    // The grid events snap to.
    QMenu* gridMenu = options->addMenu(tr("&Grid"));
    auto* grids = new QActionGroup(gridMenu);
    const std::pair<TimelineWidget::Grid, QString> gridKinds[] = {
        {TimelineWidget::Grid::Off, tr("Off")}, {TimelineWidget::Grid::Frames, tr("Frames")},
        {TimelineWidget::Grid::HalfSeconds, tr("Half Seconds")}, {TimelineWidget::Grid::Seconds, tr("Seconds")},
        {TimelineWidget::Grid::Beats, tr("Beats (bars brighter)")}};
    const int savedGrid = QSettings().value(QStringLiteral("edit/grid"), 0).toInt();
    for (const auto& [kind, label] : gridKinds) {
        QAction* a = gridMenu->addAction(label);
        a->setCheckable(true);
        a->setChecked(int(kind) == savedGrid);
        grids->addAction(a);
        connect(a, &QAction::triggered, this, [this, kind] {
            m_timeline->setGrid(kind);
            QSettings().setValue(QStringLiteral("edit/grid"), int(kind));
        });
    }
    gridMenu->addSeparator();
    QAction* rulerLines = gridMenu->addAction(tr("Faint Lines at the Ruler Marks (grid off)"));
    rulerLines->setObjectName(QStringLiteral("rulerLines"));
    rulerLines->setCheckable(true);
    rulerLines->setChecked(QSettings().value(QStringLiteral("edit/rulerLines"), true).toBool());
    m_timeline->setRulerLines(rulerLines->isChecked());
    connect(rulerLines, &QAction::toggled, this, [this](bool on) {
        m_timeline->setRulerLines(on);
        QSettings().setValue(QStringLiteral("edit/rulerLines"), on);
    });
    // The tempo map: a pulse that can change (and ramp) over the edit, which the ruler, the beat grid and snapping follow.
    QMenu* tempoMenu = gridMenu->addMenu(tr("&Tempo Map"));
    tempoMenu->setObjectName(QStringLiteral("tempoMenu"));
    // The lane and the Enable Tempo Map button follow the project.
    auto syncTempo = [this] {
        const bool on = m_project->timeline().tempo.active();
        m_tempoLane->setVisible(on);
        m_tempoAction->setChecked(on);
    };
    connect(m_project, &Project::changed, this, syncTempo);
    syncTempo();
    QAction* bars = tempoMenu->addAction(tr("Ruler in Bars and Beats"));
    bars->setCheckable(true);
    bars->setChecked(QSettings().value(QStringLiteral("edit/rulerBars"), true).toBool());
    m_timeline->setRulerBars(bars->isChecked());
    connect(bars, &QAction::toggled, this, [this](bool on) {
        m_timeline->setRulerBars(on);
        QSettings().setValue(QStringLiteral("edit/rulerBars"), on);
    });
    // (the project's: each event keeps its beats when the tempo changes)
    QAction* follow = tempoMenu->addAction(tr("Events Follow Tempo Changes"));
    follow->setObjectName(QStringLiteral("tempoFollow"));
    follow->setCheckable(true);
    connect(follow, &QAction::triggered, this, [this](bool on) {
        Timeline tl = m_project->timeline();
        if (tl.tempo.follow != on) {
            tl.tempo.follow = on;
            m_project->applyEdit(tl, on ? tr("Events Follow the Tempo") : tr("Events Stay in Time"));
        }
    });
    connect(tempoMenu, &QMenu::aboutToShow, this, [this, follow] {
        follow->setChecked(m_project->timeline().tempo.follow);
        follow->setEnabled(m_project->timeline().tempo.active());
    });
    tempoMenu->addSeparator();
    // (a tempo map made: events snap to its beats; it's on, so its lane shows)
    auto tempoMade = [this, grids] {
        m_timeline->setGrid(TimelineWidget::Grid::Beats);
        QSettings().setValue(QStringLiteral("edit/grid"), int(TimelineWidget::Grid::Beats));
        grids->actions().value(int(TimelineWidget::Grid::Beats))->setChecked(true);
    };
    tempoMenu->addAction(tr("Set Tempo..."), this, [this, tempoMade] {
        if (setTempoDialog())
            tempoMade();
    });
    tempoMenu->addAction(tr("Tempo From the Music..."), this, [this, tempoMade] {
        if (tempoFromMusic())
            tempoMade();
    });
    connect(m_timeline, &TimelineWidget::tempoFromEventRequested, this, [this, tempoMade](int clipId) {
        if (tempoFromMusic(clipId))
            tempoMade();
    });
    QAction* barHere = tempoMenu->addAction(tr("A Bar Starts at the Cursor (Its Downbeat)"), this, [this] {
        Timeline tl = m_project->timeline();
        if (tl.tempo.active() && tl.tempo.barStartsAt(m_timeline->cursorTime()))
            m_project->applyEdit(tl, tr("A Bar Starts Here"));
        else
            statusBar()->showMessage(tl.tempo.active() ? tr("The beat at the cursor is already the 1 of a bar") : tr("The tempo map is off (Enable Tempo Map)"), 4000);
    });
    barHere->setObjectName(QStringLiteral("barStartsAtCursor"));
    barHere->setToolTip(tr("The tempo map's bars counted from the cursor: the beat nearest it is a 1. The beats and the tempo don't move"));
    // Half or double time: the same beats counted the other way (the music doesn't change, so nothing moves).
    for (const auto& [name, factor] : {std::pair{tr("Double the Tempo (Count in Double Time)"), 2.0}, std::pair{tr("Halve the Tempo (Count in Half Time)"), 0.5}})
        tempoMenu->addAction(name, this, [this, factor] {
            Timeline tl = m_project->timeline();
            if (tl.tempo.empty())
                return;
            for (TempoPoint& p : tl.tempo.points)
                p.bpm = std::clamp(p.bpm * factor, 20.0, 400.0);
            tl.tempo.tidy();
            m_project->applyEdit(tl, factor > 1 ? tr("Double the Tempo") : tr("Halve the Tempo"));
            statusBar()->showMessage(tr("Tempo map: %1 BPM to start").arg(tl.tempo.points.front().bpm, 0, 'f', 1), 4000);
        });
    tempoMenu->addAction(tr("Clear Tempo Changes (Keep the First)"), this, [this] {
        Timeline tl = m_project->timeline();
        if (tl.tempo.points.size() > 1 || (!tl.tempo.empty() && tl.tempo.points.front().ramp)) {
            const TempoMap before = tl.tempo;
            tl.tempo.points.resize(1);
            tl.tempo.points.front().ramp = false;
            if (tl.tempo.follow)
                ops::followTempo(tl, before, [this](int id) { return m_project->mediaLength(id); });
            m_project->applyEdit(tl, tr("Clear Tempo Changes"));
        }
    });
    tempoMenu->addAction(tr("Remove the Tempo Map"), this, [this] {
        Timeline tl = m_project->timeline();
        if (!tl.tempo.empty()) {
            tl.tempo = {};
            m_project->applyEdit(tl, tr("Remove Tempo Map"));
        }
    });
    gridMenu->addAction(tr("Beat Grid Tempo (Without a Tempo Map)..."), this, [this] {
        QDialog dlg(this);
        dlg.setWindowTitle(tr("Beat Grid"));
        auto* form = new QFormLayout(&dlg);
        auto* bpm = new QDoubleSpinBox;
        bpm->setRange(20, 400);
        bpm->setDecimals(2);
        bpm->setValue(m_timeline->gridBpm());
        auto* first = new QDoubleSpinBox;
        first->setRange(0, 3600);
        first->setDecimals(3);
        first->setSuffix(tr(" s"));
        first->setValue(double(m_timeline->gridOffset()) / kUsPerSecond);
        form->addRow(tr("Tempo (BPM)"), bpm);
        form->addRow(tr("A beat at"), first);
        auto* note = new QLabel(tr("Tools > Detect Beats sets these from the music on the timeline."));
        theme::style(note, QStringLiteral("color: @dim;"));
        form->addRow(note);
        auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
        help::addButton(buttons, QStringLiteral("editing.md#snapping-and-the-grid"));
        form->addRow(buttons);
        connect(buttons, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
        connect(buttons, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
        if (dlg.exec() != QDialog::Accepted)
            return;
        m_timeline->setGridTempo(bpm->value(), TimeUs(first->value() * kUsPerSecond));
        QSettings().setValue(QStringLiteral("edit/gridBpm"), m_timeline->gridBpm());
        QSettings().setValue(QStringLiteral("edit/gridOffset"), double(m_timeline->gridOffset()));
    });
    m_timeline->setGridTempo(QSettings().value(QStringLiteral("edit/gridBpm"), 120.0).toDouble(),
                             TimeUs(QSettings().value(QStringLiteral("edit/gridOffset"), 0.0).toDouble()));
    m_timeline->setGrid(TimelineWidget::Grid(std::clamp(savedGrid, 0, 4)));
    m_loopAction = act(tr("&Loop Playback"), QKeySequence(QStringLiteral("Q")), [] {});
    m_loopAction->setCheckable(true);
    m_timeline->setLoopAction(m_loopAction);
    options->addAction(m_loopAction);
    // Pre-rendering heavy stretches in the background, and the frames it kept.
    QAction* preRender = options->addAction(tr("&Pre-render Heavy Parts in the Background"));
    preRender->setObjectName(QStringLiteral("preRender"));
    preRender->setCheckable(true);
    preRender->setToolTip(tr("When stopped, slow parts near the cursor render ahead so they play smoothly (green bar under the "
                             "ruler when ready)"));
    preRender->setChecked(QSettings().value(QStringLiteral("play/preRender"), true).toBool());
    m_engine->setPreRender(preRender->isChecked());
    connect(preRender, &QAction::toggled, this, [this](bool on) {
        m_engine->setPreRender(on);
        QSettings().setValue(QStringLiteral("play/preRender"), on);
    });
    QAction* clearPreRender = options->addAction(tr("Clear Pre-rendered Frames"), this, [this] {
        m_engine->clearPreRender();
        statusBar()->showMessage(tr("Pre-rendered frames cleared: they are made again as needed"), 4000);
    });
    m_clickJumpAction = options->addAction(tr("Click While Playing &Jumps There"), this,
                                           [](bool on) { QSettings().setValue(QStringLiteral("play/clickJumps"), on); });
    m_clickJumpAction->setCheckable(true);
    m_clickJumpAction->setChecked(QSettings().value(QStringLiteral("play/clickJumps"), true).toBool());
    m_clickJumpAction->setToolTip(tr("Off: playback carries on and the click sets where Play / Space starts next"));
    auto* syncAction = options->addAction(tr("Audio &Sync with Picture..."), this, [this] {
        QDialog dlg(this);
        dlg.setWindowTitle(tr("Audio Sync with Picture"));
        dlg.setObjectName(QStringLiteral("audioSyncDialog"));
        auto* form = new QFormLayout(&dlg);
        auto* note = new QLabel(tr("Delays the picture to match slow speakers while playing. Try 100 ms for HDMI or monitor speakers, "
                                   "200 ms for Bluetooth. Exports aren't affected."));
        note->setWordWrap(true);
        form->addRow(note);
        auto* delay = new QSpinBox(&dlg);
        delay->setObjectName(QStringLiteral("audioSyncDelay"));
        delay->setRange(0, 1000);
        delay->setSingleStep(10);
        delay->setSuffix(tr(" ms"));
        const TimeUs before = m_engine->outputLatency();
        delay->setValue(int(before / 1000));
        form->addRow(tr("Picture waits for the sound by"), delay);
        connect(delay, &QSpinBox::valueChanged, &dlg, [this](int ms) { m_engine->setOutputLatency(TimeUs(ms) * 1000); });
        auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dlg);
        form->addRow(buttons);
        connect(buttons, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
        connect(buttons, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
        if (dlg.exec() == QDialog::Accepted)
            QSettings().setValue(QStringLiteral("play/outputLatencyMs"), delay->value());
        else
            m_engine->setOutputLatency(before);
    });
    syncAction->setObjectName(QStringLiteral("audioSync"));
    QMenu* rippleMenu = options->addMenu(tr("Auto &Ripple"));
    {
        auto* group = new QActionGroup(this);
        const QString names[] = {tr("Off"), tr("Affected Tracks"), tr("All Tracks, Markers and Regions")};
        for (int i = 0; i < 3; ++i) {
            QAction* a = rippleMenu->addAction(names[i], this, [this, i] { setRippleMode(i); });
            a->setCheckable(true);
            group->addAction(a);
            m_rippleActions << a;
        }
        rippleMenu->addSeparator();
        rippleMenu->addAction(act(tr("Toggle Auto Ripple"), QKeySequence(QStringLiteral("Ctrl+L")), [this] {
            setRippleMode(m_timeline->rippleMode() == TimelineWidget::RippleMode::Off ? m_lastRipple : 0);
        }));
    }
    QMenu* autosaveMenu = options->addMenu(tr("&Autosave"));
    {
        auto* group = new QActionGroup(this);
        const int current = QSettings().value(QStringLiteral("autosave/minutes"), 2).toInt();
        for (int minutes : {0, 1, 2, 5, 10}) {
            QAction* a = autosaveMenu->addAction(minutes == 0 ? tr("Off") : tr("Every %n minute(s)", nullptr, minutes), this, [this, minutes] {
                QSettings().setValue(QStringLiteral("autosave/minutes"), minutes);
                if (minutes > 0)
                    m_autosaveTimer.start(minutes * 60000);
                else
                    m_autosaveTimer.stop();
            });
            a->setCheckable(true);
            a->setChecked(minutes == current);
            group->addAction(a);
        }
    }
    QAction* scrubAct = options->addAction(tr("Audio &Scrubbing"), this,
                                           [](bool on) { QSettings().setValue(QStringLiteral("audio/scrub"), on); });
    scrubAct->setCheckable(true);
    scrubAct->setChecked(QSettings().value(QStringLiteral("audio/scrub"), true).toBool());
    scrubAct->setToolTip(tr("Hear the sound under the cursor while dragging it on the ruler or stepping frames"));
    QAction* reopen = options->addAction(tr("Reopen Last Project on Start"), this,
                                         [](bool on) { QSettings().setValue(QStringLiteral("startup/reopenLast"), on); });
    reopen->setCheckable(true);
    reopen->setChecked(QSettings().value(QStringLiteral("startup/reopenLast"), true).toBool());
    QAction* updates = options->addAction(tr("Check for &Updates on Start"), this,
                                          [](bool on) { QSettings().setValue(QStringLiteral("updates/check"), on); });
    updates->setCheckable(true);
    updates->setChecked(QSettings().value(QStringLiteral("updates/check"), true).toBool());
    updates->setToolTip(tr("Once a day, check GitHub for a newer version (sends only the version number)"));
    QAction* director = options->addAction(tr("Director Mode in the Animation Editor"), this,
                                           [](bool on) { QSettings().setValue(QStringLiteral("graphics/director"), on); });
    director->setObjectName(QStringLiteral("directorModeSetting"));
    director->setCheckable(true);
    director->setChecked(QSettings().value(QStringLiteral("graphics/director"), false).toBool());
    director->setToolTip(tr("Write an animation like a script (characters, lines, actions) as well as editing its layers"));
    // Music analysis (Detect Beats, Tempo From the Music, Find Hits): settings only read when they run.
    QAction* drumStem = act(tr("Analyse the Drums Alone (Stem Separation)"), QKeySequence(),
                            [](bool on) { QSettings().setValue(QStringLiteral("analysis/drumStem"), on); });
    drumStem->setCheckable(true);
    drumStem->setChecked(QSettings().value(QStringLiteral("analysis/drumStem"), false).toBool());
    drumStem->setToolTip(tr("Find beats, tempo and hits from the separated drums (needs Stem Separation): steadier on busy mixes."));
    QAction* perBar = act(tr("Tempo From the Music Follows a Live Drummer (a Point Every Bar)"), QKeySequence(),
                          [](bool on) { QSettings().setValue(QStringLiteral("analysis/perBar"), on); });
    perBar->setCheckable(true);
    perBar->setChecked(QSettings().value(QStringLiteral("analysis/perBar"), false).toBool());
    perBar->setToolTip(tr("A tempo point on every bar, so the map follows music played without a click as it speeds up and "
                          "slows down; off, as few points as the music needs"));
    QAction* gpuAct = act(tr("&GPU Acceleration (use the graphics card)"), QKeySequence(), [this](bool on) {
        hw::settings().gpuCompositing = on;
        QSettings().setValue(QStringLiteral("gpu/compositing"), on);
        m_engine->resetRenderer();
        if (m_live)
            m_live->engine()->resetRenderer();
        refreshPreview();
    });
    gpuAct->setCheckable(true);
    gpuAct->setChecked(hw::settings().gpuCompositing);
    options->addAction(gpuAct);
    QAction* hwDecodeAct = act(tr("&Hardware Video Decoding"), QKeySequence(), [this](bool on) {
        hw::settings().hardwareDecoding = on;
        QSettings().setValue(QStringLiteral("gpu/hardwareDecoding"), on);
        m_engine->resetRenderer(); // reopens decoders
        refreshPreview();
    });
    hwDecodeAct->setCheckable(true);
    hwDecodeAct->setChecked(hw::settings().hardwareDecoding);
    options->addAction(hwDecodeAct);
    // How much of the graphics card the hardware decoders' frames may take; files past it decode on the CPU.
    QMenu* decodeMemoryMenu = options->addMenu(tr("GPU Memory for Hardware &Decoding"));
    decodeMemoryMenu->menuAction()->setObjectName(QStringLiteral("decodeMemory"));
    decodeMemoryMenu->menuAction()->setToolTip(tr("Files past it decode on the CPU: slower, but the graphics card doesn't fill "
                                                  "up and stall (many 4K layers). Lower it if the screen freezes"));
    {
        auto* group = new QActionGroup(this);
        for (int gb : {1, 2, 3, 4, 6, 8, 10, 12, 16, 24, 0}) {
            QAction* a = decodeMemoryMenu->addAction(gb ? tr("%1 GB").arg(gb) : tr("No limit"), this, [this, gb] {
                hw::settings().decodeMemoryMb = gb * 1024;
                QSettings().setValue(QStringLiteral("gpu/decodeMemoryMb"), gb * 1024);
                m_engine->resetRenderer(); // reopens decoders
                refreshPreview();
            });
            a->setCheckable(true);
            a->setChecked(hw::settings().decodeMemoryMb == gb * 1024);
            group->addAction(a);
        }
    }
    // The settings changed once and left (speed, projects, the program) live in Preferences; the menu keeps the
    // ones used while editing. They stay the window's actions, so shortcuts and Find a Command still reach them.
    const std::pair<QString, std::vector<QAction*>> preferenceSections[] = {
        {tr("Rendering and speed"), {preRender, clearPreRender, gpuAct, hwDecodeAct, decodeMemoryMenu->menuAction()}},
        {tr("Music analysis"), {drumStem, perBar}},
        {tr("Projects"), {autosaveMenu->menuAction(), reopen}},
        {tr("Program"), {liveLayout->menuAction(), director, updates}}};
    QAction* preferences = options->addAction(tr("&Preferences..."), this, [this, preferenceSections] {
        QDialog dlg(this);
        dlg.setWindowTitle(tr("Preferences"));
        dlg.setObjectName(QStringLiteral("preferencesDialog"));
        auto* layout = new QVBoxLayout(&dlg);
        auto plain = [](QString t) { return t.remove(QLatin1Char('&')).remove(QStringLiteral("...")); };
        for (const auto& [title, actions] : preferenceSections) {
            auto* box = new QGroupBox(title, &dlg);
            auto* form = new QVBoxLayout(box);
            for (QAction* a : actions) {
                if (QMenu* menu = a->menu()) { // a choice of one (Autosave, Live Tab Layout)
                    auto* row = new QHBoxLayout;
                    row->addWidget(new QLabel(plain(a->text()) + QLatin1Char(':'), box));
                    auto* combo = new QComboBox(box);
                    for (QAction* item : menu->actions())
                        if (item->isCheckable()) {
                            combo->addItem(plain(item->text()), QVariant::fromValue<QObject*>(item));
                            if (item->isChecked())
                                combo->setCurrentIndex(combo->count() - 1);
                        }
                    connect(combo, &QComboBox::activated, combo, [combo](int i) {
                        if (auto* item = qobject_cast<QAction*>(combo->itemData(i).value<QObject*>()); item && !item->isChecked())
                            item->trigger();
                    });
                    row->addWidget(combo, 1);
                    form->addLayout(row);
                } else if (a->isCheckable()) {
                    auto* check = new QCheckBox(plain(a->text()), box);
                    check->setChecked(a->isChecked());
                    check->setToolTip(a->toolTip() == plain(a->text()) ? QString() : a->toolTip());
                    connect(check, &QCheckBox::toggled, a, [a](bool on) {
                        if (a->isChecked() != on)
                            a->trigger();
                    });
                    form->addWidget(check);
                } else {
                    auto* button = new QPushButton(plain(a->text()), box);
                    button->setToolTip(a->toolTip() == plain(a->text()) ? QString() : a->toolTip());
                    connect(button, &QPushButton::clicked, a, &QAction::trigger);
                    form->addWidget(button, 0, Qt::AlignLeft);
                }
            }
            layout->addWidget(box);
        }
        auto* buttons = new QDialogButtonBox(QDialogButtonBox::Close, &dlg);
        connect(buttons, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
        layout->addWidget(buttons);
        dlg.exec();
    });
    preferences->setObjectName(QStringLiteral("preferences"));
    preferences->setShortcut(QKeySequence(QStringLiteral("Ctrl+,")));
    preferences->setToolTip(tr("Speed, music analysis, autosave, the Live tab's layout, the animation Director and updates"));
    for (const auto& [title, actions] : preferenceSections)
        for (QAction* a : actions)
            addAction(a); // (still the window's: shortcuts and Find a Command)
    // In the order of their headings (anything not named stays, at the end).
    {
        const std::pair<QString, std::vector<QAction*>> sections[] = {
            {tr("Editing"), {m_snapAction, m_tempoAction, gridMenu->menuAction(), rippleMenu->menuAction(), crossfades}},
            {tr("Playback"), {m_loopAction, m_clickJumpAction, scrubAct, syncAction}},
            {tr("Program"), {preferences, shortcuts}},
            {tr("AI"), {aiControl, aiSetup}}};
        QList<QAction*> rest = options->actions();
        for (QAction* a : rest)
            options->removeAction(a);
        for (const auto& [title, actions] : sections) {
            heading(options, title);
            for (QAction* a : actions) {
                options->addAction(a);
                rest.removeAll(a);
            }
        }
        for (const auto& [title, actions] : preferenceSections)
            for (QAction* a : actions)
                rest.removeAll(a);
        for (QAction* a : rest)
            options->addAction(a);
    }

    // Transport (not in a menu: these live on the transport bar)
    auto* playStart = act(tr("Play From Start"), QKeySequence(QStringLiteral("Shift+Space")), [this] {
        stopPlayback(false);
        m_timeline->setCursorTime(0);
        play(false);
    });
    theme::setIcon(playStart, theme::Icon::PlayFromStart);
    m_playAction = act(tr("Play / Stop (return to start)"), QKeySequence(Qt::Key_Space), [this] { togglePlay(); });
    theme::setIcon(m_playAction, theme::Icon::Play);
    auto* pause = act(tr("Play / Pause"), QKeySequence(Qt::Key_Return), [this] { pausePlay(); });
    pause->setShortcuts({QKeySequence(Qt::Key_Return), QKeySequence(Qt::Key_Enter)});
    theme::setIcon(pause, theme::Icon::Pause);
    auto* stop = act(tr("Stop"), QKeySequence(), [this] { stopPlayback(true); });
    theme::setIcon(stop, theme::Icon::Stop);
    auto* home = act(tr("Go to Start"), QKeySequence(Qt::Key_Home), [this] {
        stopPlayback(false);
        m_timeline->goToStart();
    });
    theme::setIcon(home, theme::Icon::GoToStart);
    auto* end = act(tr("Go to End"), QKeySequence(Qt::Key_End), [this] {
        stopPlayback(false);
        m_timeline->goToEnd();
    });
    theme::setIcon(end, theme::Icon::GoToEnd);
    auto* prev = act(tr("Previous Frame"), QKeySequence(Qt::Key_Left), [this] {
        stopPlayback(false);
        m_timeline->stepFrames(-1);
    });
    theme::setIcon(prev, theme::Icon::PrevFrame);
    auto* next = act(tr("Next Frame"), QKeySequence(Qt::Key_Right), [this] {
        stopPlayback(false);
        m_timeline->stepFrames(1);
    });
    theme::setIcon(next, theme::Icon::NextFrame);
    act(tr("Previous Edit Point"), QKeySequence(QStringLiteral("Ctrl+Left")), [this] { m_timeline->jumpToEdit(-1); });
    act(tr("Next Edit Point"), QKeySequence(QStringLiteral("Ctrl+Right")), [this] { m_timeline->jumpToEdit(1); });
    theme::setIcon(m_loopAction, theme::Icon::Loop);

    transport->addAction(m_loopAction);
    transport->addAction(playStart);
    transport->addAction(m_playAction);
    transport->addAction(pause);
    transport->addAction(stop);
    transport->addSeparator();
    transport->addAction(home);
    transport->addAction(prev);
    transport->addAction(next);
    transport->addAction(end);
    transport->addSeparator();
    // (Shorter on the bar, where the button lights up when on; the Options menu keeps "Enable ...".)
    m_snapAction->setIconText(tr("Snapping"));
    m_tempoAction->setIconText(tr("Tempo Map"));
    transport->addAction(m_snapAction);
    transport->addAction(m_tempoAction);
    // The tempo map's beat, flashing while the timeline plays (orange on the 1 of each bar), like the Live tab's.
    auto* beatDot = new QLabel;
    beatDot->setObjectName(QStringLiteral("tempoBeat"));
    beatDot->setFixedSize(14, 14);
    beatDot->setToolTip(tr("The tempo map's beat while the timeline plays (orange on the 1 of each bar)"));
    const QString beatIdle = QStringLiteral("background: @raised; border-radius: 7px;");
    theme::style(beatDot, beatIdle);
    auto* beatOff = new QTimer(beatDot);
    beatOff->setSingleShot(true);
    connect(beatOff, &QTimer::timeout, beatDot, [beatDot, beatIdle] { theme::style(beatDot, beatIdle); });
    connect(m_engine, &PlaybackEngine::positionChanged, beatDot, [this, beatDot, beatOff, last = std::optional<long long>()](TimeUs t) mutable {
        const TempoMap& tempo = m_project->timeline().tempo;
        if (!m_engine->isPlaying() || !tempo.active()) {
            last.reset();
            return;
        }
        const double at = tempo.beatAt(t);
        const long long beat = (long long)std::floor(at + 1e-6);
        const bool started = !last;
        if (std::exchange(last, beat) == beat || (started && at - double(beat) > 0.1)) // (playing from between beats: the next one)
            return;
        const int bpb = std::max(1, tempo.beatsPerBar);
        theme::style(beatDot, (beat % bpb + bpb) % bpb == 0 ? QStringLiteral("background: @key; border-radius: 7px;")
                                                           : QStringLiteral("background: @good; border-radius: 7px;"));
        beatOff->start(90);
    });
    transport->addWidget(beatDot);
    m_rippleButton = new QToolButton;
    m_rippleButton->setMenu(rippleMenu);
    m_rippleButton->setPopupMode(QToolButton::InstantPopup);
    m_rippleButton->setCheckable(true);
    m_rippleButton->setToolTip(tr("Auto ripple (Ctrl+L): moving, trimming, deleting and pasting push or pull what comes after"));
    transport->addWidget(m_rippleButton);
    transport->addSeparator();
    QAction* masterFx = transport->addAction(tr("Master FX"));
    masterFx->setToolTip(tr("Audio master FX: effects on the final mix (e.g. limiter, EQ)"));
    connect(masterFx, &QAction::triggered, this, [this] { m_devices->setTarget({FxTarget::Kind::AudioMaster, 0}); });
    m_meter = new AudioMeter;
    m_meter->setFixedWidth(240);
    transport->addWidget(m_meter);
    m_meter->setVolume(m_project->timeline().audioMasterLevel);
    connect(m_meter, &AudioMeter::volumeChanged, this, [this, before = std::make_shared<std::optional<Timeline>>()](float level, bool dragging) {
        Timeline tl = m_project->timeline();
        if (!*before)
            *before = tl;
        tl.audioMasterLevel = level;
        m_project->setTimelineLive(tl);
        if (!dragging) {
            const Timeline from = std::move(**before);
            before->reset();
            if (!(from == m_project->timeline()))
                m_project->commitEdit(from, tr("Master Volume"));
        }
    });
    QAction* mixer = transport->addAction(tr("Mixer"));
    mixer->setToolTip(tr("Audio Mixer (Ctrl+Shift+M): levels, faders, pan, solo / mute and auto ducking per track"));
    connect(mixer, &QAction::triggered, this, &MainWindow::showMixer);
    auto* meterTimer = new QTimer(this);
    connect(meterTimer, &QTimer::timeout, this, [this] {
        const bool playing = m_engine->isPlaying();
        const auto [l, r] = playing ? m_engine->takePeaks() : std::pair<float, float>{0, 0};
        m_meter->setPeaks(l, r);
        const auto tracks = playing ? m_engine->takeTrackPeaks() : std::map<int, std::pair<float, float>>{};
        m_timeline->setTrackMeters(tracks);
        if (m_mixer)
            m_mixer->setPeaks(tracks, {l, r});
    });
    meterTimer->start(33);

    // Help
    QMenu* help = menuBar()->addMenu(tr("&Help"));
    heading(help, tr("Guide"));
    QAction* guide = act(tr("&User Guide"), QKeySequence(), [this] { showHelp(QStringLiteral("README.md")); });
    guide->setObjectName(QStringLiteral("userGuide"));
    help->addAction(guide);
    QMenu* tutorials = help->addMenu(tr("&Tutorials"));
    tutorials->addAction(tr("All Tutorials"), this, [this] { showHelp(QStringLiteral("tutorials/README.md")); });
    tutorials->addSeparator();
    for (const QFileInfo& f : QDir(docsPath(QStringLiteral("tutorials"))).entryInfoList({QStringLiteral("*.md")}, QDir::Files, QDir::Name)) {
        QFile page(f.filePath());
        if (f.fileName() == QLatin1String("README.md") || !page.open(QIODevice::ReadOnly))
            continue;
        QString title = QString::fromUtf8(page.readLine()).trimmed(); // "# Title"
        while (title.startsWith(QLatin1Char('#')))
            title.remove(0, 1);
        tutorials->addAction(title.trimmed(), this, [this, name = f.fileName()] { showHelp(QStringLiteral("tutorials/") + name); });
    }
    help->addAction(act(tr("&Find a Command..."), QKeySequence(QStringLiteral("Ctrl+K")), [this] { findCommand(); }));
    QAction* here = act(tr("Help on &This"), QKeySequence(QStringLiteral("Shift+F1")),
                        [] { help::open(help::pageFor(QApplication::focusWidget())); });
    here->setToolTip(tr("The guide's page for the part of the window that has the focus"));
    help->addAction(here);
    QAction* welcome = act(tr("&Welcome Window"), QKeySequence(), [this] { showWelcome(); });
    welcome->setObjectName(QStringLiteral("welcomeWindow"));
    help->addAction(welcome);
    heading(help, tr("About this computer and program"));
    help->addAction(act(tr("System &Check..."), QKeySequence(), [this] { showSystemCheck(); }));
    help->addAction(act(tr("Check for &Updates..."), QKeySequence(), [this] { checkForUpdates(true); }));
    help->addAction(act(tr("Supported &Formats..."), QKeySequence(), [this] { showFormats(); }));
    help->addAction(act(tr("&About Mutant Video Producer"), QKeySequence(), [this] { about(); }));
}

void MainWindow::connectSignals()
{
    // Shift+F1 (Help on This): the guide's page for the part of the window with the focus.
    for (const auto& [w, page] : std::initializer_list<std::pair<QWidget*, const char*>>{
             {m_timeline, "editing.md"},
             {m_bin, "media.md#project-media"},
             {m_devices, "effects.md#the-device-chain"},
             {m_fxEditor, "effects.md#the-properties-tab-and-handles-on-the-preview"},
             {m_keyframes, "effects.md#the-keyframe-editor"},
             {m_preview, "getting-started.md#the-window"},
             {m_liveClips, "media.md#from-live"},
             {m_youtubeBin, "media.md#create-clip-from-youtube"},
             {m_live, "live.md"},
             {m_deliver, "deliver.md"},
             {findChild<QWidget*>(QStringLiteral("fxBrowser")), "video-effects.md"},
             {findChild<QWidget*>(QStringLiteral("pipBrowser")), "pip-effects.md"},
             {findChild<QWidget*>(QStringLiteral("audioFxBrowser")), "audio.md"},
             {findChild<QWidget*>(QStringLiteral("transitionBrowser")), "transitions.md"},
             {findChild<QWidget*>(QStringLiteral("generatorBrowser")), "titles-and-generators.md"},
             {findChild<QWidget*>(QStringLiteral("history")), "editing.md#undo-and-history"}})
        if (w)
            help::setPage(w, QString::fromLatin1(page));
    connect(m_project, &Project::changed, this, [this] {
        m_engine->setSnapshot(m_project->snapshot());
        m_meter->setVolume(m_project->timeline().audioMasterLevel);
        if (!m_engine->isPlaying())
            m_engine->requestFrame(m_timeline->cursorTime());
        updateTitle();
    });
    connect(m_project, &Project::settingsChanged, this, &MainWindow::updatePreviewInfo);
    connect(m_project, &Project::mediaChanged, this, [this] { m_engine->setSnapshot(m_project->snapshot()); });
    for (auto signal : {&Project::changed, &Project::mediaChanged, &Project::settingsChanged})
        connect(m_project, signal, this, [this] { ++m_editCount; });
    connect(m_project, &Project::mediaRelinked, this, [this](int id) {
        if (auto m = m_project->mediaItem(id))
            m_cache->forget(id, m->revision);
        refreshPreview();
    });
    connect(m_timeline, &TimelineWidget::angleKey, this, &MainWindow::multicamAngle);
    connect(m_timeline, &TimelineWidget::scrubbed, this, [this](TimeUs t) {
        if (QSettings().value(QStringLiteral("audio/scrub"), true).toBool())
            m_engine->scrubAudio(t);
    });
    connect(m_timeline, &TimelineWidget::message, this, [this](const QString& text) { statusBar()->showMessage(text, 5000); });
    connect(m_timeline, &TimelineWidget::relinkRequested, this, [this](int id) { relinkMissing(id); });
    connect(m_timeline, &TimelineWidget::replaceMediaRequested, this, &MainWindow::replaceMedia);
    connect(m_timeline, &TimelineWidget::stemsRequested, this, &MainWindow::separateStems);
    connect(m_timeline, &TimelineWidget::beatsRequested, this, &MainWindow::detectBeats);
    connect(m_timeline, &TimelineWidget::hitsRequested, this, &MainWindow::findHits);
    connect(m_timeline, &TimelineWidget::stabilizeRequested, this, &MainWindow::stabilizeClip);
    connect(m_timeline, &TimelineWidget::matchColourRequested, this, &MainWindow::matchColour);
    connect(m_timeline, &TimelineWidget::autoColourRequested, this, &MainWindow::autoColour);
    connect(m_timeline, &TimelineWidget::spectrogramRequested, this, &MainWindow::showSpectrogram);
    connect(m_devices, &DeviceChainView::userEffectRequested, this, &MainWindow::editUserEffect);
    connect(m_live->devices(), &DeviceChainView::userEffectRequested, this, &MainWindow::editUserEffect);
    connect(m_bin, &MediaBin::relinkRequested, this, [this](int id) { relinkMissing(id); });
    connect(m_bin, &MediaBin::proxyRequested, this, [this](const QList<int>& ids) { createProxies(ids, false, true); });
    connect(m_bin, &MediaBin::proxyDeleteRequested, this, &MainWindow::deleteProxies);
    connect(m_project->undoStack(), &QUndoStack::cleanChanged, this, &MainWindow::updateTitle);

    // The selection, summed up in the status bar: how many events, how long, from where to where.
    auto* selectionLabel = new QLabel;
    selectionLabel->setObjectName(QStringLiteral("selectionStatus"));
    theme::style(selectionLabel, QStringLiteral("color: @text; padding: 0 8px;"));
    selectionLabel->setVisible(false);
    statusBar()->insertPermanentWidget(0, selectionLabel);
    auto summarize = [this, selectionLabel] {
        const auto& ids = m_timeline->selection();
        const Timeline& tl = m_project->timeline();
        int n = 0;
        TimeUs total = 0, from = std::numeric_limits<TimeUs>::max(), to = 0;
        for (const Track& t : tl.tracks)
            for (const Clip& c : t.clips)
                if (ids.count(c.id)) {
                    ++n;
                    total += c.length;
                    from = std::min(from, c.start);
                    to = std::max(to, c.start + c.length);
                }
        selectionLabel->setVisible(n > 0);
        if (n == 0)
            return;
        const auto seconds = [](TimeUs t) {
            const double s = double(t) / kUsPerSecond;
            return s >= 60 ? QStringLiteral("%1:%2").arg(int(s) / 60).arg(s - 60 * (int(s) / 60), 4, 'f', 1, QLatin1Char('0'))
                           : QStringLiteral("%1 s").arg(s, 0, 'f', 1);
        };
        selectionLabel->setText(n == 1 ? tr("1 event \u00B7 %1 \u00B7 %2 to %3").arg(seconds(total), seconds(from), seconds(to))
                                       : tr("%1 events \u00B7 %2 in all \u00B7 %3 to %4").arg(n).arg(seconds(total), seconds(from), seconds(to)));
    };
    connect(m_timeline, &TimelineWidget::selectionChanged, this, summarize);
    connect(m_project, &Project::changed, this, summarize);

    // What an edit did, with how to take it back (or put it back), while the status bar has nothing else to say.
    connect(m_project->undoStack(), &QUndoStack::indexChanged, this, [this, last = std::make_shared<int>(m_project->undoStack()->index())](int index) {
        QUndoStack* stack = m_project->undoStack();
        const bool forward = index > *last;
        *last = index;
        const QUndoCommand* cmd = stack->command(forward ? index - 1 : index);
        if (!cmd || cmd->text().isEmpty() || !statusBar()->currentMessage().isEmpty())
            return;
        const QString undoKey = QKeySequence(QKeySequence::Undo).toString(QKeySequence::NativeText), redoKey = QKeySequence(QStringLiteral("Ctrl+Y")).toString(QKeySequence::NativeText);
        statusBar()->showMessage(forward ? tr("%1 \u00B7 %2 undoes it").arg(cmd->text(), undoKey)
                                         : tr("Undid %1 \u00B7 %2 does it again").arg(cmd->text(), redoKey),
                                 4000);
    });

    // Moving the cursor while playing carries on from there, or (Click While Playing
    // Jumps There off) only sets where Space stops and starts next; a shuttle stops.
    connect(m_timeline, &TimelineWidget::cursorMoved, this, [this](TimeUs t) {
        if (m_shuttleRate == 0 && m_engine->isPlaying()) {
            m_playStart = t;
            if (m_clickJumpAction->isChecked()) {
                m_engine->play(t);
                m_timeline->setPlayhead(t);
            }
            return;
        }
        stopPlayback(false);
        m_engine->requestFrame(t);
    });
    connect(m_timeline, &TimelineWidget::filesDropped, this,
            [this](const QStringList& paths, TimeUs at, int track) { importFiles(paths, at, track, true); });
    connect(m_bin, &MediaBin::importRequested, this, [this](const QStringList& paths) {
        if (paths.isEmpty())
            importDialog();
        else
            importFiles(paths);
    });
    connect(m_bin, &MediaBin::addToTimelineRequested, this, [this](int id) { m_timeline->insertMediaAtCursor(id); });
    connect(m_youtubeBin, &MediaBin::sharedToTimelineRequested, this, [this](const QString& path) { importFiles({path}, m_timeline->cursorTime(), -1, true); });
    connect(m_youtubeBin, &MediaBin::importRequested, this, [this](const QStringList& paths) { importFiles(paths); });
    connect(m_project, &Project::mediaChanged, this, [this] {
        QJsonArray records;
        for (const auto& [id, m] : m_project->media()) if (m && m->info.ok())
            records.append(QJsonObject{{"path", m->path}, {"folder", m->folder}, {"rating", m->rating}, {"in", double(m->markIn)}, {"out", double(m->markOut)}, {"origin", m->origin}});
        QString error;
        if (!Profiles::instance().remember(records, &error)) statusBar()->showMessage(error, 8000);
    });
    connect(m_youtubeBin, &MediaBin::addToTimelineRequested, this, [this](int id) { m_timeline->insertMediaAtCursor(id); });
    connect(m_youtubeBin, &MediaBin::relinkRequested, this, [this](int id) { relinkMissing(id); });
    connect(m_youtubeBin, &MediaBin::proxyRequested, this, [this](const QList<int>& ids) { createProxies(ids, false, true); });
    connect(m_youtubeBin, &MediaBin::proxyDeleteRequested, this, &MainWindow::deleteProxies);

    // Video FX and transitions.
    connect(m_timeline, &TimelineWidget::clipEffectsRequested, this,
            [this](int id) { m_devices->setTarget({FxTarget::Kind::Clip, id}); });
    connect(m_timeline, &TimelineWidget::trackEffectsRequested, this,
            [this](int id) { m_devices->setTarget({FxTarget::Kind::Track, id}); });
    // The device chain follows the selected event;
    // generated media (text, titles, colours) shows its properties.
    connect(m_timeline, &TimelineWidget::selectionChanged, this, [this] {
        const int id = m_timeline->firstSelectedClip();
        if (!id)
            return;
        const Clip* c = m_project->timeline().findClip(id);
        if (c && c->isGenerated() && !m_holdProperties) {
            const bool sameEditor = m_fxEditor->target().id == id && m_bottomTabs->currentWidget() == m_fxEditor;
            m_holdProperties = true;
            m_devices->setTarget({FxTarget::Kind::Clip, id}); // (its Event FX are a tab away)
            if (!sameEditor || m_fxEditor->target().kind != FxTarget::Kind::Generator)
                m_fxEditor->setTarget({FxTarget::Kind::Generator, id});
            m_bottomTabs->setCurrentWidget(m_fxEditor);
            QTimer::singleShot(0, this, [this] { m_holdProperties = false; });
            return;
        }
        m_devices->setTarget({FxTarget::Kind::Clip, id});
    });
    connect(m_timeline, &TimelineWidget::cursorMoved, m_devices, &DeviceChainView::onCursorMoved);
    // The Keyframes tab shows what Effects shows (an event: all of its settings).
    connect(m_devices, &DeviceChainView::targetChanged, m_keyframes, [this](const FxTarget& t) {
        if (t.kind != FxTarget::Kind::Live)
            m_keyframes->setTarget(t);
    });
    connect(m_timeline, &TimelineWidget::cursorMoved, m_keyframes, &KeyframeEditor::onCursorMoved);
    connect(m_keyframes, &KeyframeEditor::seekRequested, this, [this](TimeUs t) {
        seekTo(t);
        m_keyframes->onCursorMoved();
    });
    auto showKeyframes = [this](const keyops::Address& a) {
        m_keyframes->focusSetting(a);
        m_bottomTabs->setCurrentWidget(m_keyframes);
    };
    connect(m_devices, &DeviceChainView::keyframeEditorRequested, this, showKeyframes);
    connect(m_fxEditor, &EffectEditor::keyframeEditorRequested, this, showKeyframes);
    // Clicking a track header shows that track's FX.
    connect(m_timeline, &TimelineWidget::trackSelected, this, [this](int id) { m_devices->setTarget({FxTarget::Kind::Track, id}); });
    connect(m_devices, &DeviceChainView::seekRequested, this, [this](TimeUs t) {
        seekTo(t);
        m_devices->onCursorMoved();
    });
    connect(m_timeline, &TimelineWidget::transitionRequested, this, [this](int id, bool in) {
        m_keyframes->setTarget({FxTarget::Kind::Clip, id});
        m_fxEditor->setTarget({in ? FxTarget::Kind::TransitionIn : FxTarget::Kind::TransitionOut, id});
    });
    connect(m_timeline, &TimelineWidget::cursorMoved, m_fxEditor, &EffectEditor::onCursorMoved);
    connect(m_timeline, &TimelineWidget::generatorRequested, this,
            [this](int id) { m_fxEditor->setTarget({FxTarget::Kind::Generator, id}); });
    connect(m_timeline, &TimelineWidget::panCropRequested, this,
            [this](int id) { m_fxEditor->setTarget({FxTarget::Kind::PanCrop, id}); });
    connect(m_timeline, &TimelineWidget::propertiesRequested, this, [this](int id) {
        std::set<int> ids = m_timeline->selection();
        if (!ids.count(id))
            ids = {id};
        EventPropertiesDialog dlg(m_project, ids, this);
        if (dlg.exec() == QDialog::Accepted)
            dlg.apply();
    });
    auto* generatorBrowser = findChild<EffectsBrowser*>(QStringLiteral("generatorBrowser"));
    connect(generatorBrowser, &EffectsBrowser::activated, this, [this](const QString& id) {
        stopPlayback(false);
        if (const int clip = m_timeline->insertGeneratorAtCursor(id))
            m_fxEditor->setTarget({FxTarget::Kind::Generator, clip});
    });
    connect(m_fxEditor, &EffectEditor::seekRequested, this, [this](TimeUs t) { seekTo(t); m_fxEditor->onCursorMoved(); });
    connect(m_fxEditor, &EffectEditor::opened, this, [this] {
        m_bottomTabs->setCurrentWidget(m_fxEditor);
        m_holdProperties = true; // the selection that comes with a click on a transition keeps it here
        QTimer::singleShot(0, this, [this] { m_holdProperties = false; });
    });
    connect(m_fxEditor, &EffectEditor::closed, this, [this] { m_bottomTabs->setCurrentWidget(m_devices); });
    connect(m_devices, &DeviceChainView::targetChanged, this, [this](const FxTarget& t) {
        if (!m_holdProperties && t.kind != FxTarget::Kind::None)
            m_bottomTabs->setCurrentWidget(m_devices);
    });
    auto* fxBrowser = findChild<EffectsBrowser*>(QStringLiteral("fxBrowser"));
    auto addFx = [this](const QString& id) {
        // Add to the chain shown in the device view, else to the selected events.
        if (m_devices->acceptsEffect(id)) {
            m_devices->addEffect(id);
        } else if (const int clip = m_timeline->addEffectToSelection(id)) {
            m_devices->setTarget({FxTarget::Kind::Clip, clip});
        } else {
            statusBar()->showMessage(tr("Select events of the right kind first, or drag the effect onto an event or track header."), 5000);
        }
    };
    connect(fxBrowser, &EffectsBrowser::activated, this, addFx);
    connect(findChild<EffectsBrowser*>(QStringLiteral("pipBrowser")), &EffectsBrowser::activated, this, addFx);
    auto addPreset = [this](const QString& id) {
        if (m_devices->acceptsPreset(id)) {
            m_devices->addPreset(id);
        } else if (const int clip = m_timeline->addPresetToSelection(id)) {
            m_devices->setTarget({FxTarget::Kind::Clip, clip});
        } else {
            statusBar()->showMessage(tr("Select events of the right kind first, or drag the preset onto an event, track or the device chain."), 5000);
        }
    };
    connect(fxBrowser, &EffectsBrowser::presetActivated, this, addPreset);
    connect(findChild<EffectsBrowser*>(QStringLiteral("pipBrowser")), &EffectsBrowser::presetActivated, this, addPreset);
    connect(findChild<EffectsBrowser*>(QStringLiteral("audioFxBrowser")), &EffectsBrowser::presetActivated, this, addPreset);
    connect(findChild<EffectsBrowser*>(QStringLiteral("audioFxBrowser")), &EffectsBrowser::activated, this, addFx);
    auto* transitionBrowser = findChild<EffectsBrowser*>(QStringLiteral("transitionBrowser"));
    connect(transitionBrowser, &EffectsBrowser::activated, this, [this](const QString& id) {
        if (const int clip = m_timeline->setTransitionOnSelection(id))
            m_fxEditor->setTarget({FxTarget::Kind::TransitionIn, clip});
        else
            statusBar()->showMessage(tr("Select video events first, or drag the transition onto the start or end of an event."), 5000);
    });

    connect(m_engine, &PlaybackEngine::frameReady, m_preview, [this](const QImage& img, TimeUs) {
        setEditorFeed(img); // the Live tab's Editor source
        m_preview->setImage(img);
        if (m_scopes->isVisible())
            m_scopes->setPicture(img);
    });
    connect(m_engine, &PlaybackEngine::positionChanged, this, &MainWindow::onPlaybackPosition);
    connect(m_engine, &PlaybackEngine::preRenderChanged, this, [this](const std::vector<PlaybackEngine::PreRenderSpan>& spans) {
        std::vector<std::tuple<TimeUs, TimeUs, bool>> shown;
        for (const auto& s : spans)
            shown.emplace_back(s.start, s.end, s.done);
        m_timeline->setPreRenderSpans(std::move(shown));
    });
    connect(m_engine, &PlaybackEngine::rendererChanged, this, [this](const QString& name) {
        const QString decode = hw::settings().hardwareDecoding && !hw::decodeDeviceName().isEmpty()
                                   ? hw::decodeDeviceName()
                                   : tr("CPU");
        m_rendererLabel->setText(tr("Render: %1   Decode: %2").arg(name, decode));
        m_rendererName = name;
    });
    connect(m_quality, qOverload<int>(&QComboBox::currentIndexChanged), this, [this] {
        m_engine->setPreviewDivisor(m_quality->currentData().toInt());
        updatePreviewInfo();
        refreshPreview();
    });
    showShortcutsInTips(this);
}
