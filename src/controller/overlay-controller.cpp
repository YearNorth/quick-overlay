// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 YearNorth
#include "controller/overlay-controller.hpp"
#include "model/csv.hpp"

#include <obs-frontend-api.h>
#include <obs-module.h>

#include <QFile>
#include <QFileInfo>
#include <QSet>

namespace quickoverlay {

namespace {
const char *slotName(Slot s)
{
	return s == Slot::A ? "A" : s == Slot::B ? "B" : "-";
}

const char *kindName(Action::Kind k)
{
	switch (k) {
	case Action::Prepare:
		return "prepare";
	case Action::TakeIn:
		return "take-in";
	case Action::ShowStep:
		return "step";
	case Action::TakeOut:
		return "take-out";
	}
	return "?";
}
} // namespace

OverlayController::OverlayController(QObject *parent) : QObject(parent)
{
	clock_.start();
	// Edits are saved once the operator pauses, not at every key.
	saveLater_.setSingleShot(true);
	saveLater_.setInterval(1000);
	connect(&saveLater_, &QTimer::timeout, this, &OverlayController::configurationChanged);
	// Ten times a second while an auto out is armed: the countdown in the panel and the out on time.
	tick_.setInterval(100);
	connect(&tick_, &QTimer::timeout, this, [this] {
		const Actions out = channel_.tick(now());
		apply(out);
		if (!out.isEmpty())
			syncCue(); // The title that went out can be taken again.
		Q_EMIT stateChanged();
	});
}

void OverlayController::loadProject(const Project &project)
{
	project_ = project;
	channel_.reset();
	selected_ = project_.rundown.isEmpty() ? -1 : 0;
	updateTimer();
	syncCue();
	Q_EMIT projectEdited();
	Q_EMIT stateChanged();
}

// ---- The operator's commands -------------------------------------------------------------------

QString OverlayController::selectedId() const
{
	return selected_ >= 0 && selected_ < project_.rundown.size() ? project_.rundown[selected_].id : QString();
}

void OverlayController::select(int index)
{
	selected_ = project_.rundown.isEmpty() ? -1 : qBound(0, index, int(project_.rundown.size()) - 1);
	syncCue();
	Q_EMIT stateChanged();
}

void OverlayController::previous()
{
	if (selected_ > 0)
		select(selected_ - 1);
}

void OverlayController::next()
{
	if (selected_ + 1 < project_.rundown.size())
		select(selected_ + 1);
}

Cue OverlayController::cueFor(const RundownItem &item) const
{
	const auto *t = project_.findTemplate(item.templateId);
	return {item.id, t ? t->steps : 1, project_.autoOutFor(item)};
}

void OverlayController::syncCue()
{
	const QString id = selectedId();
	if (id.isEmpty() || id == channel_.onAirItem()) {
		if (channel_.hasReady())
			channel_.uncue();
		return;
	}
	if (channel_.readyItem() != id)
		apply(channel_.cue(cueFor(project_.rundown[selected_])));
}

void OverlayController::take()
{
	const Actions actions = channel_.take(now());
	if (actions.isEmpty())
		return; // Nothing ready: the selection is the title already on air.
	apply(actions);
	// On to the next item, ready for the next TAKE. At the end of the rundown the selection stays
	// on the title on air, and nothing is ready.
	if (selected_ + 1 < project_.rundown.size())
		++selected_;
	syncCue();
	Q_EMIT stateChanged();
}

void OverlayController::continueStep()
{
	apply(channel_.next(now()));
	syncCue();
}

void OverlayController::clear()
{
	apply(channel_.clear());
	syncCue();
}

void OverlayController::apply(const Actions &actions)
{
	if (actions.isEmpty())
		return;
	for (const auto &a : actions) {
		const auto *item = project_.item(a.itemId);
		blog(a.kind == Action::Prepare ? LOG_DEBUG : LOG_INFO, "[quick-overlay] %s %s%s%s step %d: %s",
		     kindName(a.kind), slotName(a.slot), a.from != Slot::None ? " from " : "",
		     a.from != Slot::None ? slotName(a.from) : "", a.step,
		     item ? project_.titleOf(*item).toUtf8().constData() : "?");
	}
	Q_EMIT channelActions(actions);
	updateTimer();
	Q_EMIT stateChanged();
}

void OverlayController::updateTimer()
{
	if (channel_.remainingMs(now()) >= 0) {
		if (!tick_.isActive())
			tick_.start();
	} else {
		tick_.stop();
	}
}

// ---- Edits -------------------------------------------------------------------------------------

void OverlayController::edited()
{
	// What is ready is prepared again from the edited project: its look, its data, its number of
	// steps and auto out. What is on air changes only at the next TAKE.
	if (channel_.hasReady()) {
		if (const auto *item = project_.item(channel_.readyItem()))
			apply(channel_.cue(cueFor(*item)));
		else
			channel_.uncue(); // Its item was removed.
	}
	syncCue();
	Q_EMIT projectEdited();
	Q_EMIT stateChanged();
	saveLater_.start();
}

void OverlayController::keepSelection(const QString &itemId)
{
	selected_ = -1;
	for (int i = 0; i < project_.rundown.size(); ++i)
		if (project_.rundown[i].id == itemId)
			selected_ = i;
	if (selected_ < 0 && !project_.rundown.isEmpty())
		selected_ = 0;
}

void OverlayController::editTemplate(const OverlayTemplate &tpl)
{
	for (auto &t : project_.templates)
		if (t.id == tpl.id) {
			t = tpl;
			edited();
			return;
		}
	project_.templates.append(tpl);
	edited();
}

bool OverlayController::removeTemplate(const QString &id)
{
	if (project_.templates.size() < 2)
		return false;
	for (int i = 0; i < project_.templates.size(); ++i)
		if (project_.templates[i].id == id) {
			project_.templates.removeAt(i);
			for (auto &item : project_.rundown)
				if (item.templateId == id)
					item.templateId = project_.templates.first().id;
			edited();
			return true;
		}
	return false;
}

void OverlayController::editTheme(const Theme &theme)
{
	for (auto &t : project_.themes)
		if (t.id == theme.id) {
			t = theme;
			edited();
			return;
		}
	project_.themes.append(theme);
	edited();
}

bool OverlayController::removeTheme(const QString &id)
{
	if (project_.themes.size() < 2)
		return false;
	for (int i = 0; i < project_.themes.size(); ++i)
		if (project_.themes[i].id == id) {
			project_.themes.removeAt(i);
			if (project_.activeThemeId == id)
				project_.activeThemeId = project_.themes.first().id;
			edited();
			return true;
		}
	return false;
}

void OverlayController::setActiveTheme(const QString &id)
{
	if (!project_.theme(id) || project_.activeThemeId == id)
		return;
	project_.activeThemeId = id;
	edited();
}

void OverlayController::setTransitionMs(int ms)
{
	if (project_.channels.isEmpty() || project_.channels.first().transitionMs == ms)
		return;
	project_.channels.first().transitionMs = qBound(0, ms, 10000);
	edited();
}

void OverlayController::restoreProject(const Project &project)
{
	const QString selected = selectedId();
	project_ = project;
	keepSelection(selected);
	edited();
}

// ---- Lists -------------------------------------------------------------------------------------

void OverlayController::editList(const DataList &list)
{
	for (auto &l : project_.lists)
		if (l.id == list.id) {
			l = list;
			edited();
			return;
		}
	project_.lists.append(list);
	edited();
}

void OverlayController::removeList(const QString &listId)
{
	const QString selected = selectedId();
	project_.removeList(listId);
	keepSelection(selected);
	edited();
}

void OverlayController::removeRows(const QString &listId, const QStringList &rowIds)
{
	const QString selected = selectedId();
	project_.removeRows(listId, rowIds);
	keepSelection(selected);
	edited();
}

void OverlayController::addToRundown(const QString &listId, const QStringList &rowIds)
{
	const auto items = project_.itemsForRows(listId, rowIds);
	if (items.isEmpty())
		return;
	const QString selected = selectedId();
	project_.rundown += items;
	keepSelection(selected.isEmpty() ? items.first().id : selected);
	edited();
}

bool OverlayController::readList(const QString &path, DataList &list, QString *error) const
{
	QFile file(path);
	if (!file.open(QIODevice::ReadOnly)) {
		if (error)
			*error = file.errorString();
		return false;
	}
	const auto read = csv::parse(file.readAll());
	if (!read.ok) {
		if (error)
			*error = read.error;
		return false;
	}
	list = csv::toList(read, list);
	list.sourcePath = QFileInfo(path).absoluteFilePath();
	if (list.name.isEmpty())
		list.name = QFileInfo(path).completeBaseName();
	blog(LOG_INFO, "[quick-overlay] list '%s': %d rows, %d columns, separator '%s'", list.name.toUtf8().constData(),
	     int(list.rows.size()), int(list.columns.size()),
	     read.separator == QLatin1Char('\t') ? "tab" : QString(read.separator).toUtf8().constData());
	return true;
}

bool OverlayController::importCsv(const QString &path, QString *error)
{
	const QString source = QFileInfo(path).absoluteFilePath();
	DataList list;
	for (const auto &l : project_.lists)
		if (l.sourcePath == source)
			list = l; // The same file again: its rows keep their ids.
	if (!readList(path, list, error))
		return false;
	const QString selected = selectedId();
	bool known = false;
	for (auto &l : project_.lists)
		if (l.id == list.id) {
			l = list;
			known = true;
		}
	if (!known)
		project_.lists.append(list);

	// Rows not in the rundown yet are added at its end, in the file's order.
	QSet<QString> present;
	for (const auto &item : project_.rundown)
		if (item.listId == list.id)
			present.insert(item.rowId);
	QStringList missing;
	for (const auto &row : list.rows)
		if (!present.contains(row.id))
			missing.append(row.id);
	const auto items = project_.itemsForRows(list.id, missing);
	project_.rundown += items;
	keepSelection(selected.isEmpty() && !items.isEmpty() ? items.first().id : selected);
	edited();
	return true;
}

bool OverlayController::reloadList(const QString &listId, QString *error)
{
	for (const auto &l : project_.lists)
		if (l.id == listId) {
			if (l.sourcePath.isEmpty()) {
				if (error)
					*error = QStringLiteral("no file");
				return false;
			}
			DataList list = l;
			if (!readList(l.sourcePath, list, error))
				return false;
			// Rows gone from the file take their rundown items with them.
			QStringList gone;
			for (const auto &r : l.rows)
				if (!list.row(r.id))
					gone.append(r.id);
			const QString selected = selectedId();
			project_.removeRows(listId, gone);
			for (auto &x : project_.lists)
				if (x.id == listId)
					x = list;
			keepSelection(selected);
			edited();
			return true;
		}
	return false;
}

// ---- Rundown -----------------------------------------------------------------------------------

void OverlayController::addRundownItem(const RundownItem &item, int at)
{
	const int index = at >= 0 ? qMin(at, int(project_.rundown.size())) : selected_ + 1;
	project_.rundown.insert(qBound(0, index, int(project_.rundown.size())), item);
	keepSelection(item.id);
	edited();
}

void OverlayController::editRundownItem(const RundownItem &item)
{
	for (auto &it : project_.rundown)
		if (it.id == item.id) {
			it = item;
			edited();
			return;
		}
}

void OverlayController::removeRundownItem(const QString &id)
{
	const int index = [&] {
		for (int i = 0; i < project_.rundown.size(); ++i)
			if (project_.rundown[i].id == id)
				return i;
		return -1;
	}();
	if (index < 0)
		return;
	const QString selected = selectedId();
	project_.removeRundownItems({id});
	keepSelection(selected);
	// The removed item was selected: the one that took its place is.
	if (selected == id && !project_.rundown.isEmpty())
		selected_ = qMin(index, int(project_.rundown.size()) - 1);
	edited();
}

void OverlayController::duplicateRundownItem(const QString &id)
{
	for (int i = 0; i < project_.rundown.size(); ++i)
		if (project_.rundown[i].id == id) {
			RundownItem copy = project_.rundown[i];
			copy.id = newId();
			addRundownItem(copy, i + 1);
			return;
		}
}

void OverlayController::moveRundownItem(int from, int to)
{
	const QString selected = selectedId();
	if (!project_.moveRundownItem(from, to))
		return;
	keepSelection(selected);
	edited();
}

// ---- OBS ---------------------------------------------------------------------------------------

void OverlayController::handleFrontendEvent(int event)
{
	// After CHANGING OBS still saves the outgoing collection: forget it only at CLEANUP, as EasyMatrix does.
	if (event == OBS_FRONTEND_EVENT_SCENE_COLLECTION_CLEANUP || event == OBS_FRONTEND_EVENT_EXIT) {
		channel_.reset();
		tick_.stop();
		Q_EMIT stateChanged();
	}
}

void OverlayController::shutdown()
{
	tick_.stop();
	channel_.reset();
}

} // namespace quickoverlay
