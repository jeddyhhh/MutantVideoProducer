#include "ui/LiveGraphicsDialog.h"

#include "core/Graphics.h"

#include <QCheckBox>
#include <QColorDialog>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFontComboBox>
#include <QFormLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPainter>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QVBoxLayout>

#include <functional>
#include <memory>

namespace {

constexpr QSize kPreview(384, 216);

// The preview: the graphics over a dark checkerboard (so see-through parts show), two seconds in.
QPixmap preview(const GeneratorSpec& spec)
{
    QImage out(kPreview, QImage::Format_ARGB32_Premultiplied);
    QPainter p(&out);
    for (int y = 0; y < kPreview.height(); y += 12)
        for (int x = 0; x < kPreview.width(); x += 12)
            p.fillRect(x, y, 12, 12, ((x + y) / 12) % 2 ? QColor(40, 40, 46) : QColor(28, 28, 32));
    if (!spec.isEmpty())
        p.drawImage(0, 0, renderGenerator(spec, kPreview, double(kPreview.height()) / 1080.0, 2 * kUsPerSecond, 3600 * kUsPerSecond, FrameRate{30, 1}));
    return QPixmap::fromImage(out);
}

} // namespace

bool editLiveGraphics(QWidget* parent, QString* name, GeneratorSpec* spec, const QStringList& taken)
{
    QDialog dlg(parent);
    dlg.setObjectName(QStringLiteral("liveGraphics"));
    dlg.setWindowTitle(spec->isEmpty() ? QObject::tr("New Text or Graphics") : QObject::tr("Edit Graphics"));
    auto* layout = new QVBoxLayout(&dlg);
    auto* top = new QFormLayout;
    layout->addLayout(top);
    auto* nameEdit = new QLineEdit(*name);
    nameEdit->setPlaceholderText(QObject::tr("e.g. Lower third"));
    top->addRow(QObject::tr("Name"), nameEdit);
    auto* kind = new QComboBox;
    kind->setObjectName(QStringLiteral("liveGraphicsKind"));
    kind->setMaxVisibleItems(24);
    const std::vector<GeneratorPreset>& presets = generatorPresets();
    for (size_t i = 0; i < presets.size(); ++i)
        kind->addItem(QStringLiteral("%1: %2").arg(presets[i].category, presets[i].name), int(i));
    top->addRow(QObject::tr("Kind"), kind);
    auto* picture = new QLabel;
    picture->setFixedSize(kPreview);
    layout->addWidget(picture, 0, Qt::AlignHCenter);
    auto* settingsHost = new QWidget;
    layout->addWidget(settingsHost);
    auto* note = new QLabel;
    note->setWordWrap(true);
    layout->addWidget(note);
    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    layout->addWidget(buttons);

    GeneratorSpec now = *spec;
    const bool autoName = name->isEmpty(); // (a new one is named after its kind until a name is typed)
    auto showPreview = [&] { picture->setPixmap(preview(now)); };
    // The settings of the generator chosen: built again when the kind changes.
    std::function<void()> buildSettings = [&] {
        delete settingsHost->layout();
        for (QWidget* w : settingsHost->findChildren<QWidget*>(Qt::FindDirectChildrenOnly))
            delete w;
        auto* form = new QFormLayout(settingsHost);
        form->setContentsMargins(0, 0, 0, 0);
        const GeneratorDef* def = findGenerator(now.type);
        note->setText(def && graphics::isScene(now.type)
                          ? QObject::tr("Its words and layout are the preset's own (the Compose Graphics editor works on timeline events)")
                          : QString());
        note->setVisible(!note->text().isEmpty());
        if (!def)
            return;
        for (const ParamDef& pd : def->params) {
            if (pd.hidden)
                continue;
            ParamValue& v = now.params[pd.id];
            const QString id = pd.id;
            QWidget* field = nullptr;
            switch (pd.type) {
            case ParamType::Text:
                if (pd.multiline) {
                    auto* edit = new QPlainTextEdit(v.text);
                    edit->setFixedHeight(72);
                    QObject::connect(edit, &QPlainTextEdit::textChanged, &dlg, [&, edit, id] {
                        now.params[id].text = edit->toPlainText();
                        showPreview();
                    });
                    field = edit;
                } else {
                    auto* edit = new QLineEdit(v.text);
                    QObject::connect(edit, &QLineEdit::textChanged, &dlg, [&, id](const QString& t) {
                        now.params[id].text = t;
                        showPreview();
                    });
                    field = edit;
                }
                break;
            case ParamType::Font: {
                auto* box = new QFontComboBox;
                if (!v.text.isEmpty())
                    box->setCurrentFont(QFont(v.text));
                QObject::connect(box, &QFontComboBox::currentFontChanged, &dlg, [&, id](const QFont& f) {
                    now.params[id].text = f.family();
                    showPreview();
                });
                field = box;
                break;
            }
            case ParamType::Color: {
                auto* button = new QPushButton;
                auto paint = [button](unsigned rgb) {
                    button->setText(QColor::fromRgb(rgb).name());
                    button->setStyleSheet(QStringLiteral("QPushButton { background: %1; color: %2; }")
                                              .arg(QColor::fromRgb(rgb).name(), QColor::fromRgb(rgb).lightnessF() > 0.55 ? QStringLiteral("#000") : QStringLiteral("#fff")));
                };
                paint(unsigned(v.value));
                QObject::connect(button, &QPushButton::clicked, &dlg, [&, button, id, paint] {
                    const QColor c = QColorDialog::getColor(QColor::fromRgb(unsigned(now.params[id].value)), &dlg, QObject::tr("Choose Colour"));
                    if (!c.isValid())
                        return;
                    now.params[id].keys.clear();
                    now.params[id].value = double(c.rgb() & 0xffffff);
                    paint(c.rgb() & 0xffffff);
                    showPreview();
                });
                field = button;
                break;
            }
            case ParamType::Choice: {
                auto* box = new QComboBox;
                box->addItems(pd.choices);
                box->setCurrentIndex(std::clamp(int(v.value), 0, std::max(0, int(pd.choices.size()) - 1)));
                QObject::connect(box, qOverload<int>(&QComboBox::currentIndexChanged), &dlg, [&, id](int i) {
                    now.params[id].value = i;
                    showPreview();
                });
                field = box;
                break;
            }
            case ParamType::Bool: {
                auto* box = new QCheckBox;
                box->setChecked(v.value >= 0.5);
                QObject::connect(box, &QCheckBox::toggled, &dlg, [&, id](bool on) {
                    now.params[id].value = on ? 1 : 0;
                    showPreview();
                });
                field = box;
                break;
            }
            case ParamType::Number: {
                auto* spin = new QDoubleSpinBox;
                spin->setRange(pd.min, pd.max);
                spin->setDecimals(pd.decimals);
                spin->setSuffix(pd.suffix);
                spin->setValue(v.keys.empty() ? v.value : v.at(0, pd.type));
                QObject::connect(spin, qOverload<double>(&QDoubleSpinBox::valueChanged), &dlg, [&, id](double x) {
                    now.params[id].keys.clear();
                    now.params[id].value = x;
                    showPreview();
                });
                field = spin;
                break;
            }
            }
            if (field) {
                field->setToolTip(pd.tooltip);
                form->addRow(pd.name, field);
            }
        }
    };
    QObject::connect(kind, qOverload<int>(&QComboBox::currentIndexChanged), &dlg, [&](int i) {
        const GeneratorPreset& preset = presets[size_t(kind->itemData(i).toInt())];
        now = makeGenerator(preset);
        if (autoName && !nameEdit->isModified())
            nameEdit->setText(preset.name);
        buildSettings();
        showPreview();
    });
    if (now.isEmpty()) {
        // A new one: a plain text to start from (the first preset otherwise).
        int start = 0;
        for (size_t i = 0; i < presets.size(); ++i)
            if (presets[i].generator == QLatin1String("text")) {
                start = int(i);
                break;
            }
        kind->setCurrentIndex(start);
        if (start == 0)
            emit kind->currentIndexChanged(0);
    } else {
        // Shown as the preset of its generator (the settings stay as they are).
        QSignalBlocker block(kind);
        for (size_t i = 0; i < presets.size(); ++i)
            if (presets[i].generator == now.type) {
                kind->setCurrentIndex(int(i));
                break;
            }
        buildSettings();
        showPreview();
    }
    QObject::connect(buttons, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
    QObject::connect(buttons, &QDialogButtonBox::accepted, &dlg, [&] {
        const QString n = nameEdit->text().simplified();
        if (n.isEmpty() || taken.contains(n, Qt::CaseInsensitive)) {
            QMessageBox::warning(&dlg, dlg.windowTitle(),
                                 n.isEmpty() ? QObject::tr("Give it a name.") : QObject::tr("\"%1\" is already a source's name.").arg(n));
            return;
        }
        dlg.accept();
    });
    if (dlg.exec() != QDialog::Accepted)
        return false;
    *name = nameEdit->text().simplified();
    *spec = now;
    return true;
}
