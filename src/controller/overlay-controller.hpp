// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 YearNorth
// Runs the show on the Qt thread: the project, the rundown cursor, the channel and its auto out.
// The panel, the hotkeys and (later) the obs-websocket vendor requests all call it, so every
// command does the same thing from wherever it comes.
//
// It does not draw yet: the actions of the channel (Prepare, TakeIn, ShowStep, TakeOut) are emitted
// with `channelActions` and written in the OBS log. The renderer (two private scenes per channel,
// the channel source and its private transition) will receive them.
#pragma once

#include "model/channel-state.hpp"
#include "model/project.hpp"

#include <QElapsedTimer>
#include <QObject>
#include <QTimer>

namespace quickoverlay {

class OverlayController : public QObject {
	Q_OBJECT

public:
	explicit OverlayController(QObject *parent = nullptr);

	const Project &project() const { return project_; }
	void loadProject(const Project &project);

	const ChannelState &channel() const { return channel_; }
	qint64 now() const { return clock_.elapsed(); }

	// The rundown cursor: what Anteprima prepares. -1 with an empty rundown.
	int selected() const { return selected_; }
	void select(int index);
	void previous();
	void next();

	// Anteprima: the selected item into the free instance.
	void cue();
	// TAKE: what is ready goes on air; with nothing ready, the selected item.
	void take();
	void continueStep();
	void clear();

	// Reads a CSV into a list (the same file again refreshes it, keeping its rows' ids) and adds to
	// the rundown the rows not in it yet, with the first template. False with `error` set.
	bool importCsv(const QString &path, QString *error);

	// The editor's changes, live: what is ready is rebuilt at once, what is on air at the next
	// TAKE. Saved with the collection a second after the last change.
	void editTemplate(const OverlayTemplate &tpl); // Replaces the one with its id, or adds it.
	// Refused for the last template; rundown items using it move to the first one left.
	bool removeTemplate(const QString &id);
	void editTheme(const Theme &theme); // Replaces the one with its id, or adds it.
	bool removeTheme(const QString &id);
	void setActiveTheme(const QString &id);
	void setTransitionMs(int ms);
	// Annulla in the editor: the project as it was, without touching what is on air or ready.
	void restoreProject(const Project &project);

	// The scene collection: CLEANUP forgets the show, without touching what OBS saves.
	void handleFrontendEvent(int event);
	void shutdown();

Q_SIGNALS:
	void stateChanged();
	// The project changed and should be saved with the collection.
	void configurationChanged();
	// Templates or themes changed: the preview and the ready instance follow.
	void projectEdited();
	void channelActions(const quickoverlay::Actions &actions);

private:
	void apply(const Actions &actions);
	void updateTimer();
	Cue cueFor(const RundownItem &item) const;

	Project project_ = Project::defaults();
	ChannelState channel_;
	int selected_ = -1;
	QElapsedTimer clock_;
	QTimer tick_;
	QTimer saveLater_;
	void edited();
};

} // namespace quickoverlay
