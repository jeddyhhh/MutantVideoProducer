#include "ui/Scene3DEditor.h"

#include "core/MotionGraphics.h"
#include "core/Model3D.h"
#include "core/Retro3D.h"

#include <QCheckBox>
#include <QColorDialog>
#include <QComboBox>
#include <QCoreApplication>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QJsonDocument>
#include <QFile>
#include <QFileInfo>
#include <QFileDialog>
#include <QDir>
#include <QDirIterator>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QJsonArray>
#include <QKeyEvent>
#include <QLabel>
#include <QLineF>
#include <QLineEdit>
#include <QImageReader>
#include <QListView>
#include <QListWidget>
#include <QLocale>
#include <QPixmap>
#include <QMouseEvent>
#include <QPainter>
#include <QPushButton>
#include <QScrollArea>
#include <QShortcut>
#include <QSlider>
#include <QSpinBox>
#include <QTabWidget>
#include <QTimer>
#include <QVBoxLayout>
#include <QWheelEvent>
#include <QSignalBlocker>
#include <algorithm>
#include <array>
#include <cmath>
#include <functional>
#include <optional>
#include <tuple>
#include <vector>

namespace {
// Objects that draw nothing (empties, lights): shown and picked by a diamond.
bool handleOnly(const QJsonObject& o)
{
    const QString shape = o.value(QLatin1String("shape")).toString();
    return shape == QLatin1String("empty") || shape == QLatin1String("light");
}
} // namespace

namespace {

constexpr float kPi = 3.14159265358979f;

bool isKeyed(const QJsonValue& v) { return v.isObject() && v.toObject().contains(QLatin1String("keyframes")); }
// A setting that follows the music (an audio binding: its base, plus its amount on each beat or with the loudness).
bool isBound(const QJsonValue& v) { return v.isObject() && v.toObject().contains(QLatin1String("audio")); }

// `value` set at event time t: on a keyed setting, the key at that time (in a loop, the time within it) is changed or
// added; otherwise the setting is the value.
// The time of a key at event time t (in a loop, the time within it).
double keyTime(const QJsonObject& anim, double t)
{
    const double loop = anim.value(QLatin1String("loop")).toDouble();
    if (loop > 0 && t >= 0) {
        const double tt = std::fmod(t, loop * (anim.value(QLatin1String("ping_pong")).toBool() ? 2 : 1));
        t = tt > loop ? loop * 2 - tt : tt;
    }
    return std::round(t * 1000) / 1000;
}

// The curve keys set in the editor get (from the key to the next; "linear" leaves it off, the default).
// ponytail: one for the open editor (it's modal); a parameter if two ever edit at once.
QString keyCurve = QStringLiteral("linear");

QJsonValue withValue(const QJsonValue& old, double t, const QJsonValue& value)
{
    if (isBound(old) && value.isDouble()) { // (its resting value changes; it still follows the music)
        QJsonObject bound = old.toObject();
        bound[QLatin1String("base")] = value;
        return bound;
    }
    if (!isKeyed(old))
        return value;
    QJsonObject anim = old.toObject();
    t = keyTime(anim, t);
    QJsonArray keys = anim.value(QLatin1String("keyframes")).toArray();
    qsizetype at = keys.size();
    for (qsizetype i = 0; i < keys.size(); ++i) {
        QJsonArray k = keys[i].toArray();
        const double kt = k.at(0).toDouble();
        if (std::abs(kt - t) < 1e-3) {
            k[1] = value;
            while (k.size() > 2)
                k.removeLast();
            if (keyCurve != QLatin1String("linear"))
                k.append(keyCurve);
            keys[i] = k;
            anim[QLatin1String("keyframes")] = keys;
            return anim;
        }
        if (kt > t) {
            at = i;
            break;
        }
    }
    QJsonArray key{t, value};
    if (keyCurve != QLatin1String("linear"))
        key.append(keyCurve);
    keys.insert(at, key);
    anim[QLatin1String("keyframes")] = keys;
    return anim;
}

double tidy(double v) { return std::round(v * 1000) / 1000; }

// The picture, an outline round what's picked and the marks of the empties, scaled up in blocks; the mouse goes to
// the editor.
class View : public QWidget {
public:
    QImage picture, overlay;
    QImage reference; // (a picture or video frame to line the shot up with, faded over the view)
    double referenceOpacity = 0.5;
    std::vector<std::pair<QPointF, bool>> marks; // (empties, in the picture's pixels; picked)
    // The picked object's handles: arrows (move), rings (turn) and stretch handles with a square in the middle (size).
    enum Kind { ArrowHandle, RingHandle, SizeHandle, MiddleHandle };
    struct Handle {
        QPolygonF line; // (in the picture's pixels; a ring is closed)
        QColor color;
        Kind kind;
    };
    std::vector<Handle> handles;
    int hot = -1; // (the handle under the mouse)
    std::function<void(QMouseEvent*)> press, move, release;
    std::function<void(QWheelEvent*)> wheel;
    std::function<void(QKeyEvent*)> key;
    std::function<void()> resized;

    View()
    {
        setMinimumSize(560, 360);
        setFocusPolicy(Qt::StrongFocus);
        setMouseTracking(true); // (to light the arrow under the mouse)
        setObjectName(QStringLiteral("scene3dView"));
    }

protected:
    void paintEvent(QPaintEvent*) override
    {
        QPainter p(this);
        p.fillRect(rect(), QColor(40, 44, 52));
        if (picture.isNull())
            return;
        p.drawImage(rect(), picture);
        p.drawImage(rect(), overlay);
        if (!reference.isNull()) {
            p.setOpacity(referenceOpacity);
            p.drawImage(rect(), reference);
            p.setOpacity(1);
        }
        const double sx = double(width()) / picture.width(), sy = double(height()) / picture.height();
        p.setRenderHint(QPainter::Antialiasing);
        for (const auto& [at, picked] : marks) {
            const QPointF c(at.x() * sx, at.y() * sy);
            p.setPen(QPen(Qt::black, 3));
            p.setBrush(picked ? QColor(255, 214, 10) : QColor(83, 227, 208));
            p.drawPolygon(QPolygonF{c + QPointF(0, -7), c + QPointF(7, 0), c + QPointF(0, 7), c + QPointF(-7, 0)});
        }
        for (int i = 0; i < int(handles.size()); ++i) { // (an outline round each so they show on anything)
            const Handle& h = handles[i];
            QPolygonF line;
            for (const QPointF& q : h.line)
                line << QPointF(q.x() * sx, q.y() * sy);
            const QColor c = i == hot ? QColor(255, 214, 10) : h.color;
            if (h.kind == MiddleHandle) {
                p.setPen(QPen(Qt::black, 1.5));
                p.setBrush(c);
                p.drawRect(QRectF(line.value(0) - QPointF(6, 6), QSizeF(12, 12)));
                continue;
            }
            if (line.size() < 2 || QLineF(line.first(), line.last()).length() < 4 && h.kind != RingHandle)
                continue;
            for (int pass = 0; pass < 2; ++pass) {
                p.setPen(QPen(pass ? c : QColor(Qt::black), (pass ? 3 : 6) + (i == hot), Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
                p.setBrush(Qt::NoBrush);
                h.kind == RingHandle ? p.drawPolygon(line) : p.drawPolyline(line);
            }
            const QPointF a = line.first(), b = line.last();
            p.setPen(QPen(Qt::black, 1.5));
            p.setBrush(c);
            if (h.kind == ArrowHandle) {
                const QPointF u = (b - a) / QLineF(a, b).length(), n(-u.y(), u.x());
                p.drawPolygon(QPolygonF{b + u * 12, b - n * 7, b + n * 7});
            } else if (h.kind == SizeHandle)
                p.drawRect(QRectF(b - QPointF(5, 5), QSizeF(10, 10)));
        }
    }
    void mousePressEvent(QMouseEvent* e) override
    {
        setFocus();
        if (press)
            press(e);
    }
    void mouseMoveEvent(QMouseEvent* e) override
    {
        if (move)
            move(e);
    }
    void mouseReleaseEvent(QMouseEvent* e) override
    {
        if (release)
            release(e);
    }
    void wheelEvent(QWheelEvent* e) override
    {
        if (wheel)
            wheel(e);
    }
    void keyPressEvent(QKeyEvent* e) override
    {
        if (key)
            key(e);
        if (!e->isAccepted())
            QWidget::keyPressEvent(e);
    }
    void resizeEvent(QResizeEvent*) override
    {
        if (resized)
            resized();
    }
};

// Pictures for the galleries: an environment through its own camera, a model from the front and a little to one side.
QImage environmentPicture(const QString& file)
{
    QFile f(file);
    QJsonObject layer = f.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(f.readAll()).object().value(QLatin1String("layer")).toObject()
                                                    : QJsonObject{};
    if (layer.isEmpty())
        return {};
    layer[QLatin1String("type")] = QStringLiteral("scene3d");
    layer[QLatin1String("time")] = 0;
    return retro3d::render(layer, {192, 108}, [](const QJsonObject& o) { return motion::texture3d(o, 0); });
}
QImage modelPicture(const QString& model)
{
    const QJsonObject layer{
        {QStringLiteral("type"), QStringLiteral("scene3d")},
        {QStringLiteral("style"), QStringLiteral("ps1")},
        {QStringLiteral("background"), QStringLiteral("#3a4150")},
        {QStringLiteral("time"), 0},
        {QStringLiteral("camera"), QJsonObject{{QStringLiteral("x"), 1.1}, {QStringLiteral("y"), 0.55}, {QStringLiteral("z"), 1.5},
                                               {QStringLiteral("look_y"), -0.02}, {QStringLiteral("fov"), 40}}},
        {QStringLiteral("light"), QJsonObject{{QStringLiteral("x"), -0.5}, {QStringLiteral("y"), -0.8}, {QStringLiteral("z"), -0.4},
                                              {QStringLiteral("ambient"), 0.55}}},
        {QStringLiteral("objects"), QJsonArray{QJsonObject{{QStringLiteral("id"), QStringLiteral("m")}, {QStringLiteral("shape"), QStringLiteral("model")},
                                                           {QStringLiteral("model"), model}}}}};
    return retro3d::render(layer, {192, 108}, [](const QJsonObject& o) { return motion::texture3d(o, 0); });
}

// A grid of pictures to pick one from (the environments, the models). Each is drawn after the grid opens, those in
// view first, and kept for the next time; a folder list and a search narrow it. `other` adds a button for a file of
// your own (chosen is then "?").
class Gallery : public QDialog {
public:
    struct Item {
        QString name, path, folder;
    };
    QString chosen;

    Gallery(QWidget* parent, const QString& title, std::vector<Item> all, std::function<QImage(const QString&)> paint,
            const QString& other = {})
        : QDialog(parent), items(std::move(all)), picture(std::move(paint))
    {
        setWindowTitle(title);
        setObjectName(QStringLiteral("scene3dGallery"));
        resize(1000, 700);
        auto* lay = new QVBoxLayout(this);
        auto* top = new QHBoxLayout;
        folders = new QComboBox;
        folders->setObjectName(QStringLiteral("scene3dGalleryFolder"));
        folders->addItem(tr("All"), QString());
        QStringList names;
        for (const Item& i : items)
            if (!i.folder.isEmpty() && !names.contains(i.folder))
                names << i.folder;
        for (const QString& f : names)
            folders->addItem(f, f);
        folders->setVisible(names.size() > 1);
        auto* find = new QLineEdit;
        find->setPlaceholderText(tr("Find"));
        find->setClearButtonEnabled(true);
        top->addWidget(folders);
        top->addWidget(find, 1);
        lay->addLayout(top);
        grid = new QListWidget;
        grid->setObjectName(QStringLiteral("scene3dGalleryGrid"));
        grid->setViewMode(QListView::IconMode);
        grid->setIconSize(thumb);
        grid->setStyleSheet(QStringLiteral("QListWidget { icon-size: 192px 108px; }")); // (over the theme's small icons)
        grid->setGridSize(thumb + QSize(24, 40));
        grid->setResizeMode(QListView::Adjust);
        grid->setMovement(QListView::Static);
        grid->setUniformItemSizes(true);
        grid->setWordWrap(true);
        QImage blank(thumb, QImage::Format_RGB32); // (each the size of its picture from the start: the grid lays out by it)
        blank.fill(QColor(58, 65, 80));
        for (const Item& i : items) {
            auto* row = new QListWidgetItem(i.name, grid);
            row->setData(Qt::UserRole, i.path);
            row->setToolTip(i.path);
            const auto it = cache().constFind(i.path);
            row->setIcon(QPixmap::fromImage(it != cache().constEnd() ? *it : blank));
            row->setData(Qt::UserRole + 1, it != cache().constEnd()); // (drawn)
        }
        lay->addWidget(grid, 1);
        auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
        if (!other.isEmpty())
            connect(buttons->addButton(other, QDialogButtonBox::ActionRole), &QPushButton::clicked, this, [this] {
                chosen = QStringLiteral("?");
                accept();
            });
        lay->addWidget(buttons);
        auto filter = [this, find] {
            const QString folder = folders->currentData().toString(), text = find->text().trimmed();
            for (int k = 0; k < grid->count(); ++k)
                grid->item(k)->setHidden((!folder.isEmpty() && items[size_t(k)].folder != folder) ||
                                         (!text.isEmpty() && !items[size_t(k)].name.contains(text, Qt::CaseInsensitive)));
        };
        connect(folders, &QComboBox::currentIndexChanged, this, filter);
        connect(find, &QLineEdit::textChanged, this, filter);
        connect(grid, &QListWidget::itemDoubleClicked, this, [this] { pick(); });
        connect(buttons, &QDialogButtonBox::accepted, this, [this] { pick(); });
        connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
        connect(&painter, &QTimer::timeout, this, [this] { paintNext(); });
        painter.start(0);
    }

private:
    const QSize thumb{192, 108};
    static QHash<QString, QImage>& cache()
    {
        static QHash<QString, QImage> pictures; // ponytail: kept for the session; a disk cache if opening gets slow
        return pictures;
    }
    std::vector<Item> items;
    std::function<QImage(const QString&)> picture;
    QComboBox* folders = nullptr;
    QListWidget* grid = nullptr;
    QTimer painter;

    void pick()
    {
        if (QListWidgetItem* i = grid->currentItem()) {
            chosen = i->data(Qt::UserRole).toString();
            accept();
        }
    }
    void paintNext()
    {
        int k = -1;
        for (int j = 0; j < grid->count() && k < 0; ++j) // (one in view first)
            if (QListWidgetItem* it = grid->item(j); !it->data(Qt::UserRole + 1).toBool() && !it->isHidden() &&
                                                     grid->visualItemRect(it).intersects(grid->viewport()->rect()))
                k = j;
        for (int j = 0; j < grid->count() && k < 0; ++j)
            if (!grid->item(j)->data(Qt::UserRole + 1).toBool())
                k = j;
        if (k < 0) {
            painter.stop();
            return;
        }
        const QString path = items[size_t(k)].path;
        QImage image = picture(path);
        if (image.isNull()) {
            image = QImage(thumb, QImage::Format_RGB32);
            image.fill(QColor(58, 65, 80));
        }
        cache().insert(path, image);
        grid->item(k)->setIcon(QPixmap::fromImage(image));
        grid->item(k)->setData(Qt::UserRole + 1, true);
    }
};

// A camera lens as on a 35 mm camera (24 mm high) and the scene camera's field of view (up and down, degrees).
double lensToFov(double mm) { return 2 * std::atan(12.0 / std::max(1.0, mm)) * 180 / kPi; }
double fovToLens(double fov) { return 12.0 / std::tan(std::clamp(fov, 1.0, 179.0) * kPi / 360); }

class Editor : public QDialog {
public:
    QJsonObject layer, scene;
    double duration = 10, time = 0;
    std::vector<QJsonObject> undo;
    int selected = -1;
    // The editor's own view: round a point, from a direction, at a distance.
    QVector3D target{0, 0.5f, 0};
    float yaw = 35, pitch = 24, dist = 9;
    retro3d::Seen seen;
    QSize size3d;

    View* view = nullptr;
    QListWidget* list = nullptr;
    QLabel* status = nullptr;
    QSlider* slider = nullptr;
    QLabel* timeLabel = nullptr;
    QTimer* player = nullptr;
    QCheckBox* sceneCamera = nullptr;
    QComboBox* style = nullptr;
    QSpinBox* resolution = nullptr;
    QWidget* props = nullptr;
    QLineEdit* idEdit = nullptr;
    QComboBox* shapeBox = nullptr;
    QComboBox* parentBox = nullptr;
    QComboBox* boneBox = nullptr;
    QComboBox* posePart = nullptr;        // (a model's part to turn: its pose)
    QDoubleSpinBox* poseTurn[3] = {};     // (that part's turn about x, y, z)
    QComboBox* curveBox = nullptr;
    QDoubleSpinBox* cameraRoll = nullptr;
    QComboBox* focusOn = nullptr;
    QDoubleSpinBox* focusDistance = nullptr;
    QDoubleSpinBox* focusRange = nullptr;
    QDoubleSpinBox* focusBlur = nullptr;
    QPushButton* colorButton = nullptr;
    QLineEdit* textureEdit = nullptr;
    QLineEdit* modelEdit = nullptr;
    QComboBox* animationBox = nullptr;
    QSpinBox* segments = nullptr;
    struct Field {
        QString key;
        double fallback;
        QDoubleSpinBox* box;
        QLabel* label;
        QString name;
    };
    std::vector<Field> fields;
    std::vector<std::pair<QString, QCheckBox*>> flags;
    bool filling = false;

    enum Drag { None, Move, Lift, Turn, Orbit, Pan, Axis, Ring, Stretch, Grow } drag = None;
    enum Tool { MoveTool, TurnTool, SizeTool } tool = MoveTool;
    std::vector<QPushButton*> toolButtons;
    QCheckBox* snap = nullptr;
    QCheckBox* record = nullptr;
    QCheckBox* grid = nullptr;
    QPushButton* backgroundButton = nullptr;
    QPushButton* fogButton = nullptr;
    QDoubleSpinBox* fogNear = nullptr;
    QDoubleSpinBox* fogFar = nullptr;
    QDoubleSpinBox* ambient = nullptr;
    // Lamps, shadows, mirrors; the sky, weather, biome and ground.
    QFormLayout* form = nullptr;
    QComboBox* shadowBox = nullptr;
    QComboBox* lightKind = nullptr;
    QComboBox* aimBox = nullptr;
    std::vector<QWidget*> lampRows; // (rows only a lamp has)
    QComboBox* biomeBox = nullptr;
    QCheckBox* skyOn = nullptr;
    QPushButton* skyTop = nullptr;
    QPushButton* skyHorizon = nullptr;
    QPushButton* sunButton = nullptr;
    QSpinBox* stars = nullptr;
    QComboBox* weatherBox = nullptr;
    QDoubleSpinBox* weatherAmount = nullptr;
    QDoubleSpinBox* weatherWind = nullptr;
    QCheckBox* groundOn = nullptr;
    QPushButton* ground1 = nullptr;
    QPushButton* ground2 = nullptr;
    QDoubleSpinBox* groundMirror = nullptr;
    QDoubleSpinBox* groundHeight = nullptr;
    QDoubleSpinBox* shadowOpacity = nullptr;
    QDoubleSpinBox* corruptModels = nullptr;
    QComboBox* environmentBox = nullptr;
    QSpinBox* lensBox = nullptr;
    QComboBox* shoulderBox = nullptr; // (whose shoulder an over-the-shoulder shot looks past)
    QLabel* limits = nullptr;
    QString referenceFile;
    bool referenceVideo = false;
    double referenceAt = -1;
    QVector3D axis; // (the arrow being dragged: x, y or z)
    // A ring or a size handle being dragged: the setting, its value at the start, and how the mouse maps onto it.
    QString dragKey;
    double startValue = 0, turnSign = 1, turned = 0, lastAngle = 0, handleLength = 1;
    QPointF centre, handleDir; // (on the view)
    QPoint last, pressed;
    QVector3D startWorld, hit0, planeNormal;
    QMatrix4x4 parentFrame;
    double startRy = 0;
    bool remembered = false;

    Editor(QWidget* parent, const QJsonObject& l, const QJsonObject& s, double d, double t)
        : QDialog(parent), layer(l), scene(s), duration(std::max(0.1, d)), time(std::clamp(t, 0.0, d))
    {
        setWindowTitle(tr("Edit 3D"));
        setObjectName(QStringLiteral("scene3dEditor"));
        resize(1440, 860);
        giveIds();

        auto* left = new QVBoxLayout;
        list = new QListWidget;
        list->setObjectName(QStringLiteral("scene3dObjects"));
        left->addWidget(new QLabel(tr("Objects")));
        left->addWidget(list, 1);
        auto* addRow = new QHBoxLayout;
        auto* addShape = new QComboBox;
        addShape->addItems(retro3d::shapes());
        auto* add = new QPushButton(tr("Add"));
        addRow->addWidget(addShape, 1);
        addRow->addWidget(add);
        left->addLayout(addRow);
        auto* editRow = new QHBoxLayout;
        auto* duplicate = new QPushButton(tr("Duplicate"));
        auto* remove = new QPushButton(tr("Delete"));
        editRow->addWidget(duplicate);
        editRow->addWidget(remove);
        left->addLayout(editRow);
        auto* undoButton = new QPushButton(tr("Undo"));
        left->addWidget(undoButton);

        auto* middle = new QVBoxLayout;
        auto* toolRow = new QHBoxLayout;
        for (const QString& name : {tr("Move (W)"), tr("Turn (E)"), tr("Size (R)")}) {
            auto* b = new QPushButton(name);
            b->setCheckable(true);
            b->setAutoExclusive(true);
            toolRow->addWidget(b);
            toolButtons.push_back(b);
        }
        toolButtons[0]->setChecked(true);
        toolButtons[0]->setObjectName(QStringLiteral("scene3dMoveTool"));
        toolButtons[1]->setObjectName(QStringLiteral("scene3dTurnTool"));
        toolButtons[2]->setObjectName(QStringLiteral("scene3dSizeTool"));
        snap = new QCheckBox(tr("Snap"));
        snap->setToolTip(tr("Moves in steps of 0.25, turns in 15° and sizes in 0.1"));
        record = new QCheckBox(tr("Record keyframes"));
        record->setObjectName(QStringLiteral("scene3dRecord"));
        record->setToolTip(tr("Changes to a setting without keys give it keys: what it was at 0 s and the change at this time"));
        grid = new QCheckBox(tr("Grid"));
        grid->setChecked(true);
        toolRow->addSpacing(10);
        toolRow->addWidget(snap);
        toolRow->addWidget(record);
        toolRow->addWidget(grid);
        auto* referenceButton = new QPushButton(tr("Reference..."));
        referenceButton->setObjectName(QStringLiteral("scene3dReference"));
        referenceButton->setToolTip(tr("A picture or video to line a shot up with, faded over the view (a video follows the time)"));
        auto* referenceFade = new QSlider(Qt::Horizontal);
        referenceFade->setObjectName(QStringLiteral("scene3dReferenceFade"));
        referenceFade->setRange(0, 100);
        referenceFade->setValue(50);
        referenceFade->setFixedWidth(70);
        referenceFade->setToolTip(tr("How much of the reference shows"));
        auto* referenceOff = new QPushButton(QStringLiteral("✕"));
        referenceOff->setFixedWidth(28);
        referenceOff->setToolTip(tr("Take the reference away"));
        toolRow->addSpacing(10);
        toolRow->addWidget(referenceButton);
        toolRow->addWidget(referenceFade);
        toolRow->addWidget(referenceOff);
        toolRow->addStretch(1);
        std::vector<QPushButton*> viewButtons;
        for (const QString& name : {tr("Front"), tr("Side"), tr("Top"), tr("All")}) {
            auto* b = new QPushButton(name);
            toolRow->addWidget(b);
            viewButtons.push_back(b);
        }
        viewButtons[3]->setToolTip(tr("Fit everything in the view (Home)"));
        middle->addLayout(toolRow);
        view = new View;
        middle->addWidget(view, 1);
        auto* timeRow = new QHBoxLayout;
        auto* play = new QPushButton(tr("Play"));
        play->setCheckable(true);
        slider = new QSlider(Qt::Horizontal);
        slider->setRange(0, int(std::round(duration * 30)));
        slider->setValue(int(std::round(time * 30)));
        timeLabel = new QLabel;
        timeLabel->setMinimumWidth(70);
        auto* previousKey = new QPushButton(QStringLiteral("◀◆"));
        previousKey->setToolTip(tr("Go to the picked object's key before this time"));
        auto* setKey = new QPushButton(tr("◆ Key"));
        setKey->setObjectName(QStringLiteral("scene3dKey"));
        setKey->setToolTip(tr("Key the picked object's place, turn and size at this time"));
        auto* dropKey = new QPushButton(tr("✕ Key"));
        dropKey->setObjectName(QStringLiteral("scene3dDropKey"));
        dropKey->setToolTip(tr("Remove the picked object's keys at this time"));
        auto* nextKey = new QPushButton(QStringLiteral("◆▶"));
        nextKey->setToolTip(tr("Go to the picked object's key after this time"));
        for (QPushButton* b : {previousKey, nextKey})
            b->setFixedWidth(40);
        timeRow->addWidget(play);
        timeRow->addWidget(slider, 1);
        timeRow->addWidget(timeLabel);
        curveBox = new QComboBox;
        curveBox->setObjectName(QStringLiteral("scene3dCurve"));
        for (const auto& [name, id] : {std::pair{tr("linear"), "linear"}, {tr("smooth"), "smooth"}, {tr("ease in and out"), "ease_in_out"},
                                       {tr("spline (no stops)"), "spline"}, {tr("hold"), "hold"}})
            curveBox->addItem(name, QLatin1String(id));
        curveBox->setCurrentIndex(std::max(0, curveBox->findData(keyCurve)));
        curveBox->setToolTip(tr("How keys set here ease to the next. Spline flows through keys (camera moves); smooth and ease slow "
                                "into each key"));
        timeRow->addWidget(curveBox);
        timeRow->addWidget(previousKey);
        timeRow->addWidget(setKey);
        timeRow->addWidget(dropKey);
        timeRow->addWidget(nextKey);
        middle->addLayout(timeRow);
        auto* help = new QLabel(tr("Click to pick (diamonds: empties and lights). W / E / R: move / turn / size. Drag: move; "
                                   "Shift+drag: up/down; Ctrl+drag: turn. Right-drag: look round; middle-drag: slide; wheel: zoom. F: "
                                   "focus. Home: see all. Del, Ctrl+D, Ctrl+Z."));
        help->setWordWrap(true);
        middle->addWidget(help);
        status = new QLabel;
        status->setWordWrap(true);
        middle->addWidget(status);
        limits = new QLabel;
        limits->setObjectName(QStringLiteral("scene3dLimits"));
        limits->setToolTip(tr("How much of the 3D limits this scene uses: objects, triangles and size"));
        middle->addWidget(limits);

        auto* right = new QVBoxLayout;
        props = new QWidget;
        form = new QFormLayout(props);
        idEdit = new QLineEdit;
        form->addRow(tr("Name (id)"), idEdit);
        shapeBox = new QComboBox;
        shapeBox->addItems(retro3d::shapes());
        form->addRow(tr("Shape"), shapeBox);
        auto* modelRow = new QHBoxLayout;
        modelEdit = new QLineEdit;
        modelEdit->setObjectName(QStringLiteral("scene3dModel"));
        modelEdit->setPlaceholderText(tr(".obj, .gltf or .glb"));
        auto* modelBrowse = new QPushButton(tr("Model..."));
        modelBrowse->setObjectName(QStringLiteral("scene3dModelBrowse"));
        modelRow->addWidget(modelEdit, 1);
        modelRow->addWidget(modelBrowse);
        form->addRow(tr("Model file"), modelRow);
        animationBox = new QComboBox;
        animationBox->setObjectName(QStringLiteral("scene3dAnimation"));
        animationBox->setToolTip(tr("The model's animation, played by the layer's time"));
        form->addRow(tr("Animation"), animationBox);
        auto* poseRow = new QWidget;
        auto* poseLine = new QHBoxLayout(poseRow);
        poseLine->setContentsMargins(0, 0, 0, 0);
        posePart = new QComboBox;
        posePart->setObjectName(QStringLiteral("scene3dPosePart"));
        posePart->setToolTip(tr("Pose: a part of the model to turn on top of its animation (an arm up, the head nodding); "
                                "what hangs on it goes along. Key the turns to animate it"));
        form->addRow(tr("Pose"), posePart);
        for (int a = 0; a < 3; ++a) { // (the turns on a row of their own: beside the part they made the column too wide)
            poseTurn[a] = new QDoubleSpinBox;
            poseTurn[a]->setObjectName(QStringLiteral("scene3dPose") + QChar("XYZ"[a]));
            poseTurn[a]->setRange(-360, 360);
            poseTurn[a]->setDecimals(1);
            poseTurn[a]->setPrefix(QChar("XYZ"[a]) + QStringLiteral(" "));
            poseTurn[a]->setSuffix(QStringLiteral("°"));
            poseTurn[a]->setKeyboardTracking(false);
            poseTurn[a]->setToolTip(tr("The part turned about its own %1 axis").arg(QChar("xyz"[a])));
            poseLine->addWidget(poseTurn[a]);
        }
        form->addRow(tr("Turn the part"), poseRow);
        parentBox = new QComboBox;
        form->addRow(tr("Parent"), parentBox);
        boneBox = new QComboBox;
        boneBox->setObjectName(QStringLiteral("scene3dBone"));
        boneBox->setToolTip(tr("On a model: the part it hangs on (a hat on the head). Place it against the model standing as "
                               "made; it then moves with that part in the animation"));
        form->addRow(tr("Bone"), boneBox);
        lightKind = new QComboBox;
        lightKind->setObjectName(QStringLiteral("scene3dLightKind"));
        lightKind->addItem(tr("point (all round)"), QStringLiteral("point"));
        lightKind->addItem(tr("spot (a cone)"), QStringLiteral("spot"));
        form->addRow(tr("Light"), lightKind);
        aimBox = new QComboBox;
        aimBox->setObjectName(QStringLiteral("scene3dLightAim"));
        aimBox->setToolTip(tr("A spot shines straight down (or as it's turned), or at this object"));
        form->addRow(tr("Spot aims at"), aimBox);
        lampRows = {lightKind, aimBox};
        auto field = [&](const QString& key, const QString& name, double lo, double hi, double step, int decimals, double fallback) {
            auto* box = new QDoubleSpinBox;
            box->setObjectName(QStringLiteral("scene3d_") + key);
            box->setRange(lo, hi);
            box->setSingleStep(step);
            box->setDecimals(decimals);
            box->setKeyboardTracking(false);
            auto* label = new QLabel(name);
            form->addRow(label, box);
            fields.push_back({key, fallback, box, label, name});
        };
        field(QStringLiteral("intensity"), tr("Light strength"), 0, 16, 0.1, 2, 1);
        lampRows.push_back(fields.back().box);
        field(QStringLiteral("range"), tr("Light reach"), 0.01, 1000, 0.5, 2, 6);
        fields.back().box->setToolTip(tr("It fades to nothing this far away"));
        lampRows.push_back(fields.back().box);
        field(QStringLiteral("angle"), tr("Spot angle"), 1, 89, 1, 1, 30);
        fields.back().box->setToolTip(tr("Degrees from the middle of its cone to the edge"));
        lampRows.push_back(fields.back().box);
        field(QStringLiteral("softness"), tr("Spot edge"), 0, 1, 0.05, 2, 0.3);
        fields.back().box->setToolTip(tr("0: a hard edge; 1: fading all the way from the middle"));
        lampRows.push_back(fields.back().box);
        for (auto [k, n] : {std::pair{"x", tr("X")}, {"y", tr("Y (up)")}, {"z", tr("Z")}})
            field(QLatin1String(k), n, -1000, 1000, 0.1, 2, 0);
        for (auto [k, n] : {std::pair{"rx", tr("Turn X")}, {"ry", tr("Turn Y")}, {"rz", tr("Turn Z")}})
            field(QLatin1String(k), n, -3600, 3600, 5, 1, 0);
        field(QStringLiteral("scale"), tr("Size"), 0, 100, 0.1, 2, 1);
        for (auto [k, n] : {std::pair{"sx", tr("Width")}, {"sy", tr("Height")}, {"sz", tr("Depth")}})
            field(QLatin1String(k), n, -100, 100, 0.1, 2, 1);
        for (auto [k, n] : {std::pair{"pivot_x", tr("Joint X")}, {"pivot_y", tr("Joint Y")}, {"pivot_z", tr("Joint Z")}})
            field(QLatin1String(k), n, -2, 2, 0.05, 2, 0);
        field(QStringLiteral("opacity"), tr("Opacity"), 0, 1, 0.05, 2, 1);
        field(QStringLiteral("tile"), tr("Texture repeats"), 0.01, 100, 1, 2, 1);
        shadowBox = new QComboBox;
        shadowBox->setObjectName(QStringLiteral("scene3dShadow"));
        shadowBox->addItems({tr("none"), tr("round, under it"), tr("its shape (cast along the light)")});
        form->addRow(tr("Shadow"), shadowBox);
        field(QStringLiteral("shadow_size"), tr("Shadow size"), 0, 100, 0.1, 2, 0);
        fields.back().box->setSpecialValueText(tr("its width"));
        field(QStringLiteral("mirror"), tr("Mirror"), 0, 1, 0.05, 2, 0);
        fields.back().box->setToolTip(tr("On a floor: what's above it is drawn upside down under it, the floor this see-through over "
                                         "it (water, ice). One mirror in a scene."));
        colorButton = new QPushButton;
        form->addRow(tr("Colour"), colorButton);
        auto* textureRow = new QHBoxLayout;
        textureEdit = new QLineEdit;
        textureEdit->setPlaceholderText(tr("none"));
        auto* browse = new QPushButton(tr("Picture..."));
        auto* checker = new QPushButton(tr("Checks"));
        textureRow->addWidget(textureEdit, 1);
        textureRow->addWidget(browse);
        textureRow->addWidget(checker);
        form->addRow(tr("Texture"), textureRow);
        segments = new QSpinBox;
        segments->setRange(0, retro3d::kMaxPlaneSegments);
        segments->setToolTip(tr("Round shapes up to %1, planes up to %2 (lamps light the corners: finer floors show them better)")
                                 .arg(retro3d::kMaxSegments).arg(retro3d::kMaxPlaneSegments));
        segments->setSpecialValueText(tr("usual"));
        form->addRow(tr("Segments"), segments);
        for (auto [k, n] : {std::pair{"visible", tr("Visible")}, {"chrome", tr("Chrome (reflects the sky, or its texture)")}, {"flat", tr("Flat shading")},
                            {"unlit", tr("Unlit (glows)")}, {"floor", tr("Floor (drawn first on a PS1)")},
                            {"double_sided", tr("Both sides")}, {"upright", tr("Upright (sprites)")},
                            {"mouth", tr("Drawn mouth (people: off for a lip-sync mouth)")}}) {
            auto* box = new QCheckBox(n);
            form->addRow(QString(), box);
            flags.push_back({QLatin1String(k), box});
        }
        auto* scroll = new QScrollArea;
        scroll->setWidget(props);
        scroll->setWidgetResizable(true);
        scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        auto* tabs = new QTabWidget;
        tabs->setObjectName(QStringLiteral("scene3dTabs"));
        tabs->addTab(scroll, tr("Object"));
        right->addWidget(tabs, 1);
        auto* sceneBox = new QGroupBox(tr("Scene"));
        auto* sceneForm = new QFormLayout(sceneBox);
        // Environments: ready-made sets (the worlds from the showcase videos, Kenney's CC0 models), still, to animate in.
        environmentBox = new QComboBox;
        environmentBox->setObjectName(QStringLiteral("scene3dEnvironment"));
        environmentBox->setToolTip(tr("Replace this scene with a ready-made environment (Undo brings it back)"));
        environmentBox->addItem(tr("Load an environment..."));
        for (const QFileInfo& f : QDir(QDir(QCoreApplication::applicationDirPath()).filePath(QStringLiteral("models/3d/environments")))
                                      .entryInfoList({QStringLiteral("*.json")}, QDir::Files, QDir::Name)) {
            QFile file(f.filePath());
            const QJsonObject preset = file.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(file.readAll()).object() : QJsonObject{};
            if (preset.value(QLatin1String("layer")).isObject())
                environmentBox->addItem(preset.value(QLatin1String("name")).toString(f.baseName()), f.filePath());
        }
        environmentBox->setEnabled(environmentBox->count() > 1);
        auto* environmentRow = new QHBoxLayout;
        auto* environmentPictures = new QPushButton(tr("Pictures..."));
        environmentPictures->setObjectName(QStringLiteral("scene3dEnvironmentPictures"));
        environmentPictures->setToolTip(tr("Pick an environment from pictures of them all"));
        environmentPictures->setEnabled(environmentBox->count() > 1);
        environmentRow->addWidget(environmentBox, 1);
        environmentRow->addWidget(environmentPictures);
        sceneForm->addRow(tr("Environment"), environmentRow);
        style = new QComboBox;
        style->addItems({QStringLiteral("ps1"), QStringLiteral("n64"), QStringLiteral("hd")});
        sceneForm->addRow(tr("Style"), style);
        resolution = new QSpinBox;
        resolution->setRange(96, retro3d::kMaxLines);
        resolution->setSingleStep(16);
        resolution->setKeyboardTracking(false);
        sceneForm->addRow(tr("Lines"), resolution);
        sceneCamera = new QCheckBox(tr("Look through the scene's camera"));
        sceneForm->addRow(sceneCamera);
        auto* useView = new QPushButton(tr("Use this view for the scene's camera"));
        sceneForm->addRow(useView);
        lensBox = new QSpinBox;
        lensBox->setObjectName(QStringLiteral("scene3dLens"));
        lensBox->setRange(8, 600);
        lensBox->setSuffix(tr(" mm"));
        lensBox->setKeyboardTracking(false);
        lensBox->setToolTip(tr("The camera lens: 18-24 mm wide, 35-50 normal, 85-135 for faces and over-the-shoulder shots"));
        sceneForm->addRow(tr("Lens"), lensBox);
        auto* frameRow = new QHBoxLayout;
        for (const auto& [name, id, tip] :
             {std::tuple{tr("Close"), "scene3dFrameClose", tr("Head and shoulders")}, {tr("Medium"), "scene3dFrameMedium", tr("From the waist up")},
              {tr("Wide"), "scene3dFrameWide", tr("All of it, with room round it")}}) {
            auto* b = new QPushButton(name);
            b->setObjectName(QLatin1String(id));
            b->setToolTip(tr("The scene's camera on the picked object from in front of it: %1, by the lens").arg(tip));
            frameRow->addWidget(b);
            const double shown = QLatin1String(id) == QLatin1String("scene3dFrameClose") ? 0.45 : QLatin1String(id) == QLatin1String("scene3dFrameMedium") ? 0.9 : 1.8;
            connect(b, &QPushButton::clicked, this, [this, shown] { frameShot(shown); });
        }
        sceneForm->addRow(tr("Frame the picked"), frameRow);
        auto* shoulderRow = new QHBoxLayout;
        shoulderBox = new QComboBox;
        shoulderBox->setObjectName(QStringLiteral("scene3dShoulder"));
        shoulderBox->setToolTip(tr("Whose shoulder the camera looks past, onto the picked object"));
        auto* shoulderLeft = new QPushButton(tr("Left"));
        auto* shoulderRight = new QPushButton(tr("Right"));
        shoulderLeft->setObjectName(QStringLiteral("scene3dShoulderLeft"));
        shoulderRight->setObjectName(QStringLiteral("scene3dShoulderRight"));
        shoulderLeft->setToolTip(tr("Their shoulder at the left edge of the picture"));
        shoulderRight->setToolTip(tr("Their shoulder at the right edge of the picture"));
        shoulderRow->addWidget(shoulderBox, 1);
        shoulderRow->addWidget(shoulderLeft);
        shoulderRow->addWidget(shoulderRight);
        sceneForm->addRow(tr("Over the shoulder of"), shoulderRow);
        connect(shoulderLeft, &QPushButton::clicked, this, [this] { overShoulder(-1); });
        connect(shoulderRight, &QPushButton::clicked, this, [this] { overShoulder(1); });
        connect(lensBox, &QSpinBox::valueChanged, this, [this](int mm) { sceneSet(QStringLiteral("camera"), QStringLiteral("fov"), tidy(lensToFov(mm))); });
        connect(environmentPictures, &QPushButton::clicked, this, [this] {
            std::vector<Gallery::Item> all;
            for (int i = 1; i < environmentBox->count(); ++i)
                all.push_back({environmentBox->itemText(i), environmentBox->itemData(i).toString(), {}});
            Gallery g(this, tr("Environments"), all, environmentPicture);
            if (g.exec() == QDialog::Accepted && !g.chosen.isEmpty())
                loadEnvironment(g.chosen, environmentBox->itemText(environmentBox->findData(g.chosen)));
        });
        connect(referenceButton, &QPushButton::clicked, this, [this] {
            const QString file = QFileDialog::getOpenFileName(this, tr("Reference picture or video"), QFileInfo(referenceFile).path(),
                                                              tr("Pictures and videos (*.png *.jpg *.jpeg *.bmp *.webp *.gif *.mp4 *.mov *.mkv "
                                                                 "*.webm *.avi *.m4v);;All files (*)"));
            if (!file.isEmpty())
                setReference(file);
        });
        connect(referenceFade, &QSlider::valueChanged, this, [this](int v) {
            view->referenceOpacity = v / 100.0;
            view->update();
        });
        connect(referenceOff, &QPushButton::clicked, this, [this] { setReference({}); });
        cameraRoll = new QDoubleSpinBox;
        cameraRoll->setObjectName(QStringLiteral("scene3dRoll"));
        cameraRoll->setRange(-180, 180);
        cameraRoll->setSingleStep(1);
        cameraRoll->setDecimals(1);
        cameraRoll->setSuffix(QStringLiteral("°"));
        cameraRoll->setKeyboardTracking(false);
        cameraRoll->setToolTip(tr("The scene's camera tipped sideways (a tilted shot)"));
        sceneForm->addRow(tr("Camera roll"), cameraRoll);
        focusOn = new QComboBox;
        focusOn->setObjectName(QStringLiteral("scene3dFocusOn"));
        focusOn->setToolTip(tr("Depth of field: sharp at a distance from the scene's camera, or on an object"));
        sceneForm->addRow(tr("Focus on"), focusOn);
        focusDistance = new QDoubleSpinBox;
        focusRange = new QDoubleSpinBox;
        focusBlur = new QDoubleSpinBox;
        focusDistance->setRange(0.05, 1000);
        focusRange->setRange(0, 1000);
        focusBlur->setRange(0, 8);
        for (QDoubleSpinBox* b : {focusDistance, focusRange, focusBlur}) {
            b->setSingleStep(0.5);
            b->setKeyboardTracking(false);
        }
        focusBlur->setObjectName(QStringLiteral("scene3dFocusBlur"));
        focusBlur->setSpecialValueText(tr("off"));
        focusBlur->setToolTip(tr("How blurred the furthest from the focus gets, in pixels of the lines"));
        focusRange->setToolTip(tr("How deep the sharp part is, round the focus"));
        sceneForm->addRow(tr("Focus distance"), focusDistance);
        sceneForm->addRow(tr("Sharp depth"), focusRange);
        sceneForm->addRow(tr("Blur"), focusBlur);
        backgroundButton = new QPushButton;
        sceneForm->addRow(tr("Background"), backgroundButton);
        biomeBox = new QComboBox;
        biomeBox->setObjectName(QStringLiteral("scene3dBiome"));
        biomeBox->addItem(tr("(none)"));
        biomeBox->addItems(retro3d::biomes());
        biomeBox->setToolTip(tr("Sets the sky, fog, light, an endless ground and the weather at once; what you set yourself wins"));
        sceneForm->addRow(tr("Biome"), biomeBox);
        skyOn = new QCheckBox(tr("Sky: overhead to the horizon"));
        skyOn->setObjectName(QStringLiteral("scene3dSky"));
        sceneForm->addRow(skyOn);
        auto* skyRow = new QHBoxLayout;
        skyTop = new QPushButton;
        skyHorizon = new QPushButton;
        skyTop->setToolTip(tr("Overhead"));
        skyHorizon->setToolTip(tr("At the horizon (give the fog this colour)"));
        skyRow->addWidget(skyTop);
        skyRow->addWidget(skyHorizon);
        sceneForm->addRow(tr("Sky colours"), skyRow);
        sunButton = new QPushButton;
        sunButton->setToolTip(tr("A sun or moon where the far light comes from; see-through: none"));
        sceneForm->addRow(tr("Sun or moon"), sunButton);
        stars = new QSpinBox;
        stars->setRange(0, 400);
        stars->setKeyboardTracking(false);
        sceneForm->addRow(tr("Stars"), stars);
        weatherBox = new QComboBox;
        weatherBox->setObjectName(QStringLiteral("scene3dWeather"));
        weatherBox->addItem(tr("(the biome's)"), QString());
        for (const QString& w : retro3d::weathers())
            weatherBox->addItem(w, w);
        sceneForm->addRow(tr("Weather"), weatherBox);
        weatherAmount = new QDoubleSpinBox;
        weatherAmount->setRange(0, 1);
        weatherAmount->setSingleStep(0.05);
        weatherAmount->setKeyboardTracking(false);
        weatherAmount->setToolTip(tr("1: %1 drops or flakes round the camera").arg(retro3d::kMaxWeather));
        sceneForm->addRow(tr("Weather amount"), weatherAmount);
        weatherWind = new QDoubleSpinBox;
        weatherWind->setRange(-50.5, 50);
        weatherWind->setSingleStep(0.5);
        weatherWind->setKeyboardTracking(false);
        weatherWind->setSpecialValueText(tr("usual"));
        weatherWind->setToolTip(tr("How fast it blows along x (units a second)"));
        sceneForm->addRow(tr("Wind"), weatherWind);
        groundOn = new QCheckBox(tr("Endless ground (follows the camera)"));
        groundOn->setObjectName(QStringLiteral("scene3dGround"));
        sceneForm->addRow(groundOn);
        auto* groundRow = new QHBoxLayout;
        ground1 = new QPushButton;
        ground2 = new QPushButton;
        groundRow->addWidget(ground1);
        groundRow->addWidget(ground2);
        sceneForm->addRow(tr("Ground checks"), groundRow);
        groundMirror = new QDoubleSpinBox;
        groundMirror->setRange(0, 1);
        groundMirror->setSingleStep(0.05);
        groundMirror->setKeyboardTracking(false);
        groundMirror->setToolTip(tr("How much the ground reflects (water)"));
        sceneForm->addRow(tr("Ground mirror"), groundMirror);
        groundHeight = new QDoubleSpinBox;
        groundHeight->setRange(-1000, 1000);
        groundHeight->setSingleStep(0.1);
        groundHeight->setKeyboardTracking(false);
        groundHeight->setToolTip(tr("Where the ground is and shadows lie"));
        sceneForm->addRow(tr("Ground height"), groundHeight);
        shadowOpacity = new QDoubleSpinBox;
        shadowOpacity->setRange(0, 1);
        shadowOpacity->setSingleStep(0.05);
        shadowOpacity->setKeyboardTracking(false);
        sceneForm->addRow(tr("Shadow darkness"), shadowOpacity);
        corruptModels = new QDoubleSpinBox;
        corruptModels->setObjectName(QStringLiteral("scene3dCorrupt"));
        corruptModels->setRange(0, 1);
        corruptModels->setSingleStep(0.05);
        corruptModels->setKeyboardTracking(false);
        corruptModels->setSpecialValueText(tr("off"));
        corruptModels->setToolTip(tr("Tears holes in the models (the same ones every frame) and pulls a few faces into spikes: "
                                     "the look of a badly shrunk model"));
        sceneForm->addRow(tr("Corrupted models"), corruptModels);
        ambient = new QDoubleSpinBox;
        ambient->setRange(0, 1);
        ambient->setSingleStep(0.05);
        ambient->setKeyboardTracking(false);
        ambient->setToolTip(tr("Light everywhere (0: shadows are black, 1: no shading)"));
        sceneForm->addRow(tr("Light all round"), ambient);
        fogButton = new QPushButton;
        sceneForm->addRow(tr("Fog colour"), fogButton);
        auto* fogRow = new QHBoxLayout;
        fogNear = new QDoubleSpinBox;
        fogFar = new QDoubleSpinBox;
        for (QDoubleSpinBox* b : {fogNear, fogFar}) {
            b->setRange(0, 1000);
            b->setKeyboardTracking(false);
            fogRow->addWidget(b);
        }
        fogFar->setSpecialValueText(tr("off"));
        sceneForm->addRow(tr("Fog from, to"), fogRow);
        auto* sceneScroll = new QScrollArea;
        sceneScroll->setWidget(sceneBox);
        sceneScroll->setWidgetResizable(true);
        sceneScroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        tabs->addTab(sceneScroll, tr("Scene"));

        auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
        buttons->button(QDialogButtonBox::Ok)->setText(tr("Apply"));
        right->addWidget(buttons);

        auto* columns = new QHBoxLayout;
        auto* leftBox = new QWidget;
        leftBox->setLayout(left);
        leftBox->setFixedWidth(230);
        auto* rightBox = new QWidget;
        rightBox->setLayout(right);
        rightBox->setFixedWidth(430);
        columns->addWidget(leftBox);
        columns->addLayout(middle, 1);
        columns->addWidget(rightBox);
        setLayout(columns);

        // ---- What does what ----
        connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
        connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
        connect(list, &QListWidget::currentRowChanged, this, [this](int row) {
            if (!filling)
                select(row);
        });
        connect(add, &QPushButton::clicked, this, [this, addShape] {
            if (addShape->currentText() != QLatin1String("model"))
                addObject(addShape->currentText());
            else if (const QString file = pickModel(); !file.isEmpty())
                addObject(QStringLiteral("model"), file);
        });
        connect(duplicate, &QPushButton::clicked, this, [this] { duplicateObject(); });
        connect(remove, &QPushButton::clicked, this, [this] { removeObject(); });
        connect(undoButton, &QPushButton::clicked, this, [this] { stepBack(); });
        auto* undoKey = new QShortcut(QKeySequence::Undo, this);
        connect(undoKey, &QShortcut::activated, this, [this] { stepBack(); });
        connect(slider, &QSlider::valueChanged, this, [this](int v) {
            time = v / 30.0;
            refresh();
        });
        player = new QTimer(this);
        player->setInterval(33);
        connect(player, &QTimer::timeout, this, [this] { slider->setValue(slider->value() >= slider->maximum() ? 0 : slider->value() + 1); });
        connect(play, &QPushButton::toggled, this, [this](bool on) { on ? player->start() : player->stop(); });
        for (const Field& f : fields)
            connect(f.box, &QDoubleSpinBox::valueChanged, this, [this, key = f.key](double v) {
                if (filling || selected < 0)
                    return;
                remember();
                if (key == QLatin1String("shadow_size") && v <= 0)
                    removeProp(selected, key);
                else
                    setProp(selected, key, tidy(v));
                refresh();
            });
        for (const auto& [key, box] : flags)
            connect(box, &QCheckBox::toggled, this, [this, key = key](bool on) {
                if (filling || selected < 0)
                    return;
                remember();
                setProp(selected, key, on);
                refresh();
            });
        connect(idEdit, &QLineEdit::editingFinished, this, [this] { rename(idEdit->text().trimmed()); });
        connect(shapeBox, &QComboBox::currentTextChanged, this, [this](const QString& shape) {
            if (filling || selected < 0)
                return;
            const QJsonObject before = layer;
            QString file;
            if (shape == QLatin1String("model") && object(selected).value(QLatin1String("model")).toString().isEmpty() &&
                (file = pickModel()).isEmpty()) {
                fillProps();
                return;
            }
            remember();
            setProp(selected, QStringLiteral("shape"), shape);
            if (!file.isEmpty())
                setProp(selected, QStringLiteral("model"), file);
            checked(before);
            refresh();
        });
        connect(modelEdit, &QLineEdit::editingFinished, this, [this] { setModel(modelEdit->text().trimmed()); });
        connect(modelBrowse, &QPushButton::clicked, this, [this] {
            if (const QString file = pickModel(); !file.isEmpty())
                setModel(file);
        });
        connect(animationBox, &QComboBox::currentIndexChanged, this, [this] {
            if (filling || selected < 0)
                return;
            remember();
            setProp(selected, QStringLiteral("animation"), animationBox->currentData().toInt());
            refresh();
        });
        connect(parentBox, &QComboBox::currentIndexChanged, this, [this] {
            if (!filling && selected >= 0)
                reparent(parentBox->currentData().toString());
        });
        connect(boneBox, &QComboBox::currentIndexChanged, this, [this] {
            if (filling || selected < 0)
                return;
            remember();
            if (const QString bone = boneBox->currentData().toString(); bone.isEmpty())
                removeProp(selected, QStringLiteral("bone"));
            else
                setProp(selected, QStringLiteral("bone"), bone);
            refresh();
        });
        connect(curveBox, &QComboBox::currentIndexChanged, this, [this] { keyCurve = curveBox->currentData().toString(); });
        connect(posePart, &QComboBox::currentIndexChanged, this, [this] {
            if (!filling)
                refresh();
        });
        for (int a = 0; a < 3; ++a)
            connect(poseTurn[a], &QDoubleSpinBox::valueChanged, this, [this, a](double v) {
                const QString part = posePart->currentData().toString();
                if (filling || selected < 0 || part.isEmpty())
                    return;
                remember();
                const QString turnKey = QStringLiteral("r") + QChar("xyz"[a]);
                QJsonObject o = object(selected), pose = o.value(QLatin1String("pose")).toObject(), turn = pose.value(part).toObject();
                QJsonValue old = turn.value(turnKey);
                if (!isKeyed(old) && record->isChecked()) { // (recording: keys, from what it was at 0 s)
                    QJsonArray keys;
                    if (time > 0.0005)
                        keys.append(QJsonArray{0, old.isUndefined() ? QJsonValue(0) : old});
                    old = QJsonObject{{QStringLiteral("keyframes"), keys}};
                }
                turn[turnKey] = withValue(old, time, tidy(v));
                pose[part] = turn;
                o[QLatin1String("pose")] = pose;
                setObject(selected, o);
                refresh();
            });
        connect(cameraRoll, &QDoubleSpinBox::valueChanged, this, [this](double v) { sceneSet(QStringLiteral("camera"), QStringLiteral("roll"), tidy(v)); });
        connect(focusOn, &QComboBox::currentIndexChanged, this, [this] {
            if (filling)
                return;
            remember();
            QJsonObject f = layer.value(QLatin1String("focus")).toObject();
            if (const QString id = focusOn->currentData().toString(); id.isEmpty())
                f.remove(QLatin1String("target"));
            else
                f[QLatin1String("target")] = id;
            if (!f.contains(QLatin1String("blur")))
                f[QLatin1String("blur")] = 3; // (picking a focus turns it on)
            layer[QLatin1String("focus")] = f;
            refresh();
        });
        connect(focusDistance, &QDoubleSpinBox::valueChanged, this, [this](double v) { sceneSet(QStringLiteral("focus"), QStringLiteral("distance"), tidy(v)); });
        connect(focusRange, &QDoubleSpinBox::valueChanged, this, [this](double v) { sceneSet(QStringLiteral("focus"), QStringLiteral("range"), tidy(v)); });
        connect(focusBlur, &QDoubleSpinBox::valueChanged, this, [this](double v) { sceneSet(QStringLiteral("focus"), QStringLiteral("blur"), tidy(v)); });
        connect(colorButton, &QPushButton::clicked, this, [this] {
            if (selected < 0)
                return;
            const QColor now(motion::evaluate(object(selected).value(QLatin1String("color")), time, scene).toString(QStringLiteral("#c0c0c0")));
            const QColor c = QColorDialog::getColor(now, this, tr("Colour"));
            if (!c.isValid())
                return;
            remember();
            setProp(selected, QStringLiteral("color"), c.name());
            refresh();
        });
        connect(textureEdit, &QLineEdit::editingFinished, this, [this] { setTexture(textureEdit->text().trimmed()); });
        connect(browse, &QPushButton::clicked, this, [this] {
            const QString file = QFileDialog::getOpenFileName(this, tr("Texture"), {}, tr("Pictures (*.png *.jpg *.jpeg *.bmp *.gif *.webp)"));
            if (!file.isEmpty())
                setTexture(file);
        });
        connect(checker, &QPushButton::clicked, this, [this] { setTexture(QStringLiteral("checker")); });
        connect(segments, &QSpinBox::valueChanged, this, [this](int v) {
            if (filling || selected < 0)
                return;
            const QJsonObject before = layer;
            remember();
            if (v == 0)
                removeProp(selected, QStringLiteral("segments"));
            else
                setProp(selected, QStringLiteral("segments"), v);
            checked(before);
            refresh();
        });
        connect(style, &QComboBox::currentTextChanged, this, [this](const QString& s) {
            if (filling)
                return;
            remember();
            layer[QLatin1String("style")] = withValue(layer.value(QLatin1String("style")), time, s);
            refresh();
        });
        connect(resolution, &QSpinBox::valueChanged, this, [this](int v) {
            if (filling)
                return;
            remember();
            layer[QLatin1String("resolution")] = withValue(layer.value(QLatin1String("resolution")), time, v);
            refresh();
        });
        connect(sceneCamera, &QCheckBox::toggled, this, [this] { refresh(); });
        connect(useView, &QPushButton::clicked, this, [this] { cameraFromView(); });
        for (int i = 0; i < 3; ++i)
            connect(toolButtons[size_t(i)], &QPushButton::clicked, this, [this, i] { setTool(i); });
        connect(grid, &QCheckBox::toggled, this, [this] { draw(); });
        connect(viewButtons[0], &QPushButton::clicked, this, [this] { lookFrom(0, 0); });
        connect(viewButtons[1], &QPushButton::clicked, this, [this] { lookFrom(90, 0); });
        connect(viewButtons[2], &QPushButton::clicked, this, [this] { lookFrom(0, 89); });
        connect(viewButtons[3], &QPushButton::clicked, this, [this] { seeAll(); });
        connect(setKey, &QPushButton::clicked, this, [this] { keyHere(); });
        connect(dropKey, &QPushButton::clicked, this, [this] { dropKeys(); });
        connect(previousKey, &QPushButton::clicked, this, [this] { jumpKey(-1); });
        connect(nextKey, &QPushButton::clicked, this, [this] { jumpKey(1); });
        connect(backgroundButton, &QPushButton::clicked, this, [this] { pickSceneColour({}, QStringLiteral("background"), true); });
        connect(fogButton, &QPushButton::clicked, this, [this] { pickSceneColour(QStringLiteral("fog"), QStringLiteral("color"), false); });
        connect(ambient, &QDoubleSpinBox::valueChanged, this, [this](double v) { sceneSet(QStringLiteral("light"), QStringLiteral("ambient"), tidy(v)); });
        connect(fogNear, &QDoubleSpinBox::valueChanged, this, [this](double v) { sceneSet(QStringLiteral("fog"), QStringLiteral("near"), tidy(v)); });
        connect(fogFar, &QDoubleSpinBox::valueChanged, this, [this](double v) { sceneSet(QStringLiteral("fog"), QStringLiteral("far"), tidy(v)); });
        // Lamps, shadows.
        connect(shadowBox, &QComboBox::currentIndexChanged, this, [this](int i) {
            if (filling || selected < 0)
                return;
            const QJsonObject before = layer;
            remember();
            if (i == 0)
                removeProp(selected, QStringLiteral("shadow"));
            else
                setProp(selected, QStringLiteral("shadow"), i == 1 ? QJsonValue(true) : QJsonValue(QStringLiteral("cast")));
            checked(before); // (a cast shadow costs the object's triangles again)
            refresh();
        });
        connect(lightKind, &QComboBox::currentIndexChanged, this, [this] {
            if (filling || selected < 0)
                return;
            remember();
            setProp(selected, QStringLiteral("kind"), lightKind->currentData().toString());
            refresh();
        });
        connect(aimBox, &QComboBox::currentIndexChanged, this, [this] {
            if (filling || selected < 0)
                return;
            remember();
            if (const QString id = aimBox->currentData().toString(); id.isEmpty())
                removeProp(selected, QStringLiteral("target"));
            else
                setProp(selected, QStringLiteral("target"), id);
            refresh();
        });
        // The biome, sky, weather and ground.
        connect(biomeBox, &QComboBox::currentIndexChanged, this, [this](int i) {
            if (filling)
                return;
            remember();
            if (i <= 0)
                layer.remove(QLatin1String("biome"));
            else
                layer[QLatin1String("biome")] = biomeBox->currentText();
            refresh();
        });
        connect(skyOn, &QCheckBox::toggled, this, [this](bool on) {
            if (filling)
                return;
            remember();
            if (on)
                layer[QLatin1String("sky")] = QJsonObject{{QStringLiteral("top"), QStringLiteral("#4a70b8")}, {QStringLiteral("horizon"), QStringLiteral("#d8e4f0")}};
            else
                layer.remove(QLatin1String("sky"));
            refresh();
        });
        connect(skyTop, &QPushButton::clicked, this, [this] { pickSceneColour(QStringLiteral("sky"), QStringLiteral("top"), false); });
        connect(skyHorizon, &QPushButton::clicked, this, [this] { pickSceneColour(QStringLiteral("sky"), QStringLiteral("horizon"), false); });
        connect(sunButton, &QPushButton::clicked, this, [this] { pickSceneColour(QStringLiteral("sky"), QStringLiteral("sun"), true); });
        connect(stars, &QSpinBox::valueChanged, this, [this](int v) { sceneSet(QStringLiteral("sky"), QStringLiteral("stars"), v); });
        connect(weatherBox, &QComboBox::currentIndexChanged, this, [this] { setWeather(QStringLiteral("type"), weatherBox->currentData().toString()); });
        connect(weatherAmount, &QDoubleSpinBox::valueChanged, this, [this](double v) { setWeather(QStringLiteral("amount"), tidy(v)); });
        connect(weatherWind, &QDoubleSpinBox::valueChanged, this, [this](double v) {
            setWeather(QStringLiteral("wind"), v <= weatherWind->minimum() ? QJsonValue() : QJsonValue(tidy(v)));
        });
        connect(groundOn, &QCheckBox::toggled, this, [this](bool on) {
            if (filling)
                return;
            const QJsonObject before = layer;
            remember();
            layer[QLatin1String("ground_plane")] = on;
            checked(before); // (the ground costs 1152 triangles)
            refresh();
        });
        connect(ground1, &QPushButton::clicked, this, [this] { pickSceneColour({}, QStringLiteral("ground_color"), false); });
        connect(ground2, &QPushButton::clicked, this, [this] { pickSceneColour({}, QStringLiteral("ground_color2"), false); });
        connect(groundMirror, &QDoubleSpinBox::valueChanged, this, [this](double v) { sceneSet({}, QStringLiteral("ground_mirror"), tidy(v)); });
        connect(groundHeight, &QDoubleSpinBox::valueChanged, this, [this](double v) { sceneSet({}, QStringLiteral("ground"), tidy(v)); });
        connect(shadowOpacity, &QDoubleSpinBox::valueChanged, this, [this](double v) { sceneSet({}, QStringLiteral("shadow_opacity"), tidy(v)); });
        connect(environmentBox, &QComboBox::activated, this, [this](int i) {
            if (i > 0)
                loadEnvironment(environmentBox->itemData(i).toString(), environmentBox->itemText(i));
            const QSignalBlocker quiet(environmentBox);
            environmentBox->setCurrentIndex(0);
        });
        connect(corruptModels, &QDoubleSpinBox::valueChanged, this, [this](double v) { sceneSet({}, QStringLiteral("corrupt_models"), tidy(v)); });

        view->press = [this](QMouseEvent* e) { mousePress(e); };
        view->move = [this](QMouseEvent* e) { mouseMove(e); };
        view->release = [this](QMouseEvent*) {
            drag = None;
            fillProps();
        };
        view->wheel = [this](QWheelEvent* e) {
            if (sceneCamera->isChecked())
                return;
            dist = std::clamp(dist * float(std::pow(0.88, e->angleDelta().y() / 120.0)), 0.5f, 300.0f);
            draw();
        };
        view->key = [this](QKeyEvent* e) {
            if (e->key() == Qt::Key_Delete || e->key() == Qt::Key_Backspace)
                removeObject();
            else if (e->key() == Qt::Key_F && selected >= 0 && selected < int(seen.frames.size())) {
                target = seen.frames[size_t(selected)].map(QVector3D());
                sceneCamera->setChecked(false);
                draw();
            } else if (e->key() == Qt::Key_D && (e->modifiers() & Qt::ControlModifier))
                duplicateObject();
            else if (e->modifiers() == Qt::NoModifier && (e->key() == Qt::Key_W || e->key() == Qt::Key_E || e->key() == Qt::Key_R))
                setTool(e->key() == Qt::Key_W ? MoveTool : e->key() == Qt::Key_E ? TurnTool : SizeTool);
            else if (e->key() == Qt::Key_Home)
                seeAll();
            else
                e->ignore();
        };
        view->resized = [this] { draw(); };

        // Open on the scene camera's view (from its place towards what it looks at), at a distance that fits.
        frameSceneCamera();
        selected = -1;
        refresh();
    }

    // ---- The objects ----
    QJsonArray objects() const { return layer.value(QLatin1String("objects")).toArray(); }
    QJsonObject object(int i) const { return objects().at(i).toObject(); }
    void setObject(int i, const QJsonObject& o)
    {
        QJsonArray a = objects();
        a[i] = o;
        layer[QLatin1String("objects")] = a;
    }
    // With "Record keyframes" on (or `key` asked for), a setting without keys gets them: what it was at 0 s and the
    // new value at this time.
    void setProp(int i, const QString& key, const QJsonValue& v, bool makeKey = false)
    {
        QJsonObject o = object(i);
        QJsonValue old = o.value(key);
        if (!isKeyed(old) && !isBound(old) && (makeKey || (record->isChecked() && animatable(key)))) {
            QJsonArray keys;
            if (time > 0.0005)
                keys.append(QJsonArray{0, old.isUndefined() ? fallback(key) : old});
            old = QJsonObject{{QStringLiteral("keyframes"), keys}};
        }
        o[key] = withValue(old, time, v);
        setObject(i, o);
    }
    bool animatable(const QString& key) const
    {
        return key == QLatin1String("color") || std::any_of(fields.begin(), fields.end(), [&](const Field& f) { return f.key == key; });
    }
    QJsonValue fallback(const QString& key) const
    {
        for (const Field& f : fields)
            if (f.key == key)
                return f.fallback;
        return key == QLatin1String("color") ? QJsonValue(QStringLiteral("#c0c0c0")) : QJsonValue();
    }
    QJsonObject objectNow(int i) const { return worldNow().value(QLatin1String("objects")).toArray().at(i).toObject(); }
    void sceneSet(const QString& group, const QString& key, const QJsonValue& v)
    {
        if (filling)
            return;
        remember();
        if (group.isEmpty())
            layer[key] = withValue(layer.value(key), time, v);
        else {
            QJsonObject g = layer.value(group).toObject();
            g[key] = withValue(g.value(key), time, v);
            layer[group] = g;
        }
        refresh();
    }
    // The weather: a setting changed (empty: none of its own, the biome's; the biome's weather becomes its own first).
    void setWeather(const QString& key, const QJsonValue& v)
    {
        if (filling)
            return;
        remember();
        if (key == QLatin1String("type") && v.toString().isEmpty())
            layer.remove(QLatin1String("weather"));
        else {
            const QJsonValue was = layer.contains(QLatin1String("weather")) ? layer.value(QLatin1String("weather"))
                                                                            : retro3d::withBiomeFilled(layer).value(QLatin1String("weather"));
            QJsonObject w = was.isString() ? QJsonObject{{QStringLiteral("type"), was}} : was.toObject();
            if (v.isUndefined())
                w.remove(key);
            else
                w[key] = withValue(w.value(key), time, v);
            if (!w.contains(QLatin1String("type")))
                w[QLatin1String("type")] = QStringLiteral("rain");
            layer[QLatin1String("weather")] = w;
        }
        refresh();
    }
    void pickSceneColour(const QString& group, const QString& key, bool seeThrough)
    {
        const QJsonObject now = retro3d::withBiomeFilled(worldNow()), g = group.isEmpty() ? now : now.value(group).toObject();
        const QColor c = QColorDialog::getColor(QColor(g.value(key).toString(seeThrough ? QStringLiteral("#00000000") : QStringLiteral("#000000"))), this,
                                                tr("Colour"), seeThrough ? QColorDialog::ShowAlphaChannel : QColorDialog::ColorDialogOptions());
        if (c.isValid())
            sceneSet(group, key, c.alpha() < 255 ? c.name(QColor::HexArgb) : c.name());
    }

    // ---- Keys ----
    // Keys the picked object's place, turn and size (the sizes it has) at this time.
    void keyHere()
    {
        if (selected < 0)
            return;
        remember();
        const QJsonObject raw = object(selected), now = objectNow(selected);
        for (const char* k : {"x", "y", "z", "rx", "ry", "rz", "scale", "sx", "sy", "sz"}) {
            const QString key = QLatin1String(k);
            if ((k[0] != 's' || raw.contains(key)) && !isBound(raw.value(key))) // (sizes only if it has them; not music-driven ones)
                setProp(selected, key, tidy(now.value(key).toDouble(fallback(key).toDouble())), true);
        }
        status->setText(tr("Keyed %1 at %2 s.").arg(raw.value(QLatin1String("id")).toString()).arg(time, 0, 'f', 2));
        refresh();
    }
    // Removes the picked object's keys at this time; a setting left with none keeps the value it had.
    void dropKeys()
    {
        if (selected < 0)
            return;
        QJsonObject o = object(selected);
        const QJsonObject now = objectNow(selected);
        bool any = false;
        for (const QString& key : o.keys()) {
            if (!isKeyed(o.value(key)))
                continue;
            QJsonObject anim = o.value(key).toObject();
            const double t = keyTime(anim, time);
            QJsonArray keys;
            for (const QJsonValue& k : anim.value(QLatin1String("keyframes")).toArray())
                if (std::abs(k.toArray().at(0).toDouble() - t) < 1e-3)
                    any = true;
                else
                    keys.append(k);
            anim[QLatin1String("keyframes")] = keys;
            o[key] = keys.isEmpty() ? now.value(key) : QJsonValue(anim);
        }
        if (!any) {
            status->setText(tr("No keys here: go to one with ◀◆ or ◆▶."));
            return;
        }
        remember();
        setObject(selected, o);
        status->setText(tr("Keys at %1 s removed.").arg(time, 0, 'f', 2));
        refresh();
    }
    // Goes to the picked object's (or, with nothing picked, any) key before or after this time.
    void jumpKey(int direction)
    {
        std::optional<double> best;
        auto collect = [&](const QJsonObject& o) {
            for (const QJsonValue& v : o)
                if (isKeyed(v))
                    for (const QJsonValue& k : v.toObject().value(QLatin1String("keyframes")).toArray()) {
                        const double kt = k.toArray().at(0).toDouble();
                        if (kt < 0 || kt > duration || (direction < 0 ? kt >= time - 1e-3 : kt <= time + 1e-3))
                            continue;
                        if (!best || (direction < 0 ? kt > *best : kt < *best))
                            best = kt;
                    }
        };
        if (selected >= 0)
            collect(object(selected));
        else {
            for (const QJsonValue& v : objects())
                collect(v.toObject());
            collect(layer.value(QLatin1String("camera")).toObject());
        }
        if (!best) {
            status->setText(direction < 0 ? tr("No key before this time.") : tr("No key after this time."));
            return;
        }
        const QSignalBlocker quiet(slider);
        slider->setValue(int(std::round(*best * 30)));
        time = *best;
        refresh();
    }
    void removeProp(int i, const QString& key)
    {
        QJsonObject o = object(i);
        o.remove(key);
        setObject(i, o);
    }
    QStringList ids() const
    {
        QStringList out;
        for (const QJsonValue& v : objects())
            out << v.toObject().value(QLatin1String("id")).toString();
        return out;
    }
    QString freshId(const QString& base) const
    {
        const QStringList taken = ids();
        for (int n = 1;; ++n)
            if (const QString id = base + QLatin1Char('_') + QString::number(n); !taken.contains(id))
                return id;
    }
    void giveIds()
    {
        QJsonArray a = objects();
        for (qsizetype i = 0; i < a.size(); ++i) {
            QJsonObject o = a[i].toObject();
            if (o.value(QLatin1String("id")).toString().isEmpty()) {
                layer[QLatin1String("objects")] = a;
                o[QLatin1String("id")] = freshId(o.value(QLatin1String("shape")).toString(QStringLiteral("cube")));
                a[i] = o;
            }
        }
        layer[QLatin1String("objects")] = a;
    }
    int indexOf(const QString& id) const { return id.isEmpty() ? -1 : int(ids().indexOf(id)); }
    bool under(int i, int ancestor) const // (i is ancestor or one of its children's children...)
    {
        for (int depth = 0; i >= 0 && depth < 20; ++depth) {
            if (i == ancestor)
                return true;
            i = indexOf(object(i).value(QLatin1String("parent")).toString());
        }
        return false;
    }

    void remember()
    {
        undo.push_back(layer);
        if (undo.size() > 200)
            undo.erase(undo.begin());
    }
    void stepBack()
    {
        if (undo.empty())
            return;
        layer = undo.back();
        undo.pop_back();
        selected = std::min(selected, int(objects().size()) - 1);
        refresh();
    }
    // An environment preset in place of the scene (the layer keeps its own name, place and size on the picture).
    void loadEnvironment(const QString& file, const QString& name)
    {
        QFile f(file);
        QJsonObject next = f.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(f.readAll()).object().value(QLatin1String("layer")).toObject()
                                                       : QJsonObject{};
        if (next.isEmpty()) {
            status->setText(tr("Can't read %1.").arg(QFileInfo(file).fileName()));
            return;
        }
        for (const char* k : {"id", "x", "y", "width", "height", "name", "parent", "visible", "opacity"})
            if (layer.contains(QLatin1String(k)))
                next[QLatin1String(k)] = layer.value(QLatin1String(k));
            else
                next.remove(QLatin1String(k));
        next[QLatin1String("type")] = QStringLiteral("scene3d");
        const QJsonObject before = layer;
        remember();
        layer = next;
        if (!checked(before))
            return;
        selected = -1;
        refresh();
        seeAll();
        status->setText(tr("Loaded %1: %2 objects. Undo puts the scene back.").arg(name).arg(objects().size()));
    }
    // Keeps an edit only if the layer is still within its limits.
    bool checked(const QJsonObject& before)
    {
        const QString error = retro3d::check(layer);
        if (error.isEmpty())
            return true;
        layer = before;
        if (!undo.empty())
            undo.pop_back();
        status->setText(error);
        return false;
    }

    // A model from pictures of those that come with MVP (next to the program in models/3d: Kenney's animals, cars,
    // people and kits, the showcase sets' own), kept as models/3d/... so the project works wherever MVP is; or a file.
    QString pickModel()
    {
        const QDir bundled(QDir(QCoreApplication::applicationDirPath()).filePath(QStringLiteral("models/3d")));
        std::vector<Gallery::Item> all;
        QStringList found;
        for (QDirIterator it(bundled.path(), {QStringLiteral("*.glb"), QStringLiteral("*.gltf"), QStringLiteral("*.obj")}, QDir::Files,
                             QDirIterator::Subdirectories);
             it.hasNext();)
            found << bundled.relativeFilePath(it.next());
        found.sort(Qt::CaseInsensitive);
        for (const QString& rel : found)
            all.push_back({QFileInfo(rel).completeBaseName(), QStringLiteral("models/3d/") + rel, QFileInfo(rel).path()});
        if (!all.empty()) {
            Gallery g(this, tr("3D models"), all, modelPicture, tr("Other file..."));
            if (g.exec() != QDialog::Accepted)
                return {};
            if (g.chosen != QLatin1String("?"))
                return g.chosen;
        }
        return QFileDialog::getOpenFileName(this, tr("3D model"), {}, tr("3D models (*.obj *.gltf *.glb)"));
    }
    // A reference picture or video faded over the view (none: taken away).
    void setReference(const QString& file)
    {
        referenceFile = file;
        referenceVideo = !file.isEmpty() && !QImageReader(file).canRead();
        referenceAt = -1;
        view->reference = file.isEmpty() || referenceVideo ? QImage() : QImage(file);
        draw();
        if (!file.isEmpty() && view->reference.isNull())
            status->setText(tr("Can't read %1.").arg(QFileInfo(file).fileName()));
    }
    // A model for the picked object (it becomes a model), kept only if it can be drawn.
    void setModel(const QString& file)
    {
        if (selected < 0 || filling || file.isEmpty() || file == object(selected).value(QLatin1String("model")).toString())
            return;
        QString error;
        if (!model3d::load(file, &error)) {
            status->setText(error);
            fillProps();
            return;
        }
        const QJsonObject before = layer;
        remember();
        setProp(selected, QStringLiteral("shape"), QStringLiteral("model"));
        setProp(selected, QStringLiteral("model"), file);
        removeProp(selected, QStringLiteral("animation"));
        if (checked(before))
            status->clear();
        refresh();
    }
    void addObject(const QString& shape, const QString& model = {})
    {
        if (objects().size() >= retro3d::kMaxObjects) {
            status->setText(tr("3D layers: up to %1 objects.").arg(retro3d::kMaxObjects));
            return;
        }
        const QJsonObject before = layer;
        remember();
        QJsonObject o{{QStringLiteral("shape"), shape},
                      {QStringLiteral("id"), freshId(shape)},
                      {QStringLiteral("x"), tidy(target.x())},
                      {QStringLiteral("y"), shape == QLatin1String("plane") ? 0.0 : 0.5},
                      {QStringLiteral("z"), tidy(target.z())},
                      {QStringLiteral("color"), QStringLiteral("#e8643c")}};
        if (!model.isEmpty()) { // (its own colours)
            o[QStringLiteral("model")] = model;
            o.remove(QStringLiteral("color"));
        }
        if (shape == QLatin1String("plane"))
            o[QStringLiteral("scale")] = 4;
        QJsonArray a = objects();
        a.append(o);
        layer[QLatin1String("objects")] = a;
        if (checked(before)) {
            selected = int(a.size()) - 1;
            status->clear();
        }
        refresh();
    }
    void duplicateObject()
    {
        if (selected < 0)
            return;
        if (objects().size() >= retro3d::kMaxObjects) {
            status->setText(tr("3D layers: up to %1 objects.").arg(retro3d::kMaxObjects));
            return;
        }
        const QJsonObject before = layer;
        remember();
        QJsonObject o = object(selected);
        o[QLatin1String("id")] = freshId(o.value(QLatin1String("shape")).toString(QStringLiteral("cube")));
        if (o.value(QLatin1String("x")).isDouble() || o.value(QLatin1String("x")).isUndefined())
            o[QLatin1String("x")] = tidy(o.value(QLatin1String("x")).toDouble() + 0.6);
        QJsonArray a = objects();
        a.insert(selected + 1, o);
        layer[QLatin1String("objects")] = a;
        if (checked(before))
            ++selected;
        refresh();
    }
    // Deletes the picked object and everything hung from it (Undo brings them back).
    void removeObject()
    {
        if (selected < 0)
            return;
        remember();
        const int gone = selected;
        QStringList removed;
        QJsonArray a, all = objects();
        for (int i = 0; i < all.size(); ++i)
            if (under(i, gone))
                removed << all[i].toObject().value(QLatin1String("id")).toString();
            else
                a.append(all[i]);
        layer[QLatin1String("objects")] = a;
        QJsonObject cam = layer.value(QLatin1String("camera")).toObject();
        for (const char* key : {"target", "follow"})
            if (removed.contains(cam.value(QLatin1String(key)).toString()))
                cam.remove(QLatin1String(key));
        layer[QLatin1String("camera")] = cam;
        selected = std::min(gone, int(a.size()) - 1);
        refresh();
    }
    void rename(const QString& id)
    {
        if (selected < 0 || filling)
            return;
        const QString old = object(selected).value(QLatin1String("id")).toString();
        if (id == old)
            return;
        if (id.isEmpty() || ids().contains(id)) {
            status->setText(tr("Names must be different from the others."));
            fillProps();
            return;
        }
        remember();
        QJsonArray a = objects();
        for (qsizetype i = 0; i < a.size(); ++i) {
            QJsonObject o = a[i].toObject();
            if (i == selected)
                o[QLatin1String("id")] = id;
            else if (o.value(QLatin1String("parent")).toString() == old)
                o[QLatin1String("parent")] = id;
            a[i] = o;
        }
        layer[QLatin1String("objects")] = a;
        QJsonObject cam = layer.value(QLatin1String("camera")).toObject();
        for (const char* key : {"target", "follow"})
            if (cam.value(QLatin1String(key)).toString() == old)
                cam[QLatin1String(key)] = id;
        layer[QLatin1String("camera")] = cam;
        status->clear();
        refresh();
    }
    // A new parent, keeping the object where it is in the world.
    void reparent(const QString& parent)
    {
        if (selected < 0 || selected >= int(seen.frames.size()))
            return;
        remember();
        const QVector3D world = seen.frames[size_t(selected)].map(QVector3D());
        const int p = indexOf(parent);
        const QVector3D local = p >= 0 && p < int(seen.frames.size()) ? seen.frames[size_t(p)].inverted().map(world) : world;
        if (parent.isEmpty())
            removeProp(selected, QStringLiteral("parent"));
        else
            setProp(selected, QStringLiteral("parent"), parent);
        removeProp(selected, QStringLiteral("bone")); // (a part of the old parent)
        setProp(selected, QStringLiteral("x"), tidy(local.x()));
        setProp(selected, QStringLiteral("y"), tidy(local.y()));
        setProp(selected, QStringLiteral("z"), tidy(local.z()));
        refresh();
    }
    void setTexture(const QString& texture)
    {
        if (selected < 0 || filling || texture == object(selected).value(QLatin1String("texture")).toString())
            return;
        remember();
        if (texture.isEmpty())
            removeProp(selected, QStringLiteral("texture"));
        else
            setProp(selected, QStringLiteral("texture"), texture);
        refresh();
    }

    // ---- The view ----
    QVector3D eye() const
    {
        const float y = yaw * kPi / 180, p = pitch * kPi / 180;
        return target + dist * QVector3D(std::cos(p) * std::sin(y), std::sin(p), std::cos(p) * std::cos(y));
    }
    QJsonObject worldNow() const { return motion::evaluate(layer, time, scene).toObject(); }
    // The editor's view starts where the scene's camera is, looking where it looks.
    void frameSceneCamera()
    {
        retro3d::Seen probe;
        retro3d::render(worldNow(), {64, 36}, {}, &probe);
        const QJsonObject cam = worldNow().value(QLatin1String("camera")).toObject();
        const int t = indexOf(cam.value(QLatin1String("target")).toString()), f = indexOf(cam.value(QLatin1String("follow")).toString());
        QVector3D at(cam.value(QLatin1String("x")).toDouble(0), cam.value(QLatin1String("y")).toDouble(1.5), cam.value(QLatin1String("z")).toDouble(5));
        QVector3D look(cam.value(QLatin1String("look_x")).toDouble(0), cam.value(QLatin1String("look_y")).toDouble(0),
                       cam.value(QLatin1String("look_z")).toDouble(0));
        if (f >= 0 && f < int(probe.frames.size()))
            at += probe.frames[size_t(f)].map(QVector3D());
        if (t >= 0 && t < int(probe.frames.size()))
            look += probe.frames[size_t(t)].map(QVector3D());
        const QVector3D d = at - look;
        if (d.length() < 0.01f)
            return;
        target = look;
        dist = std::clamp(d.length(), 1.0f, 300.0f);
        pitch = std::asin(std::clamp(d.y() / d.length(), -1.0f, 1.0f)) * 180 / kPi;
        yaw = std::atan2(d.x(), d.z()) * 180 / kPi;
    }
    // Puts the scene's camera where the editor's view is.
    void cameraFromView()
    {
        putCamera(eye(), target, 55);
        status->setText(tr("The scene's camera is now this view (at %1 s if it has keys).").arg(time, 0, 'f', 2));
        refresh();
    }
    double cameraFov() const { return worldNow().value(QLatin1String("camera")).toObject().value(QLatin1String("fov")).toDouble(60); }
    // The picked object's middle and height (its size up and down), as placed now.
    std::optional<std::pair<QVector3D, double>> pickedPlace(int k) const
    {
        if (k < 0 || k >= int(seen.frames.size()))
            return {};
        const QJsonObject o = objectNow(k);
        return std::pair{seen.frames[size_t(k)].map(QVector3D()),
                         std::max(0.05, std::abs(o.value(QLatin1String("scale")).toDouble(1) * o.value(QLatin1String("sy")).toDouble(1)))};
    }
    // The scene's camera on the picked object from in front of it (a little to its right), `shown` of its height in
    // the picture (as the camera's "frame": close 0.45, medium 0.9, wide 1.8), by the lens it has.
    void frameShot(double shown)
    {
        const auto place = pickedPlace(selected);
        if (!place) {
            status->setText(tr("Pick what to frame first."));
            return;
        }
        const auto [middle, h] = *place;
        const QVector3D look = middle + QVector3D(0, float((shown < 0.5 ? 0.28 : shown < 1 ? 0.12 : 0) * h), 0);
        QVector3D face = seen.frames[size_t(selected)].mapVector({0, 0, 1});
        face.setY(0);
        face = face.lengthSquared() > 1e-6f ? face.normalized() : QVector3D(0, 0, 1);
        const float a = 20 * kPi / 180;
        const QVector3D from(face.x() * std::cos(a) + face.z() * std::sin(a), 0, face.z() * std::cos(a) - face.x() * std::sin(a));
        const double d = shown * h / 2 / std::tan(cameraFov() * kPi / 360);
        putCamera(look + from * float(d) + QVector3D(0, float(0.02 * h), 0), look, {});
        status->setText(tr("The scene's camera frames %1 (at %2 s if it has keys).").arg(object(selected).value(QLatin1String("id")).toString()).arg(time, 0, 'f', 2));
        refresh();
    }
    // Over the shoulder of the one in the shoulder list onto the picked one: from behind them, their shoulder at the
    // picture's edge (side -1: left), the picked one from the waist up, by the lens (long ones work best: 85 mm and up).
    void overShoulder(int side)
    {
        const int f = indexOf(shoulderBox->currentData().toString());
        const auto onto = pickedPlace(selected), past = pickedPlace(f);
        if (!onto || !past || f == selected) {
            status->setText(tr("Pick who to look at, and choose whose shoulder to look past."));
            return;
        }
        const auto [t, h] = *onto;
        const QVector3D s = past->first, look = t + QVector3D(0, float(0.28 * h), 0);
        const double fov = cameraFov() * kPi / 180, d = 0.9 * h / 2 / std::tan(fov / 2);
        const double want = side * std::atan(0.95 * std::tan(fov / 2) * 16 / 9), base = std::atan2(s.x() - t.x(), s.z() - t.z());
        std::optional<std::pair<double, QVector3D>> best;
        for (int i = -800; i <= 800; ++i) { // (round the picked one, a tenth of a degree a step)
            const double th = base + i * kPi / 1800;
            const QVector3D c(float(t.x() + d * std::sin(th)), 0, float(t.z() + d * std::cos(th)));
            const QVector3D v = QVector3D(t.x() - c.x(), 0, t.z() - c.z()).normalized(), o(s.x() - c.x(), 0, s.z() - c.z());
            const double depth = QVector3D::dotProduct(o, v), lateral = -o.x() * v.z() + o.z() * v.x();
            if (depth <= 0.15)
                continue;
            if (const double miss = std::abs(std::atan2(lateral, depth) - want); !best || miss < best->first)
                best = std::pair{miss, c};
        }
        if (!best) {
            status->setText(tr("They're too far apart for that shot with this lens."));
            return;
        }
        putCamera(best->second + QVector3D(0, look.y() + float(0.03 * h), 0), look, {});
        status->setText(tr("Over %1's shoulder onto %2.").arg(shoulderBox->currentText(), object(selected).value(QLatin1String("id")).toString()));
        refresh();
    }
    // Puts the scene's camera at `at` looking at `look` (from the object it follows or watches, if it does), keyed at
    // this time if it has keys; `fov` too if given.
    void putCamera(QVector3D at, QVector3D look, std::optional<double> fov)
    {
        remember();
        QJsonObject cam = layer.value(QLatin1String("camera")).toObject();
        const QJsonObject now = worldNow().value(QLatin1String("camera")).toObject();
        if (const int f = indexOf(now.value(QLatin1String("follow")).toString()); f >= 0 && f < int(seen.frames.size()))
            at -= seen.frames[size_t(f)].map(QVector3D());
        if (const int t = indexOf(now.value(QLatin1String("target")).toString()); t >= 0 && t < int(seen.frames.size()))
            look -= seen.frames[size_t(t)].map(QVector3D());
        const std::pair<const char*, float> values[] = {{"x", at.x()},      {"y", at.y()},      {"z", at.z()},
                                                        {"look_x", look.x()}, {"look_y", look.y()}, {"look_z", look.z()}};
        for (const auto& [key, v] : values)
            cam[QLatin1String(key)] = withValue(cam.value(QLatin1String(key)), time, tidy(v));
        if (fov)
            cam[QLatin1String("fov")] = withValue(cam.value(QLatin1String("fov")), time, *fov);
        cam.remove(QLatin1String("frame")); // (a framing of its own would move it again)
        layer[QLatin1String("camera")] = cam;
        const QSignalBlocker quiet(sceneCamera);
        sceneCamera->setChecked(true);
    }

    void setTool(int t)
    {
        tool = Tool(t);
        toolButtons[size_t(t)]->setChecked(true);
        view->hot = -1;
        draw();
    }
    void lookFrom(float y, float p)
    {
        sceneCamera->setChecked(false);
        yaw = y;
        pitch = p;
        draw();
    }
    // Fits everything that's shown in the view.
    void seeAll()
    {
        QVector3D lo(1e9f, 1e9f, 1e9f), hi(-1e9f, -1e9f, -1e9f);
        for (size_t k = 0; k < seen.frames.size(); ++k)
            if (seen.shown[k]) {
                const QVector3D at = seen.frames[k].map(QVector3D());
                lo = QVector3D(std::min(lo.x(), at.x()), std::min(lo.y(), at.y()), std::min(lo.z(), at.z()));
                hi = QVector3D(std::max(hi.x(), at.x()), std::max(hi.y(), at.y()), std::max(hi.z(), at.z()));
            }
        if (lo.x() > hi.x())
            return;
        sceneCamera->setChecked(false);
        target = (lo + hi) / 2;
        dist = std::clamp((hi - lo).length() * 1.1f + 3, 2.0f, 300.0f);
        draw();
    }
    QMatrix4x4 parentOf(int k) const
    {
        const int p = indexOf(object(k).value(QLatin1String("parent")).toString());
        return p >= 0 && p < int(seen.frames.size()) ? seen.frames[size_t(p)] : QMatrix4x4();
    }
    // The axes the picked object turns round when rx, ry or rz change (ry turns first, then rx, then rz).
    std::array<QVector3D, 3> turnAxes() const
    {
        const QMatrix4x4 parent = parentOf(selected);
        QMatrix4x4 m = parent;
        m.rotate(float(objectNow(selected).value(QLatin1String("ry")).toDouble(0)), 0, 1, 0);
        return {m.mapVector({1, 0, 0}).normalized(), parent.mapVector({0, 1, 0}).normalized(),
                seen.frames[size_t(selected)].mapVector({0, 0, 1}).normalized()};
    }
    QPointF toView(const QPointF& onPicture) const
    {
        return {onPicture.x() * view->width() / std::max(1, size3d.width()), onPicture.y() * view->height() / std::max(1, size3d.height())};
    }

    void draw()
    {
        QJsonObject now = worldNow();
        const QSize vs = view->size();
        const int lines = std::clamp(now.value(QLatin1String("resolution")).toInt(240), 96, retro3d::kMaxLines);
        const int h = std::max(32, std::min(lines, vs.height()));
        const int w = std::clamp(int(std::round(h * double(vs.width()) / std::max(1, vs.height()))), 1, retro3d::kMaxLines * 4);
        if (!sceneCamera->isChecked()) {
            const QVector3D e = eye();
            now[QLatin1String("camera")] = QJsonObject{{QStringLiteral("x"), e.x()},           {QStringLiteral("y"), e.y()},
                                                       {QStringLiteral("z"), e.z()},           {QStringLiteral("look_x"), target.x()},
                                                       {QStringLiteral("look_y"), target.y()}, {QStringLiteral("look_z"), target.z()},
                                                       {QStringLiteral("fov"), 55}};
            now.remove(QLatin1String("focus")); // (depth of field only through the scene's camera)
        }
        if (QColor(now.value(QLatin1String("background")).toString(QStringLiteral("#00000000"))).alpha() == 0)
            now[QLatin1String("background")] = QStringLiteral("#3a4150");
        if (!now.contains(QLatin1String("time")))
            now[QLatin1String("time")] = time;
        const double t = time;
        if (referenceVideo && referenceAt != time) {
            referenceAt = time;
            view->reference = motion::videoPicture(referenceFile, time, {960, 540});
        }
        view->picture = retro3d::render(now, {w, h}, [t](const QJsonObject& o) { return motion::texture3d(o, t); }, &seen);
        size3d = {w, h};
        // An outline round the picked object, and a diamond on each empty.
        QImage overlay(w, h, QImage::Format_ARGB32_Premultiplied);
        overlay.fill(Qt::transparent);
        if (grid->isChecked()) { // (a line every unit on the ground, hidden by what stands on it)
            const float g = float(now.value(QLatin1String("ground")).toDouble(0));
            QPainter gp(&overlay);
            for (int k = -10; k <= 10; ++k)
                for (int along = 0; along < 2; ++along) {
                    gp.setPen(k != 0 ? QColor(255, 255, 255, 40) : along == 0 ? QColor(235, 75, 75, 150) : QColor(85, 145, 255, 150));
                    for (int j = -10; j < 10; ++j) {
                        const auto a = onPicture(along == 0 ? QVector3D(float(j), g, float(k)) : QVector3D(float(k), g, float(j)));
                        const auto b = onPicture(along == 0 ? QVector3D(float(j + 1), g, float(k)) : QVector3D(float(k), g, float(j + 1)));
                        if (a && b)
                            gp.drawLine(*a, *b);
                    }
                }
            gp.end();
            const QJsonArray all = now.value(QLatin1String("objects")).toArray();
            std::vector<char> flat(size_t(all.size()));
            for (int k = 0; k < all.size(); ++k)
                flat[size_t(k)] = all[k].toObject().value(QLatin1String("shape")).toString() == QLatin1String("plane") ||
                                  all[k].toObject().value(QLatin1String("floor")).toBool();
            for (int y = 0; y < h; ++y) {
                auto* line = reinterpret_cast<QRgb*>(overlay.scanLine(y));
                for (int x = 0; x < w; ++x)
                    if (const int id = seen.ids[size_t(y) * w + x]; id >= 0 && id < int(flat.size()) && !flat[size_t(id)])
                        line[x] = 0;
            }
        }
        if (selected >= 0)
            for (int y = 0; y < h; ++y)
                for (int x = 0; x < w; ++x) {
                    if (seen.ids[size_t(y) * w + x] != selected)
                        continue;
                    auto other = [&](int xx, int yy) { return xx < 0 || yy < 0 || xx >= w || yy >= h || seen.ids[size_t(yy) * w + xx] != selected; };
                    if (other(x - 1, y) || other(x + 1, y) || other(x, y - 1) || other(x, y + 1))
                        overlay.setPixel(x, y, qRgb(255, 214, 10));
                }
        view->marks.clear();
        const QJsonArray all = now.value(QLatin1String("objects")).toArray();
        for (int k = 0; k < int(std::min<size_t>(all.size(), seen.frames.size())); ++k)
            if (handleOnly(all[k].toObject()) && seen.shown[size_t(k)])
                if (const auto p = onPicture(seen.frames[size_t(k)].map(QVector3D())))
                    view->marks.push_back({*p, k == selected});
        // The picked object's handles, the same size on the screen wherever it is: arrows along x, y and z (move),
        // rings round its turning axes (turn), or handles along its own axes and a square in the middle (size).
        view->handles.clear();
        QVariantList tips;
        if (selected >= 0 && selected < int(seen.frames.size()) && seen.shown[size_t(selected)]) {
            const QMatrix4x4& frame = seen.frames[size_t(selected)];
            const QVector3D at = frame.map(QVector3D());
            const float length = std::max(0.05f, (at - seen.eye).length() * 0.16f);
            const QColor colours[] = {QColor(235, 75, 75), QColor(95, 215, 95), QColor(85, 145, 255)};
            const QVector3D units[] = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}};
            if (const auto from = onPicture(at)) {
                const std::array<QVector3D, 3> turns = tool == TurnTool ? turnAxes() : std::array<QVector3D, 3>{};
                for (int i = 0; i < 3; ++i) {
                    View::Handle h{{}, colours[i], View::ArrowHandle};
                    if (tool == TurnTool) {
                        h.kind = View::RingHandle;
                        const QVector3D n = turns[size_t(i)];
                        const QVector3D u = QVector3D::crossProduct(n, std::abs(n.y()) < 0.9f ? QVector3D(0, 1, 0) : QVector3D(1, 0, 0)).normalized();
                        const QVector3D v = QVector3D::crossProduct(n, u);
                        QPointF far = *from;
                        for (int j = 0; j < 48; ++j) {
                            const float a = j * 2 * kPi / 48;
                            const auto q = onPicture(at + (u * std::cos(a) + v * std::sin(a)) * length * 0.9f);
                            if (!q) {
                                h.line.clear();
                                break;
                            }
                            h.line << *q;
                            if (QLineF(*q, *from).length() > QLineF(far, *from).length())
                                far = *q;
                        }
                        tips << toView(far);
                    } else {
                        const QVector3D dir = tool == SizeTool ? frame.mapVector(units[i]).normalized() : units[i];
                        const auto to = onPicture(at + dir * length);
                        h.line = QPolygonF{*from, to.value_or(*from)};
                        h.kind = tool == SizeTool ? View::SizeHandle : View::ArrowHandle;
                        tips << toView(tool == SizeTool ? h.line.last() : (h.line.first() + h.line.last()) / 2);
                    }
                    view->handles.push_back(h);
                }
                if (tool == SizeTool) {
                    view->handles.push_back({QPolygonF{*from}, QColor(235, 235, 235), View::MiddleHandle});
                    tips << toView(*from);
                }
            }
        }
        view->setProperty("gizmo", tips); // (the middle of each arrow, on the view: for the tests)
        view->overlay = overlay;
        view->update();
    }
    std::optional<QPointF> onPicture(const QVector3D& w) const
    {
        const QVector4D c = seen.viewProj * QVector4D(w, 1);
        if (c.w() < 0.05f)
            return std::nullopt;
        return QPointF((c.x() / c.w() + 1) * 0.5 * size3d.width(), (1 - c.y() / c.w()) * 0.5 * size3d.height());
    }
    QPointF toPicture(const QPoint& p) const
    {
        return {(p.x() + 0.5) * size3d.width() / std::max(1, view->width()), (p.y() + 0.5) * size3d.height() / std::max(1, view->height())};
    }
    // The object under the mouse: an empty's diamond first, then what's drawn there.
    int pick(const QPoint& p) const
    {
        const double sx = double(view->width()) / std::max(1, size3d.width()), sy = double(view->height()) / std::max(1, size3d.height());
        const QJsonArray all = objects();
        for (int k = 0; k < int(std::min<size_t>(all.size(), seen.frames.size())); ++k)
            if (handleOnly(all[k].toObject()) && seen.shown[size_t(k)])
                if (const auto at = onPicture(seen.frames[size_t(k)].map(QVector3D())))
                    if (std::hypot(at->x() * sx - p.x(), at->y() * sy - p.y()) < 9)
                        return k;
        const QPointF q = toPicture(p);
        const int x = int(q.x()), y = int(q.y());
        if (x < 0 || y < 0 || x >= size3d.width() || y >= size3d.height() || seen.ids.empty())
            return -1;
        return seen.ids[size_t(y) * size3d.width() + x];
    }
    // The handle under the mouse (0 x, 1 y, 2 z, 3 the size square), or -1.
    int arrowAt(const QPoint& p) const
    {
        int best = -1;
        double nearest = 8;
        for (int i = 0; i < int(view->handles.size()); ++i) {
            const View::Handle& h = view->handles[size_t(i)];
            if (h.kind == View::MiddleHandle) {
                if (h.line.size() == 1 && QLineF(QPointF(p), toView(h.line[0])).length() < 10)
                    return i; // (the square wins over the handles' ends under it)
                continue;
            }
            const int n = int(h.line.size());
            for (int j = 0; j + 1 < n + (h.kind == View::RingHandle); ++j) {
                const QPointF a = toView(h.line[j]), b = toView(h.line[(j + 1) % n]), ab = b - a;
                const double len2 = QPointF::dotProduct(ab, ab);
                if (h.kind != View::RingHandle && len2 < 16)
                    continue;
                const double t = len2 > 0 ? std::clamp(QPointF::dotProduct(QPointF(p) - a, ab) / len2, 0.0, 1.0) : 0;
                if (const double d = QLineF(QPointF(p), a + ab * t).length(); d < nearest) {
                    nearest = d;
                    best = i;
                }
            }
        }
        return best;
    }
    double angleAt(const QPoint& p) const { return std::atan2(-(p.y() - centre.y()), p.x() - centre.x()) * 180 / kPi; }
    // Where the mouse's line of sight meets a plane.
    std::optional<QVector3D> onPlane(const QPoint& p, const QVector3D& point, const QVector3D& normal) const
    {
        const QPointF q = toPicture(p);
        const float nx = float(q.x() / size3d.width() * 2 - 1), ny = float(1 - q.y() / size3d.height() * 2);
        const QMatrix4x4 inv = seen.viewProj.inverted();
        const QVector4D a = inv * QVector4D(nx, ny, -1, 1), b = inv * QVector4D(nx, ny, 1, 1);
        const QVector3D from = a.toVector3D() / a.w(), to = b.toVector3D() / b.w(), dir = (to - from).normalized();
        const float d = QVector3D::dotProduct(dir, normal);
        if (std::abs(d) < 1e-5f)
            return std::nullopt;
        const float t = QVector3D::dotProduct(point - from, normal) / d;
        if (t < 0)
            return std::nullopt;
        return from + dir * t;
    }

    void mousePress(QMouseEvent* e)
    {
        last = pressed = e->pos();
        if (e->button() == Qt::LeftButton && selected >= 0 && selected < int(seen.frames.size())) {
            if (const int a = arrowAt(e->pos()); a >= 0 && tool != MoveTool) {
                const QVector3D at = seen.frames[size_t(selected)].map(QVector3D());
                centre = toView(onPicture(at).value_or(QPointF()));
                remembered = false;
                const QJsonObject now = objectNow(selected);
                if (tool == TurnTool) { // (round the ring: the angle round the object's middle on the screen)
                    dragKey = QStringList{QStringLiteral("rx"), QStringLiteral("ry"), QStringLiteral("rz")}[a];
                    turnSign = QVector3D::dotProduct(turnAxes()[size_t(a)], seen.eye - at) >= 0 ? 1 : -1;
                    lastAngle = angleAt(e->pos());
                    turned = 0;
                    drag = Ring;
                } else if (a == 3) {
                    dragKey = QStringLiteral("scale");
                    drag = Grow;
                } else { // (along the handle on the screen: its length again doubles the size)
                    dragKey = QStringList{QStringLiteral("sx"), QStringLiteral("sy"), QStringLiteral("sz")}[a];
                    const QPointF tip = toView(view->handles[size_t(a)].line.last()) - centre;
                    handleLength = std::max(8.0, std::hypot(tip.x(), tip.y()));
                    handleDir = tip / handleLength;
                    drag = Stretch;
                }
                startValue = now.value(dragKey).toDouble(fallback(dragKey).toDouble());
                return;
            }
            if (const int a = arrowAt(e->pos()); a >= 0) { // (along one axis: on the plane through it that faces us most)
                axis = QVector3D(a == 0, a == 1, a == 2);
                startWorld = seen.frames[size_t(selected)].map(QVector3D());
                const int p = indexOf(object(selected).value(QLatin1String("parent")).toString());
                parentFrame = p >= 0 && p < int(seen.frames.size()) ? seen.frames[size_t(p)] : QMatrix4x4();
                const QVector3D look = (startWorld - seen.eye).normalized();
                planeNormal = look - axis * QVector3D::dotProduct(look, axis);
                if (planeNormal.lengthSquared() < 1e-6f) // (looking straight down the arrow)
                    return;
                planeNormal.normalize();
                const auto hit = onPlane(e->pos(), startWorld, planeNormal);
                hit0 = hit ? *hit : startWorld;
                remembered = false;
                drag = Axis;
                return;
            }
        }
        if (e->button() == Qt::LeftButton) {
            const int k = pick(e->pos());
            select(k);
            if (k < 0 || k >= int(seen.frames.size()))
                return;
            drag = (e->modifiers() & Qt::ShiftModifier) ? Lift : (e->modifiers() & Qt::ControlModifier) ? Turn : Move;
            startWorld = seen.frames[size_t(k)].map(QVector3D());
            const int p = indexOf(object(k).value(QLatin1String("parent")).toString());
            parentFrame = p >= 0 && p < int(seen.frames.size()) ? seen.frames[size_t(p)] : QMatrix4x4();
            QVector3D side = startWorld - seen.eye;
            side.setY(0);
            planeNormal = drag == Lift ? (side.lengthSquared() > 1e-6f ? side.normalized() : QVector3D(0, 0, 1)) : QVector3D(0, 1, 0);
            const auto hit = onPlane(e->pos(), startWorld, planeNormal);
            hit0 = hit ? *hit : startWorld;
            startRy = motion::evaluate(object(k).value(QLatin1String("ry")), time, scene).toDouble(0);
            remembered = false;
        } else if (e->button() == Qt::RightButton)
            drag = (e->modifiers() & Qt::ShiftModifier) ? Pan : Orbit;
        else if (e->button() == Qt::MiddleButton)
            drag = Pan;
    }
    void mouseMove(QMouseEvent* e)
    {
        const QPoint d = e->pos() - last;
        last = e->pos();
        if (drag == None) {
            if (const int h = e->buttons() == Qt::NoButton ? arrowAt(e->pos()) : -1; h != view->hot) {
                view->hot = h;
                view->update();
            }
            return;
        }
        if ((drag == Orbit || drag == Pan) && sceneCamera->isChecked()) {
            status->setText(tr("Untick \"Look through the scene's camera\" to move the view."));
            return;
        }
        if (drag == Orbit) {
            yaw -= d.x() * 0.4f;
            pitch = std::clamp(pitch + d.y() * 0.4f, -89.0f, 89.0f);
            draw();
        } else if (drag == Pan) {
            const QVector3D forward = (target - eye()).normalized();
            const QVector3D right = QVector3D::crossProduct(forward, {0, 1, 0}).normalized(), up = QVector3D::crossProduct(right, forward);
            target += (-right * float(d.x()) + up * float(d.y())) * dist * 0.0018f;
            draw();
        } else if (drag != None && selected >= 0) {
            if (!remembered) {
                remember();
                remembered = true;
            }
            const bool snapped = snap->isChecked();
            auto turnTo = [&](double v) { return snapped ? std::round(v / 15) * 15 : tidy(v); };
            auto sizeTo = [&](double v) { return snapped ? std::max(0.1, std::round(v * 10) / 10) : tidy(std::max(0.01, v)); };
            const QPointF from = QPointF(e->pos() - pressed);
            if (drag == Turn)
                setProp(selected, QStringLiteral("ry"), turnTo(startRy + (e->pos().x() - pressed.x()) * 0.5));
            else if (drag == Ring) {
                const double a = angleAt(e->pos());
                turned += std::remainder(a - lastAngle, 360.0);
                lastAngle = a;
                setProp(selected, dragKey, turnTo(startValue + turnSign * turned));
            } else if (drag == Stretch)
                setProp(selected, dragKey, sizeTo(startValue * (1 + QPointF::dotProduct(from, handleDir) / handleLength)));
            else if (drag == Grow)
                setProp(selected, dragKey, sizeTo(startValue * (1 + (from.x() - from.y()) / 150)));
            else if (const auto hit = onPlane(e->pos(), startWorld, planeNormal)) {
                QVector3D move = *hit - hit0;
                if (drag == Lift)
                    move = {0, move.y(), 0};
                else if (drag == Axis)
                    move = axis * QVector3D::dotProduct(move, axis);
                const QVector3D local = parentFrame.inverted().map(startWorld + move);
                auto place = [&](float v) { return snapped ? std::round(v * 4) / 4 : tidy(v); };
                setProp(selected, QStringLiteral("x"), place(local.x()));
                setProp(selected, QStringLiteral("y"), place(local.y()));
                setProp(selected, QStringLiteral("z"), place(local.z()));
            }
            draw();
            fillProps();
        }
    }

    // ---- The lists and fields ----
    void select(int k)
    {
        selected = k >= 0 && k < objects().size() ? k : -1;
        fillList();
        fillProps();
        draw();
    }
    void refresh()
    {
        if (selected >= objects().size())
            selected = int(objects().size()) - 1;
        timeLabel->setText(tr("%1 s").arg(time, 0, 'f', 2));
        fillList();
        fillProps();
        draw();
        showLimits();
    }
    // How much of the limits the scene uses, coloured as it nears them.
    void showLimits()
    {
        const QJsonArray all = worldNow().value(QLatin1String("objects")).toArray();
        qint64 drawn = 0;
        for (const QJsonValue o : all)
            drawn += retro3d::triangles(o.toObject());
        const double mb = QJsonDocument(layer).toJson(QJsonDocument::Compact).size() / (1024.0 * 1024.0);
        const QLocale here;
        auto part = [](const QString& name, double used, double most, const QString& shown) {
            const double r = used / most;
            const char* c = r > 1 ? "#ff5a5a" : r > 0.9 ? "#ff8c3c" : r > 0.75 ? "#e8c040" : "#8ad08a";
            return QStringLiteral("%1 <b style=\"color:%2\">%3</b>").arg(name, QLatin1String(c), shown);
        };
        limits->setText(part(tr("Objects"), all.size(), retro3d::kMaxObjects, QStringLiteral("%1 / %2").arg(here.toString(all.size()), here.toString(retro3d::kMaxObjects))) +
                        QStringLiteral("&nbsp;&nbsp;&nbsp;") +
                        part(tr("Triangles"), double(drawn), retro3d::kMaxTriangles,
                             QStringLiteral("%1 / %2").arg(here.toString(drawn), here.toString(retro3d::kMaxTriangles))) +
                        QStringLiteral("&nbsp;&nbsp;&nbsp;") + part(tr("Size"), mb, 4, tr("%1 / 4 MB").arg(mb, 0, 'f', 2)));
    }
    void fillList()
    {
        filling = true;
        list->clear();
        const QJsonArray all = objects();
        for (int i = 0; i < all.size(); ++i) {
            int depth = 0;
            for (int p = indexOf(all[i].toObject().value(QLatin1String("parent")).toString()); p >= 0 && depth < 16;
                 p = indexOf(object(p).value(QLatin1String("parent")).toString()))
                ++depth;
            const QJsonObject o = all[i].toObject();
            list->addItem(QString(depth * 3, QLatin1Char(' ')) + o.value(QLatin1String("id")).toString() + QStringLiteral("   ") +
                          o.value(QLatin1String("shape")).toString(QStringLiteral("cube")));
        }
        list->setCurrentRow(selected);
        filling = false;
    }
    void fillProps()
    {
        filling = true;
        const QJsonObject now = worldNow();
        const QString st = now.value(QLatin1String("style")).toString(QStringLiteral("ps1"));
        style->setCurrentText(st == QLatin1String("n64") || st == QLatin1String("hd") ? st : QStringLiteral("ps1"));
        resolution->setValue(now.value(QLatin1String("resolution")).toInt(240));
        auto paint = [](QPushButton* b, const QColor& c, const QString& none) {
            b->setText(c.alpha() == 0 ? none : c.name());
            b->setStyleSheet(c.alpha() == 0 ? QString()
                                            : QStringLiteral("background:%1; color:%2").arg(c.name(), c.lightness() > 128 ? QStringLiteral("#000") : QStringLiteral("#fff")));
        };
        paint(backgroundButton, QColor(now.value(QLatin1String("background")).toString(QStringLiteral("#00000000"))), tr("see-through"));
        // (the scene as drawn: its biome's settings where it doesn't give its own)
        const QJsonObject full = retro3d::withBiomeFilled(now);
        const bool biome = now.value(QLatin1String("biome")).isString();
        biomeBox->setCurrentIndex(std::max(0, biomeBox->findText(now.value(QLatin1String("biome")).toString())));
        const QJsonObject sky = full.value(QLatin1String("sky")).toObject();
        skyOn->setChecked(!sky.isEmpty());
        skyOn->setEnabled(!biome);
        skyOn->setToolTip(biome ? tr("The biome's sky") : QString());
        for (QWidget* w : std::initializer_list<QWidget*>{skyTop, skyHorizon, sunButton, stars})
            w->setEnabled(!sky.isEmpty());
        paint(skyTop, QColor(sky.value(QLatin1String("top")).toString(QStringLiteral("#4a70b8"))), {});
        paint(skyHorizon, QColor(sky.value(QLatin1String("horizon")).toString(QStringLiteral("#d8e4f0"))), {});
        const QColor sun(sky.value(QLatin1String("sun")).toString());
        paint(sunButton, sun.isValid() ? sun : QColor(Qt::transparent), tr("none"));
        stars->setValue(sky.value(QLatin1String("stars")).toInt(0));
        const QJsonValue weatherValue = full.value(QLatin1String("weather"));
        const QJsonObject weather = weatherValue.isString() ? QJsonObject{{QStringLiteral("type"), weatherValue}} : weatherValue.toObject();
        const QString weatherType = weather.value(QLatin1String("type")).toString();
        weatherBox->setCurrentIndex(now.contains(QLatin1String("weather")) ? std::max(0, weatherBox->findData(weatherType)) : 0);
        weatherBox->setItemText(0, biome && !weatherType.isEmpty() ? tr("(the biome's: %1)").arg(weatherType) : tr("(none)"));
        const bool falling = !weatherType.isEmpty() && weatherType != QLatin1String("none");
        weatherAmount->setEnabled(falling);
        weatherWind->setEnabled(falling);
        weatherAmount->setValue(weather.value(QLatin1String("amount")).toDouble(0.5));
        weatherWind->setValue(weather.contains(QLatin1String("wind")) ? weather.value(QLatin1String("wind")).toDouble() : weatherWind->minimum());
        const bool ground = full.value(QLatin1String("ground_plane")).toBool(false);
        groundOn->setChecked(ground);
        for (QWidget* w : std::initializer_list<QWidget*>{ground1, ground2, groundMirror})
            w->setEnabled(ground);
        paint(ground1, QColor(full.value(QLatin1String("ground_color")).toString(QStringLiteral("#5c9a3a"))), {});
        paint(ground2, QColor(full.value(QLatin1String("ground_color2")).toString(QStringLiteral("#538e34"))), {});
        groundMirror->setValue(full.value(QLatin1String("ground_mirror")).toDouble(0));
        groundHeight->setValue(now.value(QLatin1String("ground")).toDouble(0));
        shadowOpacity->setValue(now.value(QLatin1String("shadow_opacity")).toDouble(0.5));
        corruptModels->setValue(now.value(QLatin1String("corrupt_models")).toDouble(0));
        const QJsonObject fogNow = full.value(QLatin1String("fog")).toObject();
        paint(fogButton, QColor(fogNow.value(QLatin1String("color")).toString(QStringLiteral("#000000"))), {});
        fogNear->setValue(fogNow.value(QLatin1String("near")).toDouble(10));
        fogFar->setValue(fogNow.value(QLatin1String("far")).toDouble(0));
        ambient->setValue(full.value(QLatin1String("light")).toObject().value(QLatin1String("ambient")).toDouble(0.35));
        cameraRoll->setValue(now.value(QLatin1String("camera")).toObject().value(QLatin1String("roll")).toDouble(0));
        lensBox->setValue(int(std::lround(fovToLens(now.value(QLatin1String("camera")).toObject().value(QLatin1String("fov")).toDouble(60)))));
        {
            const QString was = shoulderBox->currentData().toString();
            shoulderBox->clear();
            for (const QJsonValue v : objects()) // (people and things standing on their own, not their parts or floors)
                if (const QJsonObject o = v.toObject(); o.value(QLatin1String("parent")).toString().isEmpty() &&
                                                        o.value(QLatin1String("shape")).toString() != QLatin1String("plane") && !handleOnly(o))
                    shoulderBox->addItem(o.value(QLatin1String("id")).toString(), o.value(QLatin1String("id")).toString());
            shoulderBox->setCurrentIndex(std::max(0, shoulderBox->findData(was)));
        }
        const QJsonObject focusNow = now.value(QLatin1String("focus")).toObject();
        focusOn->clear();
        focusOn->addItem(tr("(a distance)"), QString());
        for (const QJsonValue& v : objects())
            if (const QString id = v.toObject().value(QLatin1String("id")).toString(); !id.isEmpty())
                focusOn->addItem(id, id);
        focusOn->setCurrentIndex(std::max(0, focusOn->findData(focusNow.value(QLatin1String("target")).toString())));
        focusDistance->setValue(focusNow.value(QLatin1String("distance")).toDouble(5));
        focusDistance->setEnabled(focusOn->currentIndex() == 0);
        focusRange->setValue(focusNow.value(QLatin1String("range")).toDouble(1));
        focusBlur->setValue(focusNow.value(QLatin1String("blur")).toDouble(0));
        props->setEnabled(selected >= 0);
        if (selected >= 0) {
            const QJsonObject raw = object(selected), o = now.value(QLatin1String("objects")).toArray().at(selected).toObject();
            const QString shape = o.value(QLatin1String("shape")).toString(QStringLiteral("cube"));
            idEdit->setText(raw.value(QLatin1String("id")).toString());
            shapeBox->setCurrentText(shape);
            parentBox->clear();
            parentBox->addItem(tr("(none)"), QString());
            const QJsonArray all = objects();
            for (int i = 0; i < all.size(); ++i)
                if (!under(i, selected))
                    parentBox->addItem(all[i].toObject().value(QLatin1String("id")).toString(), all[i].toObject().value(QLatin1String("id")).toString());
            parentBox->setCurrentIndex(std::max(0, parentBox->findData(raw.value(QLatin1String("parent")).toString())));
            boneBox->clear();
            boneBox->addItem(tr("(none: the whole model)"), QString());
            const QJsonObject parentObject = object(indexOf(raw.value(QLatin1String("parent")).toString()));
            const auto parentModel = parentObject.value(QLatin1String("shape")).toString() == QLatin1String("model")
                                         ? model3d::load(parentObject.value(QLatin1String("model")).toString())
                                         : nullptr;
            for (int i = 0; parentModel && i < parentModel->nodes.size(); ++i)
                if (!parentModel->nodes[i].isEmpty() && boneBox->findData(parentModel->nodes[i]) < 0)
                    boneBox->addItem(parentModel->nodes[i], parentModel->nodes[i]);
            boneBox->setCurrentIndex(std::max(0, boneBox->findData(raw.value(QLatin1String("bone")).toString())));
            boneBox->setEnabled(boneBox->count() > 1);
            for (Field& f : fields) {
                const QJsonValue r = raw.value(f.key);
                f.box->setValue(isBound(r) ? r.toObject().value(QLatin1String("base")).toDouble() : o.value(f.key).toDouble(f.fallback));
                f.label->setText(isBound(r) ? QStringLiteral("♪ ") + f.name : isKeyed(r) ? QStringLiteral("◆ ") + f.name : f.name);
                f.label->setToolTip(isBound(r) ? tr("Follows the music (%1): this is its resting value, it goes %2 more on each hit.")
                                                     .arg(r.toObject().value(QLatin1String("audio")).toString())
                                                     .arg(r.toObject().value(QLatin1String("amount")).toDouble(1))
                                               : QString());
            }
            const QColor c(o.value(QLatin1String("color")).toString(QStringLiteral("#c0c0c0")));
            colorButton->setText(c.name());
            colorButton->setStyleSheet(QStringLiteral("background:%1; color:%2").arg(c.name(), c.lightness() > 128 ? QStringLiteral("#000") : QStringLiteral("#fff")));
            textureEdit->setText(raw.value(QLatin1String("texture")).toString());
            modelEdit->setText(raw.value(QLatin1String("model")).toString());
            animationBox->clear();
            animationBox->addItem(tr("(standing still)"), -1);
            const auto model = shape == QLatin1String("model") ? model3d::load(raw.value(QLatin1String("model")).toString()) : nullptr;
            for (int i = 0; model && i < model->animations.size(); ++i)
                animationBox->addItem(model->animations[i], i);
            const QJsonValue anim = o.value(QLatin1String("animation"));
            const int which = anim.isString() && model ? int(model->animations.indexOf(anim.toString())) : anim.toInt(0);
            animationBox->setCurrentIndex(std::max(0, animationBox->findData(which)));
            animationBox->setEnabled(model && !model->animations.isEmpty());
            const QString part = posePart->currentData().toString();
            posePart->clear();
            for (int i = 0; model && i < model->nodes.size(); ++i)
                if (!model->nodes[i].isEmpty() && posePart->findData(model->nodes[i]) < 0)
                    posePart->addItem(model->nodes[i], model->nodes[i]);
            posePart->setCurrentIndex(std::max(0, posePart->findData(part)));
            const QJsonObject turnNow = o.value(QLatin1String("pose")).toObject().value(posePart->currentData().toString()).toObject(),
                              turnRaw = raw.value(QLatin1String("pose")).toObject().value(posePart->currentData().toString()).toObject();
            for (int a = 0; a < 3; ++a) {
                const QString turnKey = QStringLiteral("r") + QChar("xyz"[a]);
                poseTurn[a]->setValue(turnNow.value(turnKey).toDouble(0));
                poseTurn[a]->setPrefix((isKeyed(turnRaw.value(turnKey)) ? QStringLiteral("◆ ") : QString()) + QChar("XYZ"[a]) + QStringLiteral(" "));
                poseTurn[a]->setEnabled(posePart->count() > 0);
            }
            posePart->setEnabled(posePart->count() > 0);
            segments->setValue(raw.value(QLatin1String("segments")).toInt(0));
            const QJsonValue shadow = raw.value(QLatin1String("shadow"));
            shadowBox->setCurrentIndex(shadow.toString() == QLatin1String("cast") ? 2 : shadow.toBool(false) || shadow.toString() == QLatin1String("blob") ? 1 : 0);
            const bool lamp = shape == QLatin1String("light");
            for (QWidget* w : lampRows)
                form->setRowVisible(w, lamp);
            lightKind->setCurrentIndex(o.value(QLatin1String("kind")).toString() == QLatin1String("spot") ? 1 : 0);
            aimBox->clear();
            aimBox->addItem(tr("(down, as it's turned)"), QString());
            for (int i = 0; i < all.size(); ++i)
                if (i != selected)
                    aimBox->addItem(all[i].toObject().value(QLatin1String("id")).toString(), all[i].toObject().value(QLatin1String("id")).toString());
            aimBox->setCurrentIndex(std::max(0, aimBox->findData(raw.value(QLatin1String("target")).toString())));
            aimBox->setEnabled(lightKind->currentIndex() == 1);
            for (const auto& [key, box] : flags) {
                const bool fallback = key == QLatin1String("visible") || key == QLatin1String("mouth") || (shape == QLatin1String("sprite") && (key == QLatin1String("unlit") || key == QLatin1String("double_sided")));
                box->setChecked(o.value(key).toBool(fallback));
            }
        }
        filling = false;
    }
};

} // namespace

QJsonObject editScene3d(QWidget* parent, const QJsonObject& layer, const QJsonObject& scene, double duration, double time, bool* changed)
{
    Editor editor(parent, layer, scene, duration, time);
    const bool ok = editor.exec() == QDialog::Accepted && editor.layer != layer && retro3d::check(editor.layer).isEmpty();
    if (changed)
        *changed = ok;
    return ok ? editor.layer : layer;
}
