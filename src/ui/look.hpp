// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 YearNorth
// The panel's look, from EasyMatrix (as MultiMonitor has it): its own style sheet on the panel and
// its dialogs only (the rest of OBS keeps its theme), and line icons drawn as SVG and recoloured
// on the fly.
#pragma once
#include <QColor>
#include <QIcon>
#include <QString>

class QPushButton;
class QWidget;

namespace quickoverlay::look {

extern const QColor surface;
extern const QColor surfaceHigh;
extern const QColor line;
extern const QColor text;
extern const QColor muted;
extern const QColor accent;
extern const QColor faint;
extern const QColor live;    // Preview green.
extern const QColor onAir;   // Program red: what is on air.
extern const QColor pending; // Orange: what waits for TAKE.

// Applied with setStyleSheet() on the panel and on each dialog it opens.
QString styleSheet();

namespace icon {
extern const char *previous;
extern const char *next;
extern const char *continueStep;
extern const char *clear; // The cross of EasyMatrix.
extern const char *importCsv;
extern const char *info;
extern const char *lists;  // EasyMatrix's list: the lists' editor.
extern const char *editor; // EasyMatrix's layers: the templates' editor.
extern const char *plus;
extern const char *reload;
extern const char *rowAdd;
extern const char *rowRemove;
extern const char *columnAdd;
extern const char *columnRemove;
extern const char *trash;
extern const char *up;
extern const char *down;
} // namespace icon

// Text colour, and a faint version for disabled buttons.
QIcon lineIcon(const char *body);
// Square 26 x 26 icon button, fixed in the style sheet too, so no theme can stretch it.
QPushButton *iconButton(const char *body, const QString &description, const QString &fallbackText);
// Re-reads the style sheet after a property the sheet selects on has changed.
void setStyleProperty(QWidget *widget, const char *name, const QString &value);
// The suite's confirmation, as EasyMatrix's: a warning, the question, the button saying what it
// does ("Delete") and Cancel, which is the default. True when the action is chosen.
bool confirm(QWidget *parent, const QString &title, const QString &question, const QString &action);

} // namespace quickoverlay::look
