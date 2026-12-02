#pragma once

#include <QString>
#include <functional>

class QWidget;

// Tools > Clean Up Disk Space: what Mutant Video Producer keeps on the disk (old AI engines, the AI download cache,
// pre-rendered preview frames, thumbnails, stabilization analysis, proxies, crash reports), each with its size, to
// take away what's ticked. `clearPrerender` empties the preview's own cache (its folder: `prerenderDir`).
void showCleanUp(QWidget* parent, const QString& prerenderDir, const std::function<void()>& clearPrerender);
