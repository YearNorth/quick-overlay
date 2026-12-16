// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 YearNorth
// Runs the show on the Qt thread: the project, the rundown cursor, the channel and its auto out.
// The panel, the editors and the hotkeys all call it, so every command does the same thing from
// wherever it comes. The channel's actions go to the renderer through `channelActions`.
//
// The operator's flow: the selected rundown item is always the one ready for TAKE (it is prepared
// as soon as it is selected); TAKE puts it on air and moves the selection to the next item, which
// is prepared in turn; Continue moves the title on air to its next step and, after the last one,
// takes it out; Clear takes it out at once. The title on air is never ready: TAKE on it does
// nothing, so it never restarts its animation.
#pragma once

#include "model/channel-state.hpp"
#include "model/csv.hpp"
#include "model/project.hpp"

#include <QElapsedTimer>
#include <QObject>
#include <QTimer>

#include <atomic>
#include <memory>
#include <thread>
#include <vector>

namespace quickoverlay {

class OverlayController : public QObject {
	Q_OBJECT

public:
	explicit OverlayController(QObject *parent = nullptr);

	const Project &project() const { return project_; }
	void loadProject(const Project &project);
	// The outgoing collection is saved and going (CLEANUP): back to the defaults, without saving.
	// OBS does not call the load for a new collection but saves it at once, and it would get the
	// outgoing rundown. A collection with data of its own loads them right after. The channel's
	// transition is not touched here: the collection's transitions are going too.
	void forgetProject();

	const ChannelState &channel() const { return channel_; }
	qint64 now() const { return clock_.elapsed(); }

	// The rundown cursor: what TAKE puts on air. -1 with an empty rundown.
	int selected() const { return selected_; }
	void select(int index);
	void previous();
	void next();

	// TAKE: the selected item goes on air, and the selection moves to the next item. On the title
	// already on air: it is updated where it is (Refresh).
	void take();
	// TAKE on the title on air can update it: its look, theme, data or steps changed since it went
	// on air. Otherwise there is no transition to make, and TAKE is greyed.
	bool canUpdate() const;
	// The panel's TAKE has something to do: a title ready, or the title on air selected and
	// changed since it went on air. The panel's TAKE is enabled by it, and the remote and
	// EasyMatrix TAKE without an id answer by it.
	bool canTake() const;
	// The rundown item on air: the rundown's, or, once removed from the rundown, as it was when
	// it went on air (it stays on air). Null when nothing is on air.
	const RundownItem *onAirItemData() const;
	void continueStep();
	void clear();

	// For EasyMatrix's presets (obs/integration.hpp), by the rundown item's stable id. Prepare
	// makes the item the ready one, as a click in the panel does; TakeItem puts that item on air
	// even if the operator selected another one since (on air already: nothing to do). False when
	// the item is not in the rundown.
	bool prepareItem(const QString &itemId);
	bool takeItem(const QString &itemId);

	// The channel's transition: one of OBS's by name, empty to follow the one chosen in OBS.
	QString transition() const;
	void setTransition(const QString &name);

	// Reads a CSV or an Excel sheet into a list (the same file and sheet again refreshes it,
	// keeping its rows' ids) and adds to the rundown the rows not in it yet, with the first
	// template. False with `error` set.
	bool importFile(const QString &path, const QString &sheet, QString *error);
	// The same from a link (Google Sheets or a CSV on the web): downloaded on a worker thread, the
	// result comes with `listRead`.
	void importLink(const QString &link);
	// Reads the list's file or link again, keeping the ids of the rows that did not change; rows
	// gone leave the rundown. A link answers with `listRead`; a file at once (true: done).
	bool reloadList(const QString &listId, QString *error);
	// Whether the list's source has a header row; read again with the new choice.
	bool setListHeader(const QString &listId, bool header, QString *error);
	// Every {field} the templates use: they tell a header row from a row of data.
	QStringList allFields() const;
	bool isReading() const { return reading_ > 0; }

	// The editors' changes, live: what is ready is prepared again at once, what is on air changes
	// at the next TAKE. Saved with the collection a second after the last change.
	void editTemplate(const OverlayTemplate &tpl); // Replaces the one with its id, or adds it.
	// Refused for the last template; rundown items using it move to the first one left.
	bool removeTemplate(const QString &id);
	void editTheme(const Theme &theme); // Replaces the one with its id, or adds it.
	bool removeTheme(const QString &id);
	void setActiveTheme(const QString &id);
	// Annulla in the editor: the project as it was, without touching what is on air.
	void restoreProject(const Project &project);

	// Lists (the sources behind the rundown). Removing rows or a list removes their items too.
	void editList(const DataList &list); // Replaces the one with its id, or adds it.
	void removeList(const QString &listId);
	void removeRows(const QString &listId, const QStringList &rowIds);
	// Every list read from a file or a link, read again. False with the last error.
	bool reloadAll(QString *error);

	// Rundown.
	void addRundownItem(const RundownItem &item, int at = -1); // -1: after the selection.
	void editRundownItem(const RundownItem &item);
	// The rundown as a table (the Scaletta window): a cell (a correction over the source, kept
	// when it is read again), rows' style and theme, columns.
	// Several rows at once (the selected ones), as one change.
	void setItemsValue(const QStringList &itemIds, const QString &field, const QString &value);
	void setItemsTemplate(const QStringList &itemIds, const QString &templateId);
	void setItemsTheme(const QStringList &itemIds, const QString &themeId);
	void setItemValue(const QString &itemId, const QString &field, const QString &value)
	{
		setItemsValue({itemId}, field, value);
	}
	bool addColumn(const QString &name);
	bool renameColumn(const QString &from, const QString &to);
	bool removeColumn(const QString &field);
	void removeRundownItem(const QString &id);
	void duplicateRundownItem(const QString &id);
	void moveRundownItem(int from, int to);

	// The scene collection: CLEANUP forgets the show, without touching what OBS saves.
	void handleFrontendEvent(int event);
	void shutdown();

Q_SIGNALS:
	void stateChanged();
	// The project changed and should be saved with the collection.
	void configurationChanged();
	// Templates, themes, lists or rundown changed: the editors and the ready instance follow.
	void projectEdited();
	void channelActions(const quickoverlay::Actions &actions);
	// The channel's transition was chosen in the panel: the renderer takes it.
	void transitionChosen();
	// A link was read (or not): `message` says why not, for the operator.
	void listRead(bool ok, const QString &message);

private:
	void apply(const Actions &actions, const char *cause);
	void updateTimer();
	void edited();
	// The selected item ready for TAKE, unless it is the one on air.
	void syncCue();
	// After a change of the rundown: the selection stays on the same item if it is still there.
	void keepSelection(const QString &itemId);
	QString selectedId() const;
	Cue cueFor(const RundownItem &item) const;
	// Puts a list just read into the project: a known one (same id) keeps its ids; rows new in
	// the source go to the end of the rundown, rows gone from it leave it.
	void adopt(const DataList &previous, const csv::ReadResult &read);
	void fetch(const QString &link, const QString &listId);

	Project project_ = Project::defaults();
	ChannelState channel_;
	int selected_ = -1;
	QElapsedTimer clock_;
	QTimer tick_;
	QTimer saveLater_;
	int reading_ = 0;           // Links being downloaded.
	QByteArray onAirSignature_; // How the title on air looked when it went on air.
	RundownItem onAirCopy_;     // The item on air, as it was when it went on air.
	// Which collection's project this is: one more at every load or forget. A link read started
	// for another one is dropped when it ends, not added to this one.
	quint64 generation_ = 0;
	// A download, and whether it ended: an ended one is joined at the next download, the others
	// at shutdown.
	struct Worker {
		std::thread thread;
		std::shared_ptr<std::atomic<bool>> done;
	};
	std::vector<Worker> workers_;
	void joinFinished();
};

} // namespace quickoverlay
