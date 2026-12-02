#pragma once

// Context help: the pages of the user guide (docs/, see MainWindow::showHelp)
// that panels and dialogs open with their Help button or Shift+F1.

#include <QCursor>
#include <QString>
#include <QToolButton>
#include <QToolTip>

class QDialogButtonBox;
class QWidget;

namespace help {

// Opens a page of the guide, e.g. "effects.md#masks".
void open(const QString& page);
// The page Shift+F1 opens while `w` (or something inside it) has the focus.
void setPage(QWidget* w, const QString& page);
// The page of the focused widget: the nearest one set on it or a parent (else the contents).
QString pageFor(const QWidget* w);
// A Help button on a dialog's buttons, and Shift+F1 in the dialog, for its page.
void addButton(QDialogButtonBox* box, const QString& page);
// A small "?" in place of a line of instructions: they show when it's pointed at or clicked.
inline QToolButton* hintButton(const QString& text)
{
    auto* b = new QToolButton;
    b->setObjectName(QStringLiteral("hintButton"));
    b->setText(QStringLiteral("?"));
    b->setAutoRaise(true);
    b->setToolTip(text);
    b->setAccessibleName(text);
    QObject::connect(b, &QToolButton::clicked, b, [b, text] { QToolTip::showText(QCursor::pos(), text, b); });
    return b;
}

} // namespace help
