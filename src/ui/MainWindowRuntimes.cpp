#include "ui/MainWindow.h"
#include "core/StemSeparation.h"
#include "ui/VoiceJob.h"
#include "core/AiRuntime.h"
#include "core/Voice.h"
#include "ui/OpenInExplorer.h"
#include <QDir>
#include <QDirIterator>
#include <QTreeWidget>
#include <QUuid>
#include <QHeaderView>
#include <QApplication>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFileDialog>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QGroupBox>
#include <QStorageInfo>
#include <functional>
#include <QLabel>
#include <QMessageBox>
#include <QProgressDialog>
#include <QPushButton>
#include <QScopedValueRollback>
#include <QVBoxLayout>
#include <algorithm>

bool MainWindow::installAiComponent(const QString& id, const QString& device, QString* error)
{
    auto fail = [&](const QString& message) {
        if (error)
            *error = message;
        return false;
    };
    if (m_aiInstallBusy || voiceJob()->busy())
        return fail(tr("Wait for the current AI installation or voice generation to finish."));
    QString problem;
    const auto runtimes = parseAiRuntimes(aiRuntimeCatalog(), &problem);
    const auto found = std::find_if(runtimes.begin(), runtimes.end(), [&](const AiRuntime& r) { return r.id == id; });
    if (found == runtimes.end())
        return fail(problem.isEmpty() ? tr("This AI component is not available in this build.") : problem);
    QScopedValueRollback<bool> busy(m_aiInstallBusy, true);
    QProgressDialog progress(tr("Preparing %1").arg(found->name), tr("Cancel"), 0, 1000, this);
    progress.setWindowTitle(tr("Install AI Component"));
    progress.setWindowModality(Qt::WindowModal);
    progress.setMinimumDuration(0);
    progress.setAutoClose(false);
    progress.setAutoReset(false);
    progress.resize(700, 300);
    return installAiRuntime(
        *found, device.isEmpty() ? QStringLiteral("cpu") : device,
        [&](double value, const QString& message) {
            progress.setLabelText(message);
            progress.setValue(int(value * 1000));
            QApplication::processEvents();
            return !progress.wasCanceled();
        },
        error);
}
void MainWindow::aiComponents()
{
    QDialog dialog(this);
    dialog.setWindowTitle(tr("AI Components"));
    dialog.setObjectName(QStringLiteral("aiComponentsDialog"));
    dialog.resize(760, 680);
    auto* layout = new QVBoxLayout(&dialog);
    auto* intro = new QLabel(
        tr("Optional AI engines: speech, voice conversion and splitting sound into parts. Each one is downloaded from its makers the first "
           "time you install it, into a private folder of Mutant Video Producer: nothing else needs installing. Installed engines work "
           "offline and every profile shares them."));
    intro->setWordWrap(true);
    layout->addWidget(intro);
    // Where they go: the default is in the user's app data (usually C:), which may be short of the 6-12 GB setup needs.
    auto* where = new QLabel;
    where->setObjectName(QStringLiteral("aiComponentsFolder"));
    where->setWordWrap(true);
    where->setTextInteractionFlags(Qt::TextSelectableByMouse);
    auto* choose = new QPushButton(tr("Folder..."));
    choose->setObjectName(QStringLiteral("aiComponentsChooseFolder"));
    auto* reset = new QPushButton(tr("Default"));
    auto* folderRow = new QHBoxLayout;
    folderRow->addWidget(where, 1);
    folderRow->addWidget(choose);
    folderRow->addWidget(reset);
    layout->addLayout(folderRow);
    const bool fromEnvironment = !qEnvironmentVariable("MVP_AI_RUNTIME_DIR").isEmpty();
    std::vector<std::function<void()>> refreshers;
    auto showFolder = [=] {
        const QString root = aiRuntimeRoot();
        QDir().mkpath(root);
        const QStorageInfo disk(root);
        where->setText(tr("Engines folder: %1 (%2 GB free on %3)%4")
                           .arg(QDir::toNativeSeparators(root))
                           .arg(double(disk.bytesAvailable()) / (1024.0 * 1024 * 1024), 0, 'f', 1)
                           .arg(QDir::toNativeSeparators(disk.rootPath()))
                           .arg(fromEnvironment ? tr(", set by MVP_AI_RUNTIME_DIR") : QString()));
        choose->setEnabled(!fromEnvironment);
        reset->setEnabled(!fromEnvironment && QDir(root).absolutePath() != QDir(aiRuntimeDefaultRoot()).absolutePath());
    };
    showFolder();
    auto moveTo = [&, showFolder](const QString& folder) {
        const QString before = aiRuntimeRoot();
        QString error;
        if (!setAiRuntimeRoot(folder, &error)) {
            QMessageBox::warning(&dialog, tr("AI Components"), error);
            return;
        }
        showFolder();
        for (const auto& refresh : refreshers)
            refresh();
        if (QDir(before).absolutePath() != QDir(aiRuntimeRoot()).absolutePath() && QDir(before).exists()
            && !QDir(before).entryList(QDir::Dirs | QDir::NoDotAndDotDot).isEmpty())
            QMessageBox::information(&dialog, tr("AI Components"),
                                     tr("Engines are now installed to and loaded from %1. Engines installed before stay in %2 and aren't "
                                        "used from there: install them again here. You can delete the old folder afterwards.")
                                         .arg(QDir::toNativeSeparators(aiRuntimeRoot()), QDir::toNativeSeparators(before)));
    };
    connect(choose, &QPushButton::clicked, &dialog, [&, moveTo] {
        const QString folder = QFileDialog::getExistingDirectory(&dialog, tr("Folder for AI Engines"), aiRuntimeRoot());
        const QString sub = QStringLiteral("Mutant Video Producer AI"); // (its own folder inside the one chosen, unless that's it)
        if (!folder.isEmpty())
            moveTo(QFileInfo(folder).fileName() == sub ? folder : QDir(folder).filePath(sub));
    });
    connect(reset, &QPushButton::clicked, &dialog, [moveTo] { moveTo(QString()); });
    QString problem;
    const auto runtimes = parseAiRuntimes(aiRuntimeCatalog(), &problem);
    if (runtimes.empty()) {
        auto* label = new QLabel(problem);
        label->setWordWrap(true);
        layout->addWidget(label);
    }
    for (const auto& runtime : runtimes) {
        layout->addWidget(new QLabel(QStringLiteral("<b>%1</b>").arg(runtime.name.toHtmlEscaped())));
        auto* status = new QLabel;
        status->setWordWrap(true);
        layout->addWidget(status);
        auto refresh = [=] {
            const QString path = runtime.id == "speech" ? VoiceJob::workerPath() : runtime.id == "stems" ? stems::workerPath() : rvcWorkerPath();
            status->setText(QFileInfo::exists(path) ? tr("Installed — ready to use. Install again to repair it, or to switch between CPU and NVIDIA.")
                                                    : tr("Not installed."));
        };
        refresh();
        refreshers.push_back(refresh);
        auto* mode = new QComboBox;
        mode->addItem(tr("CPU — smaller download, works on any supported PC"), "cpu");
        mode->addItem(tr("NVIDIA graphics card — much faster, larger download, needs an up-to-date NVIDIA driver"), "cuda");
        layout->addWidget(mode);
        auto* detail = new QLabel(
            runtime.id == "speech"
                ? tr("Speech: about 100–500 MB. To run on an NVIDIA card it also needs Voice Conversion (RVC) installed for NVIDIA: they "
                     "share files. Without it, speech runs on the CPU.")
                : runtime.id == "stems"
                ? tr("Stem Separation (Demucs): splits sound into voice and background, or vocals, drums, bass and other "
                     "(right-click an audio event > Separate Stems). About 1 GB for the CPU, or 3 GB for NVIDIA (much faster); "
                     "its model (about 80 MB) downloads on first use. Allow 3 GB (CPU) or 10 GB (NVIDIA) of free space while it installs.")
                : tr("Voice Conversion (RVC): about 500 MB for the CPU, or 3 GB for NVIDIA. Allow 5 GB (CPU) or 12 GB (NVIDIA) of free space while it installs."));
        detail->setWordWrap(true);
        layout->addWidget(detail);
        auto* install = new QPushButton(tr("Download && Install / Repair"));
        layout->addWidget(install);
        connect(install, &QPushButton::clicked, &dialog, [&, runtime, refresh, mode, install] {
            install->setEnabled(false);
            mode->setEnabled(false);
            choose->setEnabled(false);
            QString error;
            if (!installAiComponent(runtime.id, mode->currentData().toString(), &error))
                QMessageBox::warning(&dialog, tr("AI Component"), error);
            refresh();
            showFolder();
            install->setEnabled(true);
            mode->setEnabled(true);
        });
    }
    // Everything the engines downloaded besides themselves: the speech recognition models, the voices and their model,
    // the voice conversion files and the voices imported for it, with their sizes, to see what's there and take it away.
    auto* modelsBox = new QGroupBox(tr("Downloaded models and voices"), &dialog);
    modelsBox->setObjectName(QStringLiteral("aiModelsBox"));
    auto* modelsLayout = new QVBoxLayout(modelsBox);
    auto* models = new QTreeWidget(modelsBox);
    models->setObjectName(QStringLiteral("aiModels"));
    models->setColumnCount(2);
    models->setHeaderLabels({tr("What"), tr("Size")});
    models->setRootIsDecorated(false);
    models->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    models->header()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    models->setMinimumHeight(140);
    modelsLayout->addWidget(models);
    const QString speechDir = QFileInfo(whisperModelPath(QStringLiteral("_"))).absolutePath(), voiceDir = voiceDataDir();
    auto sizeText = [](qint64 bytes) {
        return bytes >= qint64(1) << 30 ? tr("%1 GB").arg(double(bytes) / (qint64(1) << 30), 0, 'f', 1)
                                        : tr("%1 MB").arg(std::max(0.1, double(bytes) / (1 << 20)), 0, 'f', 1);
    };
    auto folderSize = [](const QString& path) {
        qint64 total = 0;
        for (QDirIterator it(path, QDir::Files, QDirIterator::Subdirectories); it.hasNext();)
            total += QFileInfo(it.next()).size();
        return total;
    };
    std::function<void()> refreshModels = [=] {
        models->clear();
        auto add = [&](const QString& what, const QString& path, qint64 bytes) {
            auto* item = new QTreeWidgetItem(models, {what, sizeText(bytes)});
            item->setData(0, Qt::UserRole, path);
            item->setToolTip(0, QDir::toNativeSeparators(path));
        };
        for (const QFileInfo& f : QDir(speechDir).entryInfoList({QStringLiteral("*.bin")}, QDir::Files, QDir::Name))
            add(tr("Speech recognition model (Auto Captions): %1").arg(f.completeBaseName().remove(QStringLiteral("ggml-"))), f.filePath(), f.size());
        for (const QFileInfo& f : QDir(voiceDir).entryInfoList({QStringLiteral("*.onnx")}, QDir::Files, QDir::Name))
            add(tr("Speech model (Generate Voice): %1").arg(f.completeBaseName()), f.filePath(), f.size());
        for (const QFileInfo& f : QDir(voiceDir + QStringLiteral("/voices")).entryInfoList({QStringLiteral("*.bin")}, QDir::Files, QDir::Name))
            add(tr("Voice (Generate Voice): %1").arg(f.completeBaseName()), f.filePath(), f.size());
        // Voice conversion: the files every voice shares, and each voice imported for it (in a folder named by a UUID).
        const QDir rvc(voiceDir + QStringLiteral("/rvc"));
        qint64 shared = 0;
        for (const QFileInfo& f : rvc.entryInfoList(QDir::Files))
            shared += f.size();
        for (const QFileInfo& v : rvc.entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name)) {
            if (QUuid::fromString(v.fileName()).isNull()) {
                shared += folderSize(v.filePath());
                continue;
            }
            const QStringList pth = QDir(v.filePath()).entryList({QStringLiteral("*.pth")}, QDir::Files);
            add(tr("Imported voice for voice conversion: %1").arg(pth.isEmpty() ? v.fileName() : QFileInfo(pth.front()).completeBaseName()),
                v.filePath(), folderSize(v.filePath()));
        }
        if (shared > 0)
            add(tr("Voice conversion files (shared by every imported voice)"), rvc.path() + QStringLiteral("|shared"), shared);
        if (!models->topLevelItemCount()) {
            auto* none = new QTreeWidgetItem(models, {tr("Nothing downloaded yet"), QString()});
            none->setFlags(Qt::NoItemFlags);
        }
    };
    refreshModels();
    auto* modelButtons = new QHBoxLayout;
    auto* remove = new QPushButton(tr("Remove..."), modelsBox);
    remove->setObjectName(QStringLiteral("aiModelsRemove"));
    remove->setToolTip(tr("Delete the selected model or voice from the disk (it can be downloaded again)"));
    auto* openSpeech = new QPushButton(tr("Open Folder"), modelsBox);
    openSpeech->setToolTip(tr("Show the selected item's folder"));
    auto* getSpeech = new QPushButton(tr("Get Speech Models..."), modelsBox);
    getSpeech->setToolTip(tr("Tools > Captions > Auto Captions: pick a model; it downloads when you first use it"));
    auto* getVoices = new QPushButton(tr("Get Voices..."), modelsBox);
    getVoices->setToolTip(tr("Tools > Captions > Generate Voice: download voices, and the voice conversion files"));
    for (QPushButton* b : {remove, openSpeech})
        modelButtons->addWidget(b);
    modelButtons->addStretch();
    for (QPushButton* b : {getSpeech, getVoices})
        modelButtons->addWidget(b);
    modelsLayout->addLayout(modelButtons);
    layout->addWidget(modelsBox, 1);
    connect(remove, &QPushButton::clicked, &dialog, [=, &dialog] {
        QTreeWidgetItem* item = models->currentItem();
        const QString path = item ? item->data(0, Qt::UserRole).toString() : QString();
        if (path.isEmpty())
            return;
        if (QMessageBox::question(&dialog, tr("Remove"), tr("Delete %1 (%2) from the disk? It can be downloaded or imported again.")
                                                             .arg(item->text(0), item->text(1)))
            != QMessageBox::Yes)
            return;
        bool ok = true;
        if (path.endsWith(QLatin1String("|shared"))) { // (the shared files only: the imported voices beside them stay)
            const QDir rvc(path.chopped(7));
            for (const QFileInfo& f : rvc.entryInfoList(QDir::Files))
                ok &= QFile::remove(f.filePath());
            for (const QFileInfo& d : rvc.entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot))
                if (QUuid::fromString(d.fileName()).isNull())
                    ok &= QDir(d.filePath()).removeRecursively();
        } else {
            ok = QFileInfo(path).isDir() ? QDir(path).removeRecursively() : QFile::remove(path);
        }
        if (!ok)
            QMessageBox::warning(&dialog, tr("Remove"), tr("It couldn't be deleted: it may be in use (a voice being made). Try again later."));
        refreshModels();
    });
    connect(openSpeech, &QPushButton::clicked, &dialog, [=] {
        QTreeWidgetItem* item = models->currentItem();
        const QString path = item ? item->data(0, Qt::UserRole).toString() : QString();
        openInExplorer(path.isEmpty() ? speechDir : path.section(QLatin1Char('|'), 0, 0));
    });
    connect(getSpeech, &QPushButton::clicked, &dialog, [this, &dialog, refreshModels] {
        dialog.hide();
        autoCaptions();
        refreshModels();
        dialog.show();
    });
    connect(getVoices, &QPushButton::clicked, &dialog, [this, &dialog, refreshModels] {
        dialog.hide();
        generateVoice();
        refreshModels();
        dialog.show();
    });
    auto* note = new QLabel(
        tr("Every download is checked to be exactly the expected file. If you cancel, or a repair fails, the engine you had keeps "
           "working. Remove Background's models come with the program."));
    note->setWordWrap(true);
    layout->addWidget(note);
    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Close);
    layout->addWidget(buttons);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    dialog.exec();
}
