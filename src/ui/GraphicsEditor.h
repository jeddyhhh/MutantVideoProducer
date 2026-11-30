#pragma once
class QWidget;
class Project;
// Modal composition; Apply commits one undoable edit, Cancel preserves the
// event.
void composeGraphics(QWidget *parent, Project *project, int eventId);
// The same composer on scene data that isn't a timeline event (a Live layer's graphics): true when applied, with the
// edited (validated) scene in *data.
bool composeGraphicsData(QWidget *parent, Project *project, class QJsonObject *data, bool animation, double seconds = 10);
void chooseWaveformAudio(QWidget *parent, Project *project, int eventId);
