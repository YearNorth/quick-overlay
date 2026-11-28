// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 YearNorth
#pragma once

#include <QPointer>
#include <QWidget>

class QComboBox;
class QDialog;
class QLabel;
class QListWidget;
class QPushButton;
class QSpinBox;
class QTimer;

namespace quickoverlay {

class OverlayController;
class OverlayRenderer;
class RundownDialog;
class TakeBar;
class TemplateEditor;

// The panel puts on air, as EasyMatrix's: the rundown, with a red dot on what is on air and an
// orange one on what is ready (dragged to reorder; double click or right click opens the Scaletta
// on that row), and at the bottom the suite's TAKE row: what prepares on the left (Precedente,
// Prossimo, the transition and its duration, which takes the room left), TAKE, Continue, and
// Clear last at the edge, apart. A thin bar under it follows the transition. Top left, the step on
// air and its time; top right, the panel's buttons.
// In the header: information, the Scaletta (what and when), the editor (how it looks). No video inside it: as EasyMatrix found, a native view in a dock is not
// reliable in OBS; the preview is in the editor, a window of its own.
class OverlayDock : public QWidget {
	Q_OBJECT

public:
	explicit OverlayDock(OverlayController *controller, QWidget *parent = nullptr);
	// OBS is closing: the editor and its preview go at once, before libobs.
	void shutdown();
	// The channel's renderer: the transition bar follows it.
	void setRenderer(OverlayRenderer *renderer);
	// OBS's transitions, its chosen one or its duration changed: the transition button follows.
	void refreshTransition();

protected:
	bool eventFilter(QObject *watched, QEvent *event) override;

private:
	void elideTransition();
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
	QLabel *step_ = nullptr;      // The step on air ("1/3"), top left.
	QLabel *countdown_ = nullptr; // Its time ("» 6,5 s"), next to it.
	QListWidget *rundown_ = nullptr;
	QPushButton *previous_ = nullptr;
	QPushButton *next_ = nullptr;
	QPushButton *continue_ = nullptr;
	QPushButton *clear_ = nullptr;
	QPushButton *take_ = nullptr;
	QPushButton *transition_ = nullptr; // "Dissolvenza · 300 ms ▾": the menu of both.
	QString transitionText_;            // Its whole text, shortened to fit.
	QComboBox *transitions_ = nullptr;
	QSpinBox *duration_ = nullptr;
	TakeBar *progress_ = nullptr;
	QTimer *progressTimer_ = nullptr;
	QPointer<OverlayRenderer> renderer_;
	QByteArray shownRundown_; // What the list shows, to rebuild it only when the rundown changes.
};

} // namespace quickoverlay
