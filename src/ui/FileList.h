#pragma once

#include <QDateTime>
#include <QListWidget>

class QHeaderView;
class QToolButton;

// A list of files with a file manager's views: Large, Medium and Small Icons, List, Details (columns: click one to
// sort, drag its edge to resize) and Tiles. Ctrl + mouse wheel steps between them. Project Media, Profile Media, From
// YouTube and From Live are FileLists; each remembers its own view and order (by its object name).
class FileList : public QListWidget {
    Q_OBJECT
public:
    enum class View { LargeIcons, MediumIcons, SmallIcons, List, Details, Tiles };
    enum Column { Name, Type, Length, Resolution, Size, Modified, ColumnCount };
    // What Details, Tiles and sorting know of a file, besides its icon.
    struct FileDetails {
        QString name, type;
        qint64 length = -1; // µs; -1: none (a picture)
        int width = 0, height = 0;
        qint64 size = -1; // bytes; -1: unknown
        QDateTime modified;
    };
    // Items made for a FileList (they sort by its column).
    static QListWidgetItem* newItem(const QIcon& icon, const QString& text);
    static void setDetails(QListWidgetItem* item, const FileDetails& d);

    FileList(View view, Column sort, Qt::SortOrder order, QWidget* parent = nullptr);

    View view() const { return m_view; }
    void setView(View view);
    Column sortColumn() const { return m_sort; }
    Qt::SortOrder sortOrder() const { return m_order; }
    void setSort(Column column, Qt::SortOrder order);
    // Sorts again (after the items or their details changed).
    void resort();
    // "View": the views, Sort by and the order, for the bar over the list.
    QToolButton* createViewButton();

    static QString viewName(View view);
    static QString columnName(Column column);
    static QString lengthText(qint64 us); // 1:05, 1:02:03
    // A file's type: "Video (MP4)", or "MP4 file" when the kind isn't known.
    static QString typeText(const QString& kind, const QString& path);

protected:
    void wheelEvent(QWheelEvent* e) override;
    void showEvent(QShowEvent* e) override;
    void updateGeometries() override;

private:
    void applyView();
    void save() const;

    View m_view;
    Column m_sort;
    Qt::SortOrder m_order;
    bool m_loaded = false;
    QHeaderView* m_header = nullptr;
    friend class FileListDelegate;
};
