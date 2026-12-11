#include "ui/EffectsBrowser.h"
#include "core/RetroShaders.h"

#include "ui/Theme.h"

#include <algorithm>
#include <QMessageBox>
#include <QMenu>
#include <QContextMenuEvent>
#include "core/Presets.h"

#include "core/AudioEffects.h"
#include "core/Effects.h"
#include "core/Generators.h"
#include "core/NodeGraph.h"

#include <QFrame>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QTreeWidgetItemIterator>
#include <QLabel>
#include <QMimeData>
#include <functional>
#include <map>

namespace {
constexpr int kIdRole = Qt::UserRole;
constexpr int kIsPresetRole = Qt::UserRole + 1;
constexpr int kUserRole = Qt::UserRole + 2;
constexpr int kChainRole = Qt::UserRole + 4;

// Chains (Preset Chains, the Effect Builder's graphs) in orange, single effects in the text colour
QColor chainColour() { return theme::c().dark ? QColor(0xffa040) : QColor(0xc05a00); }

// An item by its place in the tree ("Color/Curves"), to open it again when the list is made again.
QString pathOf(const QTreeWidgetItem* item)
{
    QString path = item->text(0);
    for (const QTreeWidgetItem* p = item->parent(); p; p = p->parent())
        path = p->text(0) + QLatin1Char('/') + path;
    return path;
}

QTreeWidgetItem* presetItem(QTreeWidgetItem* parent, const Preset& p)
{
    auto* item = new QTreeWidgetItem(parent, {p.user ? p.name + QStringLiteral("  (user)") : p.name});
    item->setData(0, kIdRole, p.id);
    item->setData(0, kIsPresetRole, true);
    item->setData(0, kUserRole, p.user);
    item->setToolTip(0, p.description.isEmpty() ? QObject::tr("Preset: drag onto an event, track or device chain") : p.description);
    item->setForeground(0, theme::c().info);
    return item;
}
} // namespace

EffectsBrowser::EffectsBrowser(Kind kind, QWidget* parent) : QTreeWidget(parent), m_kind(kind)
{
    setHeaderHidden(true);
    setColumnCount(1);
    setDragEnabled(true);
    setDragDropMode(QAbstractItemView::DragOnly);
    setSelectionMode(QAbstractItemView::SingleSelection);
    setRootIsDecorated(true);
    populate();
    if (kind == Kind::Effects)
        connect(&nodes::Notifier::instance(), &nodes::Notifier::changed, this, &EffectsBrowser::populate);
    if (kind == Kind::Effects || kind == Kind::AudioEffects || kind == Kind::Pip)
        connect(&PresetLibrary::instance(), &PresetLibrary::changed, this, &EffectsBrowser::populate);

    connect(this, &QTreeWidget::itemDoubleClicked, this, [this](QTreeWidgetItem* item) {
        const QString id = item->data(0, kIdRole).toString();
        if (id.isEmpty())
            return;
        if (item->data(0, kIsPresetRole).toBool())
            emit presetActivated(id);
        else
            emit activated(id);
    });
}

void EffectsBrowser::populate()
{
    m_open.clear(); // (every tab: what was open stays open when the list is made again)
    for (QTreeWidgetItemIterator it(this); *it; ++it)
        if ((*it)->isExpanded())
            m_open.insert(pathOf(*it));
    clear();
    auto groupItem = [this](std::map<QString, QTreeWidgetItem*>& groups, const QString& name, QTreeWidgetItem* parent = nullptr) {
        QTreeWidgetItem*& group = groups[name];
        if (!group) {
            group = parent ? new QTreeWidgetItem(parent, {name}) : new QTreeWidgetItem(this, {name});
            group->setFlags(Qt::ItemIsEnabled);
            QFont f = group->font(0);
            f.setBold(true);
            group->setFont(0, f);
        }
        return group;
    };
    auto section = [this](const QString& title, const QColor& colour, const QString& tip) {
        auto* item = new QTreeWidgetItem(this);
        item->setFlags(Qt::NoItemFlags);
        item->setToolTip(0, tip);
        auto* w = new QWidget;
        auto* l = new QHBoxLayout(w);
        l->setContentsMargins(0, 6, 6, 2);
        l->setSpacing(6);
        auto* label = new QLabel(title);
        label->setStyleSheet(QStringLiteral("color: %1; font-weight: bold; letter-spacing: 1px;").arg(colour.name()));
        auto* line = new QFrame;
        line->setFixedHeight(2);
        line->setStyleSheet(QStringLiteral("background: %1;").arg(colour.name()));
        l->addWidget(label);
        l->addWidget(line, 1, Qt::AlignVCenter);
        w->setToolTip(tip);
        item->setSizeHint(0, w->sizeHint());
        setItemWidget(item, 0, w);
    };
    // Every tab looks like Video FX: a heading with a line, then bold folders, all folded at first.
    auto reopen = [this] {
        for (QTreeWidgetItemIterator it(this); *it; ++it)
            if (m_open.contains(pathOf(*it)))
                (*it)->setExpanded(true);
    };
    if (m_kind == Kind::AudioEffects || m_kind == Kind::Effects || m_kind == Kind::Pip) {
        const bool audio = m_kind == Kind::AudioEffects, pip = m_kind == Kind::Pip;
        const PresetLibrary& lib = PresetLibrary::instance();
        // Preset chains first, grouped by category (not with the PiP moves).
        const std::vector<Preset> chains = pip ? std::vector<Preset>() : lib.chains(audio);
        if (!chains.empty()) {
            std::map<QString, QTreeWidgetItem*> top, sub;
            QTreeWidgetItem* root = groupItem(top, tr("Preset Chains"));
            root->setToolTip(0, tr("Ready-made chains of effects: drag onto an event, a track or the device chain"));
            for (const Preset& p : chains)
                presetItem(groupItem(sub, p.category.isEmpty() ? tr("Other") : p.category, root), p)->setForeground(0, chainColour());
        }
        std::map<QString, QTreeWidgetItem*> groups;
        // "Parent/Child" categories become nested folders.
        std::function<QTreeWidgetItem*(const QString&)> categoryItem = [&](const QString& path) -> QTreeWidgetItem* {
            const int slash = path.lastIndexOf(QLatin1Char('/'));
            if (slash < 0)
                return groupItem(groups, path);
            const bool fresh = !groups.count(path);
            QTreeWidgetItem* parent = categoryItem(path.left(slash));
            QTreeWidgetItem* item = groupItem(groups, path, parent);
            if (fresh)
                item->setText(0, path.mid(slash + 1));
            return item;
        };
        auto addEffect = [&](const QString& id, const QString& name, const QString& category, const QString& description) {
            // (the user's own Effect Builder effects with its examples, under Node Editor)
            auto* item = new QTreeWidgetItem(categoryItem(category == QLatin1String("User Created") ? QStringLiteral("Node Editor") : category), {name});
            item->setData(0, kIdRole, id);
            item->setToolTip(0, description);
            if (id.startsWith(QLatin1String("user."))) { // (a graph of effects, made in the Effect Builder: a chain)
                item->setData(0, kChainRole, true);
                item->setForeground(0, chainColour());
            }
            for (const Preset& p : lib.forEffect(id))
                presetItem(item, p);
            return item;
        };
        if (audio)
            for (const AudioEffectDef& e : audioEffects())
                addEffect(e.id, e.name, e.category, e.description);
        else
            for (const EffectDef& e : videoEffects()) // (the PiP moves on their own tab: "PiP/Arrive" there is "Arrive")
                if (e.category.startsWith(QLatin1String("PiP/")) == pip)
                    addEffect(e.id, e.name, pip ? e.category.mid(4) : e.category, e.description);
        if (!audio && !pip) { // (made in Tools > Effect Builder: the examples' categories in order, then User Created)
            std::vector<const EffectDef*> made = nodes::userEffects();
            std::stable_sort(made.begin(), made.end(), [](const EffectDef* a, const EffectDef* b) {
                const bool userA = a->category == QLatin1String("User Created"), userB = b->category == QLatin1String("User Created");
                return userA != userB ? userB : a->category < b->category;
            });
            for (const EffectDef* e : made)
                addEffect(e->id, e->name, e->category, e->description);
        }
        if (!audio && !pip)
            for (const EffectDef* e : retro::effects()) // (screen shaders: Tools > Get Screen Shaders)
                addEffect(e->id, e->name, e->category, e->description);
        // Two sections, a line between: single effects (white), then chains (orange): Preset Chains and the categories
        // made only of chains (the Effect Builder's).
        std::function<bool(QTreeWidgetItem*)> allChains = [&](QTreeWidgetItem* group) {
            bool any = false;
            for (int i = 0; i < group->childCount(); ++i) {
                QTreeWidgetItem* c = group->child(i);
                if (c->data(0, kIsPresetRole).toBool())
                    continue;
                if (c->data(0, kIdRole).toString().isEmpty() ? !allChains(c) : !c->data(0, kChainRole).toBool())
                    return false;
                any = true;
            }
            return any;
        };
        std::vector<QTreeWidgetItem*> singles, chained;
        while (topLevelItemCount() > 0) {
            QTreeWidgetItem* group = takeTopLevelItem(0);
            const bool chain = group->text(0) == tr("Preset Chains") || allChains(group);
            if (chain) { // (its folders orange too)
                std::function<void(QTreeWidgetItem*)> paint = [&](QTreeWidgetItem* g) {
                    g->setForeground(0, chainColour());
                    for (int i = 0; i < g->childCount(); ++i)
                        if (g->child(i)->data(0, kIdRole).toString().isEmpty())
                            paint(g->child(i));
                };
                paint(group);
            }
            (chain ? chained : singles).push_back(group);
        }
        std::stable_partition(chained.begin(), chained.end(), [this](QTreeWidgetItem* g) { return g->text(0) == tr("Preset Chains"); });
        const QColor single = theme::c().text;
        if (!singles.empty())
            section(pip ? tr("PIP MOVES") : tr("EFFECTS"), single, pip ? tr("Picture-in-picture moves, timed in beats") : tr("Single effects"));
        for (QTreeWidgetItem* g : singles)
            addTopLevelItem(g);
        if (!chained.empty())
            section(tr("CHAINS"), chainColour(), tr("Chains of effects: Preset Chains, and the Effect Builder's effects (graphs of effects)"));
        for (QTreeWidgetItem* g : chained)
            addTopLevelItem(g);
        reopen(); // (everything folded at first; what was open stays open when the list is made again)
    } else if (m_kind == Kind::Generators) {
        section(tr("GENERATORS"), theme::c().text, tr("Media made by MVP: text, titles, credits, solid colours"));
        std::map<QString, QTreeWidgetItem*> groups;
        for (const GeneratorPreset& p : generatorPresets()) {
            auto* item = new QTreeWidgetItem(groupItem(groups, p.category), {p.name});
            item->setData(0, kIdRole, p.id);
            if (const GeneratorDef* def = findGenerator(p.generator))
                item->setToolTip(0, def->description);
        }
        reopen();
    } else {
        section(tr("TRANSITIONS"), theme::c().text, tr("Transitions between events: drag onto a cut"));
        std::map<QString, QTreeWidgetItem*> groups;
        for (const TransitionDef& t : transitions()) {
            auto* item = new QTreeWidgetItem(groupItem(groups, t.category.isEmpty() ? tr("Other") : t.category), {t.name});
            item->setData(0, kIdRole, t.id);
            item->setToolTip(0, t.description);
        }
        reopen();
    }
}

void EffectsBrowser::contextMenuEvent(QContextMenuEvent* e)
{
    QTreeWidgetItem* item = itemAt(e->pos());
    if (!item || !item->data(0, kIsPresetRole).toBool() || !item->data(0, kUserRole).toBool())
        return;
    const QString id = item->data(0, kIdRole).toString();
    QMenu menu;
    menu.addAction(tr("Delete Preset"), this, [this, id] {
        if (QMessageBox::question(this, tr("Delete Preset"), tr("Delete this preset?")) == QMessageBox::Yes)
            PresetLibrary::instance().remove(id);
    });
    menu.exec(e->globalPos());
}

static const char* mimeFor(EffectsBrowser::Kind kind)
{
    switch (kind) {
    case EffectsBrowser::Kind::Effects:
    case EffectsBrowser::Kind::Pip:
    case EffectsBrowser::Kind::AudioEffects: return EffectsBrowser::kEffectMime;
    case EffectsBrowser::Kind::Transitions: return EffectsBrowser::kTransitionMime;
    case EffectsBrowser::Kind::Generators: return EffectsBrowser::kGeneratorMime;
    }
    return EffectsBrowser::kEffectMime;
}

void EffectsBrowser::startDrag(Qt::DropActions)
{
    QTreeWidget::startDrag(Qt::CopyAction);
}

QStringList EffectsBrowser::mimeTypes() const
{
    return {QString::fromLatin1(mimeFor(m_kind)), QString::fromLatin1(kPresetMime)};
}

QMimeData* EffectsBrowser::mimeData(const QList<QTreeWidgetItem*>& items) const
{
    if (items.isEmpty())
        return nullptr;
    const QString id = items.front()->data(0, kIdRole).toString();
    if (id.isEmpty())
        return nullptr;
    auto* mime = new QMimeData;
    mime->setData(QString::fromLatin1(items.front()->data(0, kIsPresetRole).toBool() ? kPresetMime : mimeFor(m_kind)), id.toUtf8());
    return mime;
}
