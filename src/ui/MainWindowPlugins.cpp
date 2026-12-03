// Tools > Plugins: the script plugins' commands (Plugins.h), filled each time the menu opens.
#include "ui/MainWindow.h"

#include "core/Project.h"
#include "ui/LiveView.h"
#include "ui/McpServer.h"
#include "ui/Plugins.h"
#include "ui/TimelineWidget.h"

#include <QApplication>
#include <QDesktopServices>
#include <QCloseEvent>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QFontDatabase>
#include <QGroupBox>
#include <QListWidget>
#include <QHBoxLayout>
#include <QLabel>
#include <QMenu>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QScrollArea>
#include <QSettings>
#include <QStatusBar>
#include <QTabBar>
#include <QTabWidget>
#include <QTimer>
#include <QUndoStack>
#include <QUrl>
#include <QVBoxLayout>
#include <memory>

void MainWindow::fillPluginsMenu(QMenu* menu)
{
    menu->clear();
    QAction* manage = menu->addAction(tr("Manage Plugins..."), this, [this] { QTimer::singleShot(0, this, [this] { showPluginManager(); }); });
    manage->setObjectName(QStringLiteral("managePlugins"));
    menu->addSeparator();
    QStringList problems;
    const std::vector<plugins::Plugin> list = plugins::load(&problems);
    int on = 0;
    for (const plugins::Plugin& p : list)
        for (int i = 0; i < int(p.commands.size()) && plugins::enabled(p.id); ++i, ++on) {
            QAction* a = menu->addAction(p.commands[size_t(i)].label);
            a->setObjectName(QStringLiteral("plugin:%1:%2").arg(p.id).arg(i));
            a->setToolTip(QStringLiteral("%1 %2%3").arg(p.name, p.version, p.author.isEmpty() ? QString() : QStringLiteral(" (%1)").arg(p.author)));
            // (after the menu has closed: a command refuses to edit while a menu is open)
            connect(a, &QAction::triggered, this, [this, p, i] { QTimer::singleShot(0, this, [this, p, i] { runPluginCommand(p, i); }); });
        }
    if (!on)
        menu->addAction(list.empty() ? tr("(no plugins)") : tr("(none turned on: Manage Plugins turns them on)"))->setEnabled(false);
    if (!problems.isEmpty())
        menu->addAction(tr("Plugins That Didn't Load (%1)...").arg(problems.size()), this, [this, problems] {
            QMessageBox::warning(this, tr("Plugins"), problems.join(QLatin1Char('\n')));
        });
    menu->addSeparator();
    QAction* folder = menu->addAction(tr("Open Plugins Folder"), this, [] {
        QDir().mkpath(plugins::userFolder());
        QDesktopServices::openUrl(QUrl::fromLocalFile(plugins::userFolder()));
    });
    folder->setObjectName(QStringLiteral("pluginsFolder"));
}

bool MainWindow::trustPlugin(const plugins::Plugin& plugin)
{
    if (!plugin.bundled) {
        // A plugin is code from someone else: run only once the user says so, and again after it changes.
        const QString key = QStringLiteral("plugins/trusted/%1").arg(plugin.id), print = plugins::fingerprint(plugin);
        if (QSettings().value(key).toString() != print) {
            const QString changed = QSettings().contains(key) ? tr("\n\nIt has changed since you last ran it.") : QString();
            if (QMessageBox::question(this, tr("Run Plugin"),
                                      tr("Run \"%1\" %2%3?\n\n%4\n\nA plugin can change the open project, and open and write the files you "
                                         "choose in its form. Only run plugins from people you trust.%5")
                                          .arg(plugin.name, plugin.version,
                                               plugin.author.isEmpty() ? QString() : tr(" by %1").arg(plugin.author),
                                               QDir::toNativeSeparators(plugin.folder), changed))
                != QMessageBox::Yes)
                return false;
            QSettings().setValue(key, print);
        }
    }
    return true;
}

void MainWindow::runPluginCommand(const plugins::Plugin& plugin, int command)
{
    if (!trustPlugin(plugin))
        return;
    QJsonObject args;
    plugins::Access access;
    if (!plugins::ask(this, plugin, command, &args, &access))
        return;
    QStringList log;
    const QString error = runPlugin(plugin, command, args, access, &log);
    if (!error.isEmpty())
        QMessageBox::warning(this, plugin.name,
                             tr("%1\n\n%2Anything it changed before that is one step in Edit > Undo.")
                                 .arg(error, log.isEmpty() ? QString() : log.join(QLatin1Char('\n')) + QStringLiteral("\n\n")));
    else
        statusBar()->showMessage(log.isEmpty() ? tr("%1: done").arg(plugin.commands[size_t(command)].label) : log.last(), 6000);
}

QString MainWindow::runPlugin(const plugins::Plugin& plugin, int command, const QJsonObject& args, const plugins::Access& access,
                              QStringList* log)
{
    if (editorActive())
        stopPlayback(false);
    statusBar()->showMessage(tr("Plugin: %1...").arg(plugin.commands[size_t(command)].label));
    QApplication::setOverrideCursor(Qt::WaitCursor);
    // Everything it does is one undo step; mvp.rollback takes back what it has done so far.
    QUndoStack* undo = m_project->undoStack();
    const QString step = tr("Plugin: %1").arg(QString(plugin.commands[size_t(command)].label).remove(QStringLiteral("...")));
    const int before = undo->index();
    undo->beginMacro(step);
    const QString error = plugins::run(*m_mcp, plugin, command, args, access, [undo, step, before] {
        undo->endMacro();
        if (undo->index() > before)
            undo->undo();
        undo->beginMacro(step);
    }, log);
    undo->endMacro();
    // (a run that changed nothing, like one that only reports, leaves no empty step in Edit > Undo)
    if (undo->index() > before && undo->command(undo->index() - 1)->childCount() == 0) {
        const_cast<QUndoCommand*>(undo->command(undo->index() - 1))->setObsolete(true);
        undo->undo();
    }
    QApplication::restoreOverrideCursor();
    statusBar()->clearMessage();
    return error;
}

void MainWindow::showPluginManager()
{
    QDialog dlg(this);
    dlg.setObjectName(QStringLiteral("pluginManager"));
    dlg.setWindowTitle(tr("Manage Plugins"));
    dlg.resize(620, 520);
    auto* layout = new QVBoxLayout(&dlg);
    auto* intro = new QLabel(tr("Tick a plugin to turn it on: its commands go in Tools > Plugins, and a plugin with a tab gets "
                                "it beside Editor, Live and Deliver. Every plugin starts off."));
    intro->setWordWrap(true);
    layout->addWidget(intro);
    auto* list = new QListWidget;
    list->setObjectName(QStringLiteral("pluginList"));
    layout->addWidget(list, 1);
    auto* about = new QLabel;
    about->setWordWrap(true);
    about->setMinimumHeight(60);
    about->setAlignment(Qt::AlignTop | Qt::AlignLeft);
    layout->addWidget(about);
    const std::vector<plugins::Plugin> all = plugins::load();
    for (const plugins::Plugin& p : all) {
        QString kind = p.bundled ? tr("comes with MVP") : tr("yours");
        if (!p.tab.isEmpty())
            kind += tr(", the %1 tab").arg(p.tab);
        auto* item = new QListWidgetItem(QStringLiteral("%1 %2  (%3)").arg(p.name, p.version, kind), list);
        item->setFlags(item->flags() | Qt::ItemIsUserCheckable);
        item->setCheckState(plugins::enabled(p.id) ? Qt::Checked : Qt::Unchecked);
        item->setData(Qt::UserRole, p.id);
        QStringList commands;
        for (const plugins::Command& c : p.commands)
            commands << QString(c.label).remove(QStringLiteral("..."));
        item->setData(Qt::UserRole + 1, QStringLiteral("%1\n\n%2: %3").arg(p.description, tr("Commands"), commands.join(QStringLiteral(", "))));
    }
    if (all.empty())
        about->setText(tr("No plugins found."));
    connect(list, &QListWidget::currentItemChanged, &dlg, [about](QListWidgetItem* item) {
        about->setText(item ? item->data(Qt::UserRole + 1).toString() : QString());
    });
    // (on at once: the menu fills when it opens, and the tabs come and go now)
    connect(list, &QListWidget::itemChanged, &dlg, [this](QListWidgetItem* item) {
        const QString id = item->data(Qt::UserRole).toString();
        const bool on = item->checkState() == Qt::Checked;
        if (plugins::enabled(id) != on) {
            plugins::setEnabled(id, on);
            refreshPluginTabs();
        }
    });
    auto* row = new QHBoxLayout;
    auto setAll = [list](bool on) {
        for (int i = 0; i < list->count(); ++i)
            list->item(i)->setCheckState(on ? Qt::Checked : Qt::Unchecked);
    };
    auto* allOn = new QPushButton(tr("Turn All On"));
    auto* allOff = new QPushButton(tr("Turn All Off"));
    auto* folder = new QPushButton(tr("Open Plugins Folder"));
    connect(allOn, &QPushButton::clicked, &dlg, [setAll] { setAll(true); });
    connect(allOff, &QPushButton::clicked, &dlg, [setAll] { setAll(false); });
    connect(folder, &QPushButton::clicked, &dlg, [] {
        QDir().mkpath(plugins::userFolder());
        QDesktopServices::openUrl(QUrl::fromLocalFile(plugins::userFolder()));
    });
    row->addWidget(allOn);
    row->addWidget(allOff);
    row->addWidget(folder);
    row->addStretch(1);
    auto* close = new QDialogButtonBox(QDialogButtonBox::Close);
    connect(close, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
    row->addWidget(close);
    layout->addLayout(row);
    if (list->count())
        list->setCurrentRow(0);
    dlg.exec();
}

namespace {
// A popped-out plugin tab's window: closing it puts the tab back.
class PluginWindow : public QWidget {
public:
    std::function<void()> closing;
    using QWidget::QWidget;

protected:
    void closeEvent(QCloseEvent* e) override
    {
        if (closing)
            closing();
        e->accept();
    }
};
} // namespace

void MainWindow::updateLiveWatched()
{
    bool watched = m_modes->currentWidget() && m_modes->currentWidget()->property("watchesLive").toBool();
    for (QWidget* w : std::as_const(m_pluginWindows))
        for (QWidget* page : w->findChildren<QWidget*>(QString(), Qt::FindDirectChildrenOnly))
            watched = watched || (w->isVisible() && page->property("watchesLive").toBool());
    m_live->setWatched(watched);
}

void MainWindow::popOutPluginTab(QWidget* page)
{
    const int index = m_modes->indexOf(page);
    if (index < 0)
        return;
    const QString id = page->objectName().mid(int(qstrlen("pluginTab:"))), title = m_modes->tabText(index);
    m_modes->removeTab(index);
    auto* window = new PluginWindow(this, Qt::Window);
    window->setObjectName(QStringLiteral("pluginWindow:%1").arg(id));
    window->setWindowTitle(tr("%1 - Mutant Video Producer").arg(title));
    window->setProperty("tabTitle", title);
    auto* layout = new QVBoxLayout(window);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    auto* bar = new QHBoxLayout;
    bar->setContentsMargins(8, 6, 8, 6);
    bar->addStretch(1);
    auto* back = new QPushButton(tr("Put Back in a Tab"));
    back->setObjectName(QStringLiteral("pluginPutBack"));
    bar->addWidget(back);
    layout->addLayout(bar);
    layout->addWidget(page, 1);
    page->show();
    connect(back, &QPushButton::clicked, this, [this, page] { putBackPluginTab(page); });
    window->closing = [this, page] { QTimer::singleShot(0, this, [this, page] { putBackPluginTab(page); }); };
    m_pluginWindows.insert(id, window);
    window->resize(std::max(900, page->width()), std::max(600, page->height() + 40));
    window->show();
    window->activateWindow();
    updateLiveWatched();
}

void MainWindow::putBackPluginTab(QWidget* page)
{
    const QString id = page->objectName().mid(int(qstrlen("pluginTab:")));
    QWidget* window = m_pluginWindows.take(id);
    if (!window)
        return;
    // (its place: after Deliver, in the plugins' order, among the tabs that are there)
    QStringList order;
    for (const plugins::Plugin& p : plugins::load())
        if (!p.tab.isEmpty() && plugins::enabled(p.id))
            order << p.id;
    int at = m_modes->count();
    for (int i = 0; i < m_modes->count(); ++i) {
        const QString other = m_modes->widget(i)->objectName();
        if (other.startsWith(QLatin1String("pluginTab:")) && order.indexOf(other.mid(int(qstrlen("pluginTab:")))) > order.indexOf(id)) {
            at = i;
            break;
        }
    }
    const QString title = window->property("tabTitle").toString();
    page->setParent(nullptr);
    m_modes->insertTab(at, page, title);
    m_modes->setCurrentWidget(page);
    static_cast<PluginWindow*>(window)->closing = {};
    window->setObjectName(QString()); // (gone: until it's deleted, nothing finds it by its name)
    window->close();
    window->deleteLater();
    updateLiveWatched();
}

void MainWindow::refreshPluginTabs()
{
    // Popped-out tabs' windows go (their pages with them), then out with the tabs there are (a page's own connections
    // go with it), in with the turned-on plugins' tabs.
    for (QWidget* w : std::as_const(m_pluginWindows)) {
        static_cast<PluginWindow*>(w)->closing = {};
        w->close();
        w->deleteLater();
    }
    m_pluginWindows.clear();
    if (!m_modes->tabBar()->property("pluginMenu").toBool()) { // (once: right-click a plugin's tab to pop it out)
        m_modes->tabBar()->setProperty("pluginMenu", true);
        m_modes->tabBar()->setContextMenuPolicy(Qt::CustomContextMenu);
        connect(m_modes->tabBar(), &QWidget::customContextMenuRequested, this, [this](const QPoint& at) {
            const int index = m_modes->tabBar()->tabAt(at);
            QWidget* page = index >= 0 ? m_modes->widget(index) : nullptr;
            if (!page || !page->objectName().startsWith(QLatin1String("pluginTab:")))
                return;
            QMenu menu(this);
            menu.addAction(tr("Pop Out to a Window"), this, [this, page] { popOutPluginTab(page); });
            menu.exec(m_modes->tabBar()->mapToGlobal(at));
        });
    }
    for (int i = m_modes->count() - 1; i >= 0; --i)
        if (QWidget* page = m_modes->widget(i); page->objectName().startsWith(QLatin1String("pluginTab:"))) {
            if (m_modes->currentIndex() == i)
                m_modes->setCurrentIndex(0);
            m_modes->removeTab(i);
            page->deleteLater();
        }
    for (const plugins::Plugin& p : plugins::load()) {
        if (p.tab.isEmpty() || !plugins::enabled(p.id))
            continue;
        if (!p.canvas.isEmpty()) {
            // A canvas: the plugin's script draws the whole tab. What it changes goes into Edit > Undo a gesture at a time
            // (empty steps left out), and the Live tab keeps rendering while it's shown (it may show the Live picture).
            QUndoStack* undo = m_project->undoStack();
            auto before = std::make_shared<int>(0);
            plugins::CanvasHost host;
            host.liveFrame = [this] { return m_live->outputImage(); };
            host.frame = [this](double seconds, int width) { return m_mcp->renderFrame(seconds, width); };
            host.peaks = [this](int track, double from, double to, int columns, bool* ready) {
                return m_timeline->trackPeaks(track, TimeUs(from * kUsPerSecond), TimeUs(to * kUsPerSecond), std::clamp(columns, 1, 8192), ready);
            };
            host.step = [undo, before, name = tr("Plugin: %1").arg(p.name)](bool begin) {
                if (begin) {
                    *before = undo->index();
                    undo->beginMacro(name);
                    return;
                }
                undo->endMacro();
                if (undo->index() > *before && undo->command(undo->index() - 1)->childCount() == 0) {
                    const_cast<QUndoCommand*>(undo->command(undo->index() - 1))->setObsolete(true);
                    undo->undo();
                }
            };
            host.rollback = [undo, before, name = tr("Plugin: %1").arg(p.name)] {
                undo->endMacro();
                if (undo->index() > *before)
                    undo->undo();
                undo->beginMacro(name);
            };
            host.allowed = [this, p] { return trustPlugin(p); };
            QWidget* page = plugins::canvas(*m_mcp, p, std::move(host));
            page->setObjectName(QStringLiteral("pluginTab:%1").arg(p.id));
            page->setProperty("watchesLive", true);
            const int index = m_modes->addTab(page, p.tab);
            m_modes->setTabToolTip(index, tr("%1 %2 (a plugin)").arg(p.name, p.version));
            continue;
        }
        // Its commands down the left, each its form and a Run button; what they say (mvp.log) on the right.
        auto* page = new QWidget;
        page->setObjectName(QStringLiteral("pluginTab:%1").arg(p.id));
        auto* row = new QHBoxLayout(page);
        auto* scroll = new QScrollArea;
        scroll->setWidgetResizable(true);
        scroll->setFrameShape(QFrame::NoFrame);
        scroll->setMinimumWidth(420);
        scroll->setMaximumWidth(620);
        auto* list = new QWidget;
        auto* column = new QVBoxLayout(list);
        if (!p.description.isEmpty()) {
            auto* about = new QLabel(p.description);
            about->setWordWrap(true);
            column->addWidget(about);
        }
        auto* output = new QPlainTextEdit;
        output->setObjectName(QStringLiteral("pluginOutput:%1").arg(p.id));
        output->setReadOnly(true);
        output->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont)); // (so a script's maps and tables line up)
        output->setLineWrapMode(QPlainTextEdit::NoWrap);
        output->setPlaceholderText(tr("What %1 says shows here.").arg(p.name));
        auto forms = std::make_shared<std::vector<plugins::Form>>();
        auto run = [this, p, forms, output](int i) {
            if (!trustPlugin(p))
                return;
            const plugins::Form& f = (*forms)[size_t(i)];
            if (const QString why = f.check(); !why.isEmpty()) {
                output->setPlainText(why);
                return;
            }
            QJsonObject args;
            plugins::Access access;
            f.collect(&args, &access);
            QStringList log;
            const QString error = runPlugin(p, i, args, access, &log);
            if (!error.isEmpty())
                log << QString() << error << tr("Anything it changed before that is one step in Edit > Undo.");
            output->setPlainText(log.join(QLatin1Char('\n')));
            if (error.isEmpty())
                statusBar()->showMessage(tr("%1: done").arg(QString(p.commands[size_t(i)].label).remove(QStringLiteral("..."))), 4000);
        };
        for (int i = 0; i < int(p.commands.size()); ++i) {
            const plugins::Command& c = p.commands[size_t(i)];
            auto* box = new QGroupBox(QString(c.label).remove(QStringLiteral("...")));
            auto* v = new QVBoxLayout(box);
            if (!c.description.isEmpty()) {
                auto* about = new QLabel(c.description);
                about->setWordWrap(true);
                v->addWidget(about);
            }
            forms->push_back(plugins::form(p, i));
            v->addWidget(forms->back().widget);
            auto* go = new QPushButton(c.onShow ? tr("Refresh") : tr("Run"));
            go->setObjectName(QStringLiteral("pluginRun:%1:%2").arg(p.id).arg(i));
            v->addWidget(go, 0, Qt::AlignRight);
            // (after the click has finished: a command refuses to edit while the mouse is down)
            connect(go, &QPushButton::clicked, this, [this, run, i] { QTimer::singleShot(0, this, [run, i] { run(i); }); });
            column->addWidget(box);
        }
        column->addStretch(1);
        scroll->setWidget(list);
        row->addWidget(scroll);
        row->addWidget(output, 1);
        const int index = m_modes->addTab(page, p.tab);
        m_modes->setTabToolTip(index, tr("%1 %2 (a plugin)").arg(p.name, p.version));
        // Commands marked runOnShow run each time the tab comes up (a summary of the project, say).
        connect(m_modes, &QTabWidget::currentChanged, page, [this, page, p, run](int now) {
            if (m_modes->widget(now) == page)
                for (int i = 0; i < int(p.commands.size()); ++i)
                    if (p.commands[size_t(i)].onShow)
                        QTimer::singleShot(0, this, [run, i] { run(i); });
        });
    }
}

QString MainWindow::runPluginForTests(const QString& id, int command, const QJsonObject& args, const plugins::Access& access,
                                     QStringList* log)
{
    for (const plugins::Plugin& p : plugins::load())
        if (p.id == id && command < int(p.commands.size()))
            return runPlugin(p, command, args, access, log);
    return QStringLiteral("no plugin %1").arg(id);
}
