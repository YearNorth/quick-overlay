// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 YearNorth
#pragma once

#include <QPointer>
#include <QWidget>

class QDialog;
class QLabel;
class QListWidget;
class QPushButton;

namespace quickoverlay {

class OverlayController;
class RundownDialog;
class TemplateEditor;

// The panel puts on air, as EasyMatrix's: what is on air and what is ready, the rundown (dragged to
// reorder; double click or right click opens the Scaletta on that row), and the operator's commands
// from left to right: Precedente, Prossimo, TAKE (Aggiorna on the title on air), Continue, Clear.
// In the header: information, the Scaletta (what and when), the editor (how it looks). No video inside it: as EasyMatrix found, a native view in a dock is not
// reliable in OBS; the preview is in the editor, a window of its own.
class OverlayDock : public QWidget {
	Q_OBJECT

public:
	explicit OverlayDock(OverlayController *controller, QWidget *parent = nullptr);
	// OBS is closing: the editor and its preview go at once, before libobs.
	void shutdown();

private:
	void refresh();
	void rebuildRundown();
	void showAbout();
	void showEditor();
	RundownDialog *showLists(); // The Scaletta window.
	void showRundownMenu(const QPoint &at);
	void editItem(const QString &itemId);
	void newItem();

	QPointer<OverlayController> controller_;
	QPointer<TemplateEditor> editor_;
	QPointer<RundownDialog> lists_;
	QString takeTip_;
	QWidget *dot_ = nullptr;
	QLabel *onAir_ = nullptr;
	QLabel *countdown_ = nullptr;
	QLabel *ready_ = nullptr;
	QListWidget *rundown_ = nullptr;
	QPushButton *previous_ = nullptr;
	QPushButton *next_ = nullptr;
	QPushButton *continue_ = nullptr;
	QPushButton *clear_ = nullptr;
	QPushButton *take_ = nullptr;
	QByteArray shownRundown_; // What the list shows, to rebuild it only when the rundown changes.
};

} // namespace quickoverlay
