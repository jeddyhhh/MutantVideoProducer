#include "ui/CleanUpDialog.h"

#include "core/AiRuntime.h"
#include "core/Brand.h"
#include "core/Proxy.h"
#include "ui/CrashReport.h"
#include "ui/Help.h"

#include <QApplication>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QDirIterator>
#include <QHeaderView>
#include <QLabel>
#include <QLocale>
#include <QMessageBox>
#include <QPushButton>
#include <QStorageInfo>
#include <QTreeWidget>
#include <QVBoxLayout>

namespace {

qint64 bytesIn(const QString& dir)
{
    qint64 total = 0;
    for (QDirIterator it(dir, QDir::Files | QDir::Hidden | QDir::System, QDirIterator::Subdirectories); it.hasNext();) {
        it.next();
        total += it.fileInfo().size();
    }
    return total;
}

QString cacheDir(const QString& name)
{
    return QDir(brand::storageLocation(QStandardPaths::CacheLocation)).filePath(name);
}

struct Item {
    QString name, what;
    bool ticked;
    std::function<qint64()> size;
    std::function<bool()> clear; // false: some of it stayed (in use)
};

} // namespace

void showCleanUp(QWidget* parent, const QString& prerenderDir, const std::function<void()>& clearPrerender)
{
    const std::vector<Item> items = {
        {QObject::tr("Old AI engine installs"), QObject::tr("Left behind when an engine was installed again. The engines in use stay."), true,
         [] {
             qint64 total = 0;
             for (const QString& dir : aiRuntimeUnused())
                 total += bytesIn(dir);
             return total;
         },
         [] { return removeUnusedAiRuntimes(false); }},
        {QObject::tr("AI engine downloads"), QObject::tr("Kept to install engines again faster; downloaded again when needed."), true,
         [] { return bytesIn(QDir(aiRuntimeRoot()).filePath(QStringLiteral("cache"))); },
         [] { return removeUnusedAiRuntimes(true); }},
        {QObject::tr("Pre-rendered preview frames"), QObject::tr("Made again as the preview plays."), true, [prerenderDir] { return bytesIn(prerenderDir); },
         [clearPrerender] {
             clearPrerender();
             return true;
         }},
        {QObject::tr("Thumbnails"), QObject::tr("Pictures of files and Live clips, made again when they are shown."), true,
         [] { return bytesIn(cacheDir(QStringLiteral("thumbnails"))) + bytesIn(cacheDir(QStringLiteral("live-thumbs"))); },
         [] {
             return QDir(cacheDir(QStringLiteral("thumbnails"))).removeRecursively() && QDir(cacheDir(QStringLiteral("live-thumbs"))).removeRecursively();
         }},
        {QObject::tr("Stabilization analysis"), QObject::tr("Done again the next time an event is stabilized."), true,
         [] { return bytesIn(cacheDir(QStringLiteral("stabilize"))); }, [] { return QDir(cacheDir(QStringLiteral("stabilize"))).removeRecursively(); }},
        {QObject::tr("Proxies"), QObject::tr("Light copies of heavy video. The preview plays the originals until you make them again."), false,
         [] { return proxy::totalBytes(); },
         [] {
             proxy::removeAll();
             return true;
         }},
        {QObject::tr("Crash reports"), QObject::tr("Reports of earlier crashes, already shown when the program started again."), true,
         [] { return bytesIn(crash::folder()); },
         [] {
             bool ok = true;
             for (const QFileInfo& f : QDir(crash::folder()).entryInfoList(QDir::Files))
                 ok = QFile::remove(f.absoluteFilePath()) && ok;
             return ok;
         }},
    };

    QDialog dlg(parent);
    dlg.setWindowTitle(QObject::tr("Clean Up Disk Space"));
    dlg.setObjectName(QStringLiteral("cleanUpDialog"));
    dlg.resize(760, 420);
    auto* layout = new QVBoxLayout(&dlg);
    auto* intro = new QLabel(QObject::tr("What Mutant Video Producer keeps on the disk. Tick what to take away: nothing in your projects is "
                                         "touched, and everything here is made again when it's needed."));
    intro->setWordWrap(true);
    layout->addWidget(intro);
    auto* list = new QTreeWidget;
    list->setObjectName(QStringLiteral("cleanUpList"));
    list->setColumnCount(3);
    list->setHeaderLabels({QObject::tr("What"), QObject::tr("Size"), QObject::tr("About it")});
    list->setRootIsDecorated(false);
    list->header()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    list->header()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    list->header()->setSectionResizeMode(2, QHeaderView::Stretch);
    list->setWordWrap(true);
    layout->addWidget(list, 1);
    auto* totals = new QLabel;
    layout->addWidget(totals);
    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Close);
    auto* clean = buttons->addButton(QObject::tr("Clean Up"), QDialogButtonBox::ActionRole);
    clean->setObjectName(QStringLiteral("cleanUpNow"));
    help::addButton(buttons, QStringLiteral("options.md#clean-up-disk-space"));
    layout->addWidget(buttons);
    QObject::connect(buttons, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);

    const QLocale locale;
    std::vector<qint64> sizes(items.size(), 0);
    auto measure = [&] {
        QApplication::setOverrideCursor(Qt::WaitCursor);
        list->clear();
        for (size_t i = 0; i < items.size(); ++i) {
            sizes[i] = items[i].size();
            auto* row = new QTreeWidgetItem(list, {items[i].name, locale.formattedDataSize(sizes[i], 1, QLocale::DataSizeTraditionalFormat), items[i].what});
            row->setFlags(row->flags() | Qt::ItemIsUserCheckable);
            row->setCheckState(0, items[i].ticked && sizes[i] > 0 ? Qt::Checked : Qt::Unchecked);
            if (sizes[i] == 0)
                row->setDisabled(true);
        }
        QApplication::restoreOverrideCursor();
    };
    auto sum = [&] {
        qint64 chosen = 0;
        for (int i = 0; i < list->topLevelItemCount(); ++i)
            if (list->topLevelItem(i)->checkState(0) == Qt::Checked)
                chosen += sizes[size_t(i)];
        const QStorageInfo disk(brand::storageLocation(QStandardPaths::AppLocalDataLocation));
        totals->setText(QObject::tr("Ticked: %1. Free on %2: %3.")
                            .arg(locale.formattedDataSize(chosen, 1, QLocale::DataSizeTraditionalFormat), QDir::toNativeSeparators(disk.rootPath()),
                                 locale.formattedDataSize(disk.bytesAvailable(), 1, QLocale::DataSizeTraditionalFormat)));
        clean->setEnabled(chosen > 0);
    };
    QObject::connect(list, &QTreeWidget::itemChanged, &dlg, [&] { sum(); });
    QObject::connect(clean, &QPushButton::clicked, &dlg, [&] {
        QStringList stayed;
        QApplication::setOverrideCursor(Qt::WaitCursor);
        for (int i = 0; i < list->topLevelItemCount(); ++i)
            if (list->topLevelItem(i)->checkState(0) == Qt::Checked && !items[size_t(i)].clear())
                stayed << items[size_t(i)].name;
        QApplication::restoreOverrideCursor();
        measure();
        sum();
        if (!stayed.isEmpty())
            QMessageBox::information(&dlg, dlg.windowTitle(),
                                     QObject::tr("Some files were in use and stay until the next clean-up: %1.").arg(stayed.join(QStringLiteral(", "))));
    });
    measure();
    sum();
    dlg.exec();
}
