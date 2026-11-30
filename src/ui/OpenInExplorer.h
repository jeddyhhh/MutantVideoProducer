#pragma once
// "Open in Explorer" for a file's right-click menu: a new Explorer window on the folder the file is in, with the file
// selected (or just the folder when the file has gone: Relink Media finds it again).

#include <QAction>
#include <QDesktopServices>
#include <QDir>
#include <QFileInfo>
#include <QMenu>
#include <QProcess>
#include <QUrl>

inline void openInExplorer(const QString& path)
{
#ifdef Q_OS_WIN
    if (QFileInfo(path).isFile())
        QProcess::startDetached(QStringLiteral("explorer.exe"), {QStringLiteral("/select,"), QDir::toNativeSeparators(path)});
    else
        QProcess::startDetached(QStringLiteral("explorer.exe"), {QDir::toNativeSeparators(QFileInfo(path).absolutePath())});
#else
    QDesktopServices::openUrl(QUrl::fromLocalFile(QFileInfo(path).absolutePath()));
#endif
}

// Greyed out when there's no file (a generated event) or its folder has gone.
inline QAction* addOpenInExplorer(QMenu& menu, const QString& path)
{
#ifdef Q_OS_WIN
    const QString label = QObject::tr("Open in Explorer");
#else
    const QString label = QObject::tr("Open Containing Folder");
#endif
    QAction* a = menu.addAction(label, &menu, [path] { openInExplorer(path); });
    a->setEnabled(!path.isEmpty() && QFileInfo(path).absoluteDir().exists());
    return a;
}
