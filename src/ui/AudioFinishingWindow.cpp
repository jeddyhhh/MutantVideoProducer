#include "ui/AudioFinishingWindow.h"
#include "core/Project.h"
#include <QApplication>
#include <QComboBox>
#include <QDialog>
#include <QDoubleSpinBox>
#include <QFileDialog>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QJsonDocument>
#include <QLabel>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QProgressBar>
#include <QProgressDialog>
#include <QPushButton>
#include <QSaveFile>
#include <QVBoxLayout>
#include <atomic>
#include <chrono>
#include <future>
#include <cmath>

finishing::Report analyzeAudioMix(QWidget* parent, const ProjectSnapshot& snapshot) {
    QProgressDialog progress(QObject::tr("Measuring the final mix (with track and master effects)..."), QObject::tr("Cancel"), 0, 1000, parent);
    if (parent && parent->testAttribute(Qt::WA_DontShowOnScreen)) progress.setAttribute(Qt::WA_DontShowOnScreen);
    progress.setObjectName("audioFinishingProgress");
    progress.setWindowTitle(QObject::tr("Audio Finishing"));
    progress.setWindowModality(Qt::WindowModal); progress.setMinimumDuration(0);
    std::atomic<bool> cancel{false}; std::atomic<int> value{0};
    auto future = std::async(std::launch::async, [snapshot, &cancel, &value] {
        return finishing::analyze(snapshot, [&](double p) { value.store(int(p*1000)); return !cancel.load(); });
    });
    while (future.wait_for(std::chrono::milliseconds(20)) != std::future_status::ready) {
        progress.setValue(value.load()); QApplication::processEvents();
        if (progress.wasCanceled()) cancel.store(true);
    }
    auto report = future.get(); progress.close(); return report;
}

void showAudioFinishing(QWidget* parent, Project* project) {
    QDialog dialog(parent);
    if (parent && parent->testAttribute(Qt::WA_DontShowOnScreen)) dialog.setAttribute(Qt::WA_DontShowOnScreen);
    dialog.setWindowTitle(QObject::tr("Audio Finishing")); dialog.setObjectName("audioFinishingWindow"); dialog.resize(760, 630);
    auto* layout = new QVBoxLayout(&dialog);
    auto* hint = new QLabel(QObject::tr("Measures how loud the whole final mix is (after fades, ducking, envelopes, Track FX and Master FX), then sets it to the level the place you publish to expects."));
    hint->setWordWrap(true); layout->addWidget(hint);
    auto* preset = new QComboBox; preset->setObjectName("audioFinishingPreset");
    for (const auto& target : finishing::targets()) preset->addItem(target.name);
    preset->addItem(QObject::tr("Custom"));
    auto* lufs = new QDoubleSpinBox; lufs->setRange(-36,-5); lufs->setDecimals(1); lufs->setSuffix(" LUFS"); lufs->setValue(-16);
    lufs->setObjectName("audioFinishingTarget");
    auto* ceiling = new QDoubleSpinBox; ceiling->setRange(-12,0); ceiling->setDecimals(1); ceiling->setSuffix(" dBTP"); ceiling->setValue(-1.5);
    ceiling->setObjectName("audioFinishingCeiling");
    auto* form = new QFormLayout; lufs->setToolTip(QObject::tr("How loud it should sound overall, in LUFS (loudness units). YouTube and Spotify play at about -14; "
                                   "TV uses -23 or -24. Lower numbers are quieter."));
    ceiling->setToolTip(QObject::tr("The loudest single moment allowed, in dBTP (true peak). -1 to -2 leaves room so the sound doesn't "
                                    "crackle once it's squeezed for upload."));
    form->addRow(QObject::tr("Publishing to"),preset); form->addRow(QObject::tr("Loudness target"),lufs); form->addRow(QObject::tr("Peak ceiling"),ceiling); layout->addLayout(form);
    auto* values = new QLabel(QObject::tr("Not measured yet.")); values->setObjectName("audioFinishingMeasurements"); values->setTextFormat(Qt::PlainText); values->setWordWrap(true); layout->addWidget(values);
    auto* peak = new QProgressBar; peak->setRange(0,600); peak->setValue(0); peak->setFormat(QObject::tr("Loudest moment: not measured")); layout->addWidget(peak);
    auto* notes = new QPlainTextEdit; notes->setReadOnly(true); notes->setObjectName("audioFinishingWarnings"); layout->addWidget(notes,1);
    auto* status = new QLabel(QObject::tr("Press Measure Mix. The targets are starting points: check what the site or broadcaster asks for.")); status->setWordWrap(true); layout->addWidget(status);
    auto* row = new QHBoxLayout;
    auto* scan = new QPushButton(QObject::tr("Measure Mix")); scan->setObjectName("audioFinishingAnalyze");
    auto* apply = new QPushButton(QObject::tr("Set to Target")); apply->setObjectName("audioFinishingApply"); apply->setEnabled(false);
    apply->setToolTip(QObject::tr("Adds a volume change to Master FX (Undo takes it away) to reach the loudness target without going over "
                                  "the peak ceiling. If Master FX has a Limiter, it goes in front of it, so the limiter holds the peaks "
                                  "and the target can be reached. Measure again afterwards."));
    auto* save = new QPushButton(QObject::tr("Save Report...")); save->setEnabled(false);
    auto* close = new QPushButton(QObject::tr("Close"));
    for (auto* b : {scan,apply,save,close}) row->addWidget(b); layout->addLayout(row);
    std::shared_ptr<const ProjectSnapshot> measured;
    finishing::Report report;
    auto target = [&] { return finishing::Target{preset->currentText(),lufs->value(),ceiling->value()}; };
    auto refresh = [&] {
        bool valid = measured && measured == project->snapshot() && report.error.isEmpty() && !report.cancelled;
        double gain = finishing::safeGain(report,target(),finishing::masterLimiter(project->timeline()) >= 0);
        apply->setEnabled(valid && std::isfinite(gain)); save->setEnabled(bool(measured));
        if (!measured) return;
        QStringList warnings = finishing::warnings(report,target());
        if (!valid) warnings.prepend(QObject::tr("The project changed since it was measured: press Measure Mix again before setting the level."));
        notes->setPlainText(warnings.isEmpty() ? QObject::tr("Nothing to fix for this target.") : warnings.join("\n\n"));
        values->setText(QObject::tr("Overall loudness: %1 LUFS\nLoudest moment: %3 dBTP (true peak; the samples alone peak at %4 dBFS)\n"
                                       "Loud against quiet parts: %2 LU apart\nLoudest 3 seconds: %6 LUFS  ·  loudest instant: %5 LUFS\n"
                                       "Stereo: %7 (1: the same in both speakers; below 0: they cancel out in mono)\nLength: %8 s")
                       .arg(report.integrated,0,'f',1).arg(report.range,0,'f',1).arg(report.truePeak,0,'f',2).arg(report.samplePeak,0,'f',2)
                       .arg(report.momentaryMax,0,'f',1).arg(report.shortTermMax,0,'f',1).arg(report.correlation,0,'f',2).arg(report.seconds,0,'f',1));
        peak->setValue(int(std::clamp(report.truePeak+60.,0.,60.)*10)); peak->setFormat(QObject::tr("Loudest moment: %1 dBTP (ceiling %2)").arg(report.truePeak,0,'f',2).arg(ceiling->value(),0,'f',1));
        peak->setStyleSheet(report.truePeak > ceiling->value() ? "QProgressBar::chunk { background: #c94654; }" : "");
        status->setText(std::isfinite(gain) ? QObject::tr("Change needed: %1 dB. Measure again after any change; rendering can add small peaks, so check the rendered file too.").arg(gain,0,'f',2) : QObject::tr("No safe volume change is possible with these measurements."));
    };
    QObject::connect(project,&Project::changed,&dialog,refresh);
    QObject::connect(project,&Project::mediaChanged,&dialog,refresh);
    QObject::connect(preset,qOverload<int>(&QComboBox::activated),&dialog,[&](int index) {
        auto targets = finishing::targets(); if (index < int(targets.size())) { lufs->setValue(targets[index].lufs); ceiling->setValue(targets[index].truePeak); } refresh();
    });
    for (auto* spin : {lufs,ceiling}) QObject::connect(spin,qOverload<double>(&QDoubleSpinBox::valueChanged),&dialog,[&] { refresh(); });
    QObject::connect(scan,&QPushButton::clicked,&dialog,[&] {
        scan->setEnabled(false); apply->setEnabled(false);
        measured = project->snapshot(); report = analyzeAudioMix(&dialog,*measured);
        scan->setEnabled(true); refresh();
    });
    QObject::connect(apply,&QPushButton::clicked,&dialog,[&] {
        if (!measured || measured != project->snapshot()) { refresh(); return; }
        auto tl = project->timeline(); QString error;
        if (!finishing::applyGain(tl,report,target(),&error)) { QMessageBox::warning(&dialog,QObject::tr("Audio Finishing"),error); return; }
        project->applyEdit(tl,QObject::tr("Set Mix Loudness")); refresh();
    });
    QObject::connect(save,&QPushButton::clicked,&dialog,[&] {
        auto path = QFileDialog::getSaveFileName(&dialog,QObject::tr("Save Loudness Report"),{},QObject::tr("JSON report (*.json)")); if(path.isEmpty())return;
        auto json = report.json(target()); json["stale"] = measured != project->snapshot();
        QSaveFile file(path); auto bytes = QJsonDocument(json).toJson();
        if(!file.open(QIODevice::WriteOnly)||file.write(bytes)!=bytes.size()||!file.commit()) QMessageBox::warning(&dialog,QObject::tr("Audio Finishing"),QObject::tr("Could not save the report."));
    });
    QObject::connect(close,&QPushButton::clicked,&dialog,&QDialog::accept);
    dialog.exec();
}
