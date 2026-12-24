#pragma once

#include <QString>

class QWidget;

// The loading screen shown while the program starts: a banner with the name and version, and a log of what is being
// loaded, each line ticked off with the time it took, over a bar of how far it has got. In the theme's colours.
// Every call does nothing unless show() made it (tests and scripted runs have none).
namespace splash {

void show();
// The next thing loading: the last line is ticked off, this one is shown working.
void step(const QString& what);
// Closes it once `window` is on the screen.
void finish(QWidget* window);

} // namespace splash
