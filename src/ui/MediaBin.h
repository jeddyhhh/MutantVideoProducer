#pragma once

#include "ui/FileList.h"

#include <QHash>
#include <functional>
#include <map>
#include <vector>

class QMimeData;

class Project;
class MediaCache;

// "Project Media" window: imported files, draggable onto the timeline,
// sorted into folders, rated (keys 0-5) and marked in / out, and filtered
// with the bar from createFilterBar() (with the View button: icons, list, details...).
class MediaBin : public FileList {
    Q_OBJECT
public:
    static constexpr const char* kMimeType = "application/x-mvp-media";
    // The media ids a drag from the bin carries, if it came from this project as it is now (a drag from another copy
    // of the program, or from before another project was opened, names media of a different project: none).
    static std::vector<int> draggedIds(const QMimeData* mime, const Project& project);
    static QByteArray dragData(const Project& project, const std::vector<int>& ids); // (what such a drag carries)

    MediaBin(Project* project, MediaCache* cache, QWidget* parent = nullptr);

    QList<int> selectedMediaIds() const;
    // Search, folder and rating filters (MainWindow puts it above the list).
    QWidget* createFilterBar();
    void setFilter(const QString& search, const QString& folder, int minRating);
    void setOriginFilter(const QString& origin);
    void setSharedProfile(bool enabled);
    // The Mark In / Out dialog for a file (a scrubber; I and O set the marks).
    void markInOut(int mediaId);

signals:
    void importRequested(const QStringList& paths);
    void addToTimelineRequested(int mediaId);
    void sharedToTimelineRequested(const QString& path);
    void relinkRequested(int mediaId);
    // Right-click > Create Proxy / Delete Proxy (the selected files).
    void proxyRequested(const QList<int>& mediaIds);
    void proxyDeleteRequested(const QList<int>& mediaIds);

protected:
    QMimeData* mimeData(const QList<QListWidgetItem*>& items) const override;
    QStringList mimeTypes() const override;
    void dragEnterEvent(QDragEnterEvent* e) override;
    void dragMoveEvent(QDragMoveEvent* e) override;
    void dropEvent(QDropEvent* e) override;
    void contextMenuEvent(QContextMenuEvent* e) override;
    void keyPressEvent(QKeyEvent* e) override;
    void paintEvent(QPaintEvent* e) override; // (a hint while it is empty)
    void showEvent(QShowEvent* e) override;

public:
    // Redraws the icons (a proxy was made or deleted: they carry a "P").
    void refreshIcons();

private:
    void rebuild();
    void applyFilter();
    QStringList folders() const;
    // Changes the folder / rating of the selected files.
    void setDetails(const std::function<void(QString& folder, int& rating)>& change);
    // The icon of a profile library file (not in this project): a thumbnail saved on disk, or made on a
    // pool thread (many in parallel) and saved for next time. Null while it is being made.
    QIcon libraryIcon(const QString& path);

    Project* m_project;
    MediaCache* m_cache;
    QString m_search, m_folder; // m_folder empty: all
    QString m_origin;
    bool m_sharedProfile = false;
    bool m_libraryPending = false; // the profile library's files, left out while hidden: listed when it's shown
    std::map<QString, QIcon> m_library;
    // Each file's size (-1: not found) and date, looked up once (the profile library can hold thousands of files on slow
    // drives); looked up again when the list is shown.
    QHash<QString, std::pair<qint64, QDateTime>> m_stat;
    const std::pair<qint64, QDateTime>& stat(const QString& path);
    int m_minRating = 0;
    class QComboBox* m_folderBox = nullptr;
};
