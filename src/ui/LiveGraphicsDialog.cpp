#include "ui/LiveGraphicsDialog.h"

#include "core/Graphics.h"
#include "ui/GraphicsEditor.h"

#include <QCheckBox>
#include <QColorDialog>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFontComboBox>
#include <QFormLayout>
#include <QJsonArray>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPainter>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QTimer>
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

// A scene's quick fields: each text layer's words and each layer's plain fill colour (groups' children too), and the
// scene's variables; where each is in the scene's JSON.
struct SceneField {
    QString label;
    QStringList path; // keys, and array indexes as numbers
    bool colour = false;
    QString value;
};

void sceneFields(const QJsonArray& layers, const QStringList& at, std::vector<SceneField>& out)
{
    for (int i = 0; i < layers.size(); ++i) {
        const QJsonObject l = layers[i].toObject();
        const QStringList here = at + QStringList{QString::number(i)};
        const QString id = l[QStringLiteral("id")].toString(), type = l[QStringLiteral("type")].toString();
        // (words that come from a variable or {"subtitle": ...} are set elsewhere)
        if (type == QLatin1String("text") && l[QStringLiteral("text")].isString() && !l[QStringLiteral("text")].toString().contains(QLatin1String("{{")))
            out.push_back({QObject::tr("Text (%1)").arg(id), here + QStringList{QStringLiteral("text")}, false, l[QStringLiteral("text")].toString()});
        if (l[QStringLiteral("fill")].isString() && QColor(l[QStringLiteral("fill")].toString()).isValid()
            && QColor(l[QStringLiteral("fill")].toString()).alpha() > 0)
            out.push_back({QObject::tr("Colour (%1)").arg(id), here + QStringList{QStringLiteral("fill")}, true, l[QStringLiteral("fill")].toString()});
        if (l[QStringLiteral("children")].isArray())
            sceneFields(l[QStringLiteral("children")].toArray(), here + QStringList{QStringLiteral("children")}, out);
    }
}

std::vector<SceneField> sceneFields(const QJsonObject& scene)
{
    std::vector<SceneField> out;
    const QJsonObject variables = scene[QStringLiteral("variables")].toObject();
    for (auto it = variables.begin(); it != variables.end(); ++it)
        if (it->isString())
            out.push_back({it.key(), {QStringLiteral("variables"), it.key()},
                           it->toString().startsWith(QLatin1Char('#')) && QColor(it->toString()).isValid(), it->toString()});
    sceneFields(scene[QStringLiteral("layers")].toArray(), {QStringLiteral("layers")}, out);
    return out;
}

// `root` with the value at `path` replaced.
QJsonValue setAt(const QJsonValue& root, const QStringList& path, int i, const QJsonValue& value)
{
    if (i == path.size())
        return value;
    if (root.isArray()) {
        QJsonArray a = root.toArray();
        const int k = path[i].toInt();
        if (k >= 0 && k < a.size())
            a[k] = setAt(a[k], path, i + 1, value);
        return a;
    }
    QJsonObject o = root.toObject();
    o[path[i]] = setAt(o[path[i]], path, i + 1, value);
    return o;
}

} // namespace

bool editLiveGraphics(QWidget* parent, QString* name, GeneratorSpec* spec, const QStringList& taken, Project* project)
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
        note->clear();
        note->setVisible(false);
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
        if (!graphics::isScene(now.type))
            return;
        // Graphics and animations: their words, colours and variables, and the composer for the rest.
        const bool animation = now.type == QLatin1String("animation") || graphics::sceneType(now.data) == QLatin1String("animation");
        auto* compose = new QPushButton(animation ? QObject::tr("Compose Animation...") : QObject::tr("Compose Graphics..."));
        compose->setObjectName(QStringLiteral("liveGraphicsCompose"));
        compose->setToolTip(QObject::tr("Open it in the graphics composer: layers, layout, keyframes and moves"));
        form->addRow(compose);
        QObject::connect(compose, &QPushButton::clicked, &dlg, [&, animation] {
            QJsonObject data = now.data;
            if (!composeGraphicsData(&dlg, project, &data, animation))
                return;
            now.data = data;
            now.type = graphics::sceneType(data);
            QTimer::singleShot(0, &dlg, [&] { // (not from inside the button it deletes)
                buildSettings();
                showPreview();
            });
        });
        const std::vector<SceneField> fields = sceneFields(now.data);
        constexpr int kMostFields = 24;
        for (size_t i = 0; i < fields.size() && i < size_t(kMostFields); ++i) {
            const SceneField f = fields[i];
            auto put = [&, path = f.path](const QJsonValue& v) {
                now.data = setAt(now.data, path, 0, v).toObject();
                showPreview();
            };
            if (f.colour) {
                auto* button = new QPushButton;
                button->setObjectName(QStringLiteral("sceneColour"));
                auto paint = [button](const QColor& c) {
                    button->setText(c.name());
                    button->setStyleSheet(QStringLiteral("QPushButton { background: %1; color: %2; }")
                                              .arg(c.name(), c.lightnessF() > 0.55 ? QStringLiteral("#000") : QStringLiteral("#fff")));
                };
                paint(QColor(f.value));
                QObject::connect(button, &QPushButton::clicked, &dlg, [&dlg, button, paint, put, start = QColor(f.value)]() mutable {
                    const QColor c = QColorDialog::getColor(start, &dlg, QObject::tr("Choose Colour"), QColorDialog::ShowAlphaChannel);
                    if (!c.isValid())
                        return;
                    start = c;
                    paint(c);
                    put(c.alpha() < 255 ? c.name(QColor::HexArgb) : c.name());
                });
                form->addRow(f.label, button);
            } else {
                auto* edit = new QLineEdit(f.value);
                edit->setObjectName(QStringLiteral("sceneText"));
                QObject::connect(edit, &QLineEdit::textChanged, &dlg, [put](const QString& t) { put(t); });
                form->addRow(f.label, edit);
            }
        }
        if (fields.size() > size_t(kMostFields))
            form->addRow(new QLabel(QObject::tr("(%1 more in the composer)").arg(fields.size() - kMostFields)));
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
