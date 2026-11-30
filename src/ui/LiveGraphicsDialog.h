#pragma once
// The Live tab's graphics for a layer: a generator (text, a title, a lower third, an animated background...) chosen from
// the Media Generators' presets, its name and its settings, with a preview.

#include "core/Generators.h"

#include <QString>
#include <QStringList>

class Project;
class QWidget;

// False: cancelled. `name` and `spec` come in as they are (an empty spec: a new one) and go out as chosen; `taken` are the
// names already used by other graphics and sources (the name must be new). Graphics and animations (scenes) get their
// words, colours and variables as fields, and Compose... opens the full composer on them (`project`: for its audio).
bool editLiveGraphics(QWidget* parent, QString* name, GeneratorSpec* spec, const QStringList& taken, Project* project);
