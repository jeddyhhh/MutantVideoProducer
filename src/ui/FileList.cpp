#include "ui/FileList.h"

#include "ui/Theme.h"

#include <QActionGroup>
#include <QApplication>
#include <QCollator>
#include <QHeaderView>
#include <QLocale>
#include <QMenu>
#include <QPainter>
#include <QScrollBar>
#include <QSettings>
#include <QStandardItemModel>
#include <QStyledItemDelegate>
#include <QToolButton>
#include <QWheelEvent>

namespace {

enum Role { NameRole = Qt::UserRole + 20, TypeRole, LengthRole, WidthRole, HeightRole, SizeRole, ModifiedRole };
constexpr int kRowH = 24;

QString nameOf(const QListWidgetItem& it)
{
    const QString name = it.data(NameRole).toString();
    return name.isEmpty() ? it.text().section(QLatin1Char('\n'), 0, 0) : name;
}

// An item that sorts by its list's column (then by name).
class FileItem : public QListWidgetItem {
public:
    using QListWidgetItem::QListWidgetItem;
    bool operator<(const QListWidgetItem& other) const override
    {
        static QCollator collator = [] {
            QCollator c;
            c.setNumericMode(true);
            c.setCaseSensitivity(Qt::CaseInsensitive);
            return c;
        }();
        const int byName = collator.compare(nameOf(*this), nameOf(other));
        const auto* list = qobject_cast<const FileList*>(listWidget());
        auto by = [&](const auto& a, const auto& b) { return a != b ? a < b : byName < 0; };
        switch (list ? list->sortColumn() : FileList::Name) {
        case FileList::Type: {
            const int t = collator.compare(data(TypeRole).toString(), other.data(TypeRole).toString());
            return t ? t < 0 : byName < 0;
        }
        case FileList::Length: return by(data(LengthRole).toLongLong(), other.data(LengthRole).toLongLong());
        case FileList::Resolution:
            return by(data(WidthRole).toLongLong() * data(HeightRole).toLongLong(), other.data(WidthRole).toLongLong() * other.data(HeightRole).toLongLong());
        case FileList::Size: return by(data(SizeRole).toLongLong(), other.data(SizeRole).toLongLong());
        case FileList::Modified: return by(data(ModifiedRole).toDateTime(), other.data(ModifiedRole).toDateTime());
        default: return byName < 0;
        }
    }
};

QString columnText(const QModelIndex& index, int column)
{
    switch (column) {
    case FileList::Type: return index.data(TypeRole).toString();
    case FileList::Length: return FileList::lengthText(index.data(LengthRole).toLongLong());
    case FileList::Resolution:
        return index.data(WidthRole).toInt() > 0 ? QStringLiteral("%1 × %2").arg(index.data(WidthRole).toInt()).arg(index.data(HeightRole).toInt()) : QString();
    case FileList::Size: {
        const qint64 size = index.data(SizeRole).isValid() ? index.data(SizeRole).toLongLong() : -1;
        return size >= 0 ? QLocale().formattedDataSize(size, 1) : QString();
    }
    case FileList::Modified: {
        const QDateTime t = index.data(ModifiedRole).toDateTime();
        return t.isValid() ? QLocale().toString(t, QLocale::ShortFormat) : QString();
    }
    default: {
        const QString name = index.data(NameRole).toString();
        return name.isEmpty() ? index.data(Qt::DisplayRole).toString().section(QLatin1Char('\n'), 0, 0) : name;
    }
    }
}

} // namespace

// Draws the views other than Large and Medium Icons (those are Qt's own): an icon and the name on one line, the
// columns of Details, or a tile with the details beside its picture.
class FileListDelegate : public QStyledItemDelegate {
public:
    explicit FileListDelegate(FileList* list) : QStyledItemDelegate(list), m_list(list) {}

    void paint(QPainter* p, const QStyleOptionViewItem& option, const QModelIndex& index) const override
    {
        const FileList::View view = m_list->view();
        if (view == FileList::View::LargeIcons || view == FileList::View::MediumIcons) {
            QStyledItemDelegate::paint(p, option, index);
            return;
        }
        QStyleOptionViewItem opt(option);
        initStyleOption(&opt, index);
        const QIcon icon = opt.icon;
        opt.text.clear();
        opt.icon = QIcon();
        const QWidget* w = opt.widget;
        (w ? w->style() : QApplication::style())->drawControl(QStyle::CE_ItemViewItem, &opt, p, w); // (background, selection)
        const bool selected = opt.state & QStyle::State_Selected;
        const QVariant brush = index.data(Qt::ForegroundRole);
        const QColor text = selected ? opt.palette.color(QPalette::HighlightedText) : brush.isValid() ? brush.value<QBrush>().color() : opt.palette.color(QPalette::Text);
        const QColor dim = selected ? text : theme::c().dim;
        const QRect r = opt.rect;
        const QFontMetrics fm(opt.font);
        p->save();
        auto line = [&](const QRect& box, const QString& s, const QColor& c, int align = Qt::AlignLeft) {
            p->setPen(c);
            p->drawText(box, Qt::AlignVCenter | align, fm.elidedText(s, Qt::ElideRight, box.width()));
        };
        if (view == FileList::View::Tiles) {
            const QRect pic(r.left() + 4, r.top() + (r.height() - 54) / 2, 96, 54);
            icon.paint(p, pic);
            const int x = pic.right() + 8, h = fm.height();
            const QRect text3(x, r.top() + (r.height() - 3 * h) / 2, r.right() - x - 4, h);
            QFont bold = opt.font;
            bold.setBold(true);
            p->setFont(bold);
            p->setPen(text);
            p->drawText(text3, Qt::AlignVCenter | Qt::AlignLeft, QFontMetrics(bold).elidedText(columnText(index, FileList::Name), Qt::ElideRight, text3.width()));
            p->setFont(opt.font);
            QStringList second, third;
            for (int c : {FileList::Type, FileList::Length})
                if (const QString s = columnText(index, c); !s.isEmpty())
                    second << s;
            for (int c : {FileList::Resolution, FileList::Size})
                if (const QString s = columnText(index, c); !s.isEmpty())
                    third << s;
            line(text3.translated(0, h), second.join(QStringLiteral("  ·  ")), dim);
            line(text3.translated(0, 2 * h), third.join(QStringLiteral("  ·  ")), dim);
        } else if (view == FileList::View::Details) {
            const QHeaderView* header = m_list->m_header;
            for (int c = 0; c < FileList::ColumnCount; ++c) {
                if (header->isSectionHidden(c))
                    continue;
                QRect cell(r.left() + header->sectionPosition(c), r.top(), header->sectionSize(c), r.height());
                if (c == FileList::Name) {
                    icon.paint(p, QRect(cell.left() + 3, r.top() + (r.height() - 18) / 2, 32, 18));
                    cell.setLeft(cell.left() + 40);
                }
                const bool number = c == FileList::Length || c == FileList::Size;
                line(cell.adjusted(4, 0, -6, 0), columnText(index, c), c == FileList::Name ? text : dim, number ? Qt::AlignRight : Qt::AlignLeft);
            }
        } else { // Small Icons, List
            icon.paint(p, QRect(r.left() + 3, r.top() + (r.height() - 18) / 2, 32, 18));
            line(QRect(r.left() + 40, r.top(), r.width() - 44, r.height()), columnText(index, FileList::Name), text);
        }
        p->restore();
    }

    QSize sizeHint(const QStyleOptionViewItem& option, const QModelIndex& index) const override
    {
        switch (m_list->view()) {
        case FileList::View::Details: return {m_list->m_header->length(), std::max(kRowH, option.fontMetrics.height() + 6)};
        case FileList::View::Tiles: return {256, 62};
        case FileList::View::SmallIcons:
        case FileList::View::List: return {200, std::max(kRowH - 2, option.fontMetrics.height() + 4)};
        default: return QStyledItemDelegate::sizeHint(option, index);
        }
    }

private:
    FileList* m_list;
};

QListWidgetItem* FileList::newItem(const QIcon& icon, const QString& text)
{
    return new FileItem(icon, text);
}

void FileList::setDetails(QListWidgetItem* item, const FileDetails& d)
{
    item->setData(NameRole, d.name);
    item->setData(TypeRole, d.type);
    item->setData(LengthRole, d.length);
    item->setData(WidthRole, d.width);
    item->setData(HeightRole, d.height);
    item->setData(SizeRole, d.size);
    item->setData(ModifiedRole, d.modified);
}

FileList::FileList(View view, Column sort, Qt::SortOrder order, QWidget* parent)
    : QListWidget(parent), m_view(view), m_sort(sort), m_order(order)
{
    setItemDelegate(new FileListDelegate(this));
    setUniformItemSizes(true);
    m_header = new QHeaderView(Qt::Horizontal, this);
    m_header->setObjectName(QStringLiteral("fileColumns"));
    auto* model = new QStandardItemModel(0, ColumnCount, m_header);
    for (int c = 0; c < ColumnCount; ++c)
        model->setHorizontalHeaderItem(c, new QStandardItem(columnName(Column(c))));
    m_header->setModel(model);
    m_header->setSectionsClickable(true);
    m_header->setSortIndicatorShown(true);
    m_header->setHighlightSections(false);
    m_header->setStretchLastSection(false);
    m_header->setMinimumSectionSize(40);
    const int widths[ColumnCount] = {220, 90, 60, 90, 72, 120};
    for (int c = 0; c < ColumnCount; ++c)
        m_header->resizeSection(c, widths[c]);
    m_header->hide();
    connect(m_header, &QHeaderView::sectionClicked, this, [this](int c) {
        setSort(Column(c), Column(c) == m_sort && m_order == Qt::AscendingOrder ? Qt::DescendingOrder : Qt::AscendingOrder);
    });
    connect(m_header, &QHeaderView::sectionResized, this, [this] { doItemsLayout(); });
    connect(horizontalScrollBar(), &QScrollBar::valueChanged, m_header, &QHeaderView::setOffset);
    applyView();
}

QString FileList::viewName(View view)
{
    switch (view) {
    case View::LargeIcons: return tr("Large Icons");
    case View::MediumIcons: return tr("Medium Icons");
    case View::SmallIcons: return tr("Small Icons");
    case View::List: return tr("List");
    case View::Details: return tr("Details");
    case View::Tiles: return tr("Tiles");
    }
    return {};
}

QString FileList::columnName(Column column)
{
    switch (column) {
    case Name: return tr("Name");
    case Type: return tr("Type");
    case Length: return tr("Length");
    case Resolution: return tr("Resolution");
    case Size: return tr("Size");
    case Modified: return tr("Date Modified");
    default: return {};
    }
}

QString FileList::lengthText(qint64 us)
{
    if (us < 0)
        return {};
    const qint64 s = (us + 500000) / 1000000;
    return s >= 3600 ? QStringLiteral("%1:%2:%3").arg(s / 3600).arg((s / 60) % 60, 2, 10, QLatin1Char('0')).arg(s % 60, 2, 10, QLatin1Char('0'))
                     : QStringLiteral("%1:%2").arg(s / 60).arg(s % 60, 2, 10, QLatin1Char('0'));
}

QString FileList::typeText(const QString& kind, const QString& path)
{
    const QString suffix = path.section(QLatin1Char('.'), -1).toUpper();
    return kind.isEmpty() ? tr("%1 file").arg(suffix) : QStringLiteral("%1 (%2)").arg(kind, suffix);
}

void FileList::setView(View view)
{
    m_loaded = true;
    if (view == m_view)
        return;
    m_view = view;
    applyView();
    save();
}

void FileList::setSort(Column column, Qt::SortOrder order)
{
    m_loaded = true;
    m_sort = column;
    m_order = order;
    resort();
    save();
}

void FileList::resort()
{
    m_header->setSortIndicator(m_sort, m_order);
    sortItems(m_order);
}

void FileList::applyView()
{
    const bool icons = m_view == View::LargeIcons || m_view == View::MediumIcons;
    // (setViewMode resets the flow, wrapping and movement, and setMovement(Static) switches dragging and dropping off:
    // what the list had is put back, or files can't be dragged out of it)
    const bool drag = dragEnabled(), drops = viewport()->acceptDrops();
    setViewMode(icons ? IconMode : ListMode);
    setMovement(Static);
    setDragEnabled(drag);
    viewport()->setAcceptDrops(drops);
    setResizeMode(Adjust);
    setWordWrap(icons);
    switch (m_view) {
    case View::LargeIcons:
        setIconSize(QSize(160, 90));
        setGridSize(QSize(184, 90 + 52));
        break;
    case View::MediumIcons:
        setIconSize(QSize(112, 63));
        setGridSize(QSize(136, 63 + 52));
        break;
    case View::SmallIcons:
        setIconSize(QSize(32, 18));
        setFlow(LeftToRight);
        setWrapping(true);
        setGridSize(QSize(200, kRowH));
        break;
    case View::List:
        setIconSize(QSize(32, 18));
        setFlow(TopToBottom);
        setWrapping(true);
        setGridSize(QSize(230, kRowH));
        break;
    case View::Details:
        setIconSize(QSize(32, 18));
        setFlow(TopToBottom);
        setWrapping(false);
        setGridSize(QSize());
        break;
    case View::Tiles:
        setIconSize(QSize(96, 54));
        setFlow(LeftToRight);
        setWrapping(true);
        setGridSize(QSize(260, 64));
        break;
    }
    const bool details = m_view == View::Details;
    m_header->setVisible(details);
    setViewportMargins(0, details ? m_header->sizeHint().height() : 0, 0, 0);
    m_header->setSortIndicator(m_sort, m_order);
    doItemsLayout();
    viewport()->update();
}

void FileList::updateGeometries()
{
    QListWidget::updateGeometries();
    if (m_header && m_header->isVisible()) {
        const QRect area = viewport()->geometry();
        const int h = m_header->sizeHint().height();
        m_header->setGeometry(area.left(), area.top() - h, area.width(), h);
        m_header->setOffset(horizontalScrollBar()->value());
    }
}

void FileList::wheelEvent(QWheelEvent* e)
{
    if (!(e->modifiers() & Qt::ControlModifier) || e->angleDelta().y() == 0) {
        QListWidget::wheelEvent(e);
        return;
    }
    // Ctrl + wheel up: bigger (towards Large Icons), down: smaller and on through List, Details and Tiles.
    const int next = std::clamp(int(m_view) + (e->angleDelta().y() > 0 ? -1 : 1), 0, int(View::Tiles));
    setView(View(next));
    e->accept();
}

void FileList::showEvent(QShowEvent* e)
{
    if (!m_loaded && !objectName().isEmpty()) { // (the object name is set after construction)
        m_loaded = true;
        const QSettings s;
        const QString key = QStringLiteral("fileViews/") + objectName();
        m_view = View(std::clamp(s.value(key + QStringLiteral("/view"), int(m_view)).toInt(), 0, int(View::Tiles)));
        m_sort = Column(std::clamp(s.value(key + QStringLiteral("/sort"), int(m_sort)).toInt(), 0, int(ColumnCount) - 1));
        m_order = s.value(key + QStringLiteral("/descending"), m_order == Qt::DescendingOrder).toBool() ? Qt::DescendingOrder : Qt::AscendingOrder;
        applyView();
        resort();
    }
    QListWidget::showEvent(e);
}

void FileList::save() const
{
    if (objectName().isEmpty())
        return;
    QSettings s;
    const QString key = QStringLiteral("fileViews/") + objectName();
    s.setValue(key + QStringLiteral("/view"), int(m_view));
    s.setValue(key + QStringLiteral("/sort"), int(m_sort));
    s.setValue(key + QStringLiteral("/descending"), m_order == Qt::DescendingOrder);
}

QToolButton* FileList::createViewButton()
{
    auto* button = new QToolButton;
    button->setObjectName(QStringLiteral("fileView"));
    button->setText(tr("View"));
    button->setToolTip(tr("How the files are shown, and in what order (Ctrl + mouse wheel over the files: bigger or smaller)"));
    button->setPopupMode(QToolButton::InstantPopup);
    auto* menu = new QMenu(button);
    connect(menu, &QMenu::aboutToShow, this, [this, menu] {
        menu->clear();
        auto* views = new QActionGroup(menu);
        for (int v = 0; v <= int(View::Tiles); ++v) {
            QAction* a = menu->addAction(viewName(View(v)), this, [this, v] { setView(View(v)); });
            a->setCheckable(true);
            a->setChecked(m_view == View(v));
            views->addAction(a);
        }
        menu->addSeparator();
        QMenu* by = menu->addMenu(tr("Sort By"));
        auto* columns = new QActionGroup(by);
        for (int c = 0; c < ColumnCount; ++c) {
            QAction* a = by->addAction(columnName(Column(c)), this, [this, c] { setSort(Column(c), m_order); });
            a->setCheckable(true);
            a->setChecked(m_sort == c);
            columns->addAction(a);
        }
        by->addSeparator();
        auto* orders = new QActionGroup(by);
        for (const Qt::SortOrder o : {Qt::AscendingOrder, Qt::DescendingOrder}) {
            QAction* a = by->addAction(o == Qt::AscendingOrder ? tr("Ascending") : tr("Descending"), this, [this, o] { setSort(m_sort, o); });
            a->setCheckable(true);
            a->setChecked(m_order == o);
            orders->addAction(a);
        }
    });
    button->setMenu(menu);
    return button;
}
