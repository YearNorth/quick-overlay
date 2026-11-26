// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 YearNorth
#pragma once

#include <QPointer>
#include <QWidget>

class QLabel;
class QListWidget;
class QPushButton;

namespace quickoverlay {

class OverlayController;
class TemplateEditor;

// The panel, as EasyMatrix's: what is on air and what is ready, the rundown, and the director's
// commands (Precedente, Prossimo, Anteprima, Continue, Clear, TAKE). No video inside it: as
// EasyMatrix found, a native view in a dock is not reliable in OBS; the preview will be in the
// editor, a window of its own.
class OverlayDock : public QWidget {
	Q_OBJECT

public:
	explicit OverlayDock(OverlayController *controller, QWidget *parent = nullptr);
	// OBS is closing: the editor and its preview go at once, before libobs.
	void shutdown();

private:
	void refresh();
	void rebuildRundown();
	void importCsv();
	void showAbout();
	void showEditor();

	QPointer<OverlayController> controller_;
	QPointer<TemplateEditor> editor_;
	QWidget *dot_ = nullptr;
	QLabel *onAir_ = nullptr;
	QLabel *countdown_ = nullptr;
	QLabel *ready_ = nullptr;
	QListWidget *rundown_ = nullptr;
	QPushButton *previous_ = nullptr;
	QPushButton *next_ = nullptr;
	QPushButton *cue_ = nullptr;
	QPushButton *continue_ = nullptr;
	QPushButton *clear_ = nullptr;
	QPushButton *take_ = nullptr;
	QByteArray shownRundown_; // What the list shows, to rebuild it only when the rundown changes.
};

} // namespace quickoverlay
