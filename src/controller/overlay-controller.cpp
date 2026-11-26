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
	// Ten times a second while an auto out is armed: the countdown in the panel and the out on time.
	// Edits are saved once the operator pauses, not at every key.
	saveLater_.setSingleShot(true);
	saveLater_.setInterval(1000);
	connect(&saveLater_, &QTimer::timeout, this, &OverlayController::configurationChanged);
	tick_.setInterval(100);
	connect(&tick_, &QTimer::timeout, this, [this] {
		apply(channel_.tick(now()));
		Q_EMIT stateChanged();
	});
}

void OverlayController::loadProject(const Project &project)
{
	project_ = project;
	channel_.reset();
	selected_ = project_.rundown.isEmpty() ? -1 : 0;
	updateTimer();
	Q_EMIT stateChanged();
}

void OverlayController::select(int index)
{
	if (project_.rundown.isEmpty()) {
		selected_ = -1;
	} else {
		selected_ = qBound(0, index, int(project_.rundown.size()) - 1);
	}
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

void OverlayController::cue()
{
	if (selected_ < 0 || selected_ >= project_.rundown.size())
		return;
	apply(channel_.cue(cueFor(project_.rundown[selected_])));
}

void OverlayController::take()
{
	if (!channel_.hasReady())
		cue();
	apply(channel_.take(now()));
}

void OverlayController::continueStep()
{
	apply(channel_.next(now()));
}

void OverlayController::clear()
{
	apply(channel_.clear());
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

void OverlayController::edited()
{
	// What is ready is prepared again from the edited project: its look, and its number of steps
	// and auto out. What is on air changes only at the next TAKE.
	if (channel_.hasReady()) {
		if (const auto *item = project_.item(channel_.readyItem()))
			apply(channel_.cue(cueFor(*item)));
	}
	Q_EMIT projectEdited();
	Q_EMIT stateChanged();
	saveLater_.start();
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
	project_ = project;
	if (selected_ >= project_.rundown.size())
		selected_ = project_.rundown.isEmpty() ? -1 : int(project_.rundown.size()) - 1;
	edited();
}

bool OverlayController::importCsv(const QString &path, QString *error)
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
	const QString source = QFileInfo(path).absoluteFilePath();
	DataList previous;
	int index = -1;
	for (int i = 0; i < project_.lists.size(); ++i)
		if (project_.lists[i].sourcePath == source)
			index = i;
	if (index >= 0)
		previous = project_.lists[index];
	DataList list = csv::toList(read, previous);
	list.sourcePath = source;
	if (list.name.isEmpty())
		list.name = QFileInfo(path).completeBaseName();
	if (index >= 0)
		project_.lists[index] = list;
	else
		project_.lists.append(list);

	// Rows not in the rundown yet are added at its end, in the file's order.
	QSet<QString> present;
	for (const auto &item : project_.rundown)
		if (item.listId == list.id)
			present.insert(item.rowId);
	const QString templateId = project_.templates.isEmpty() ? QString() : project_.templates.first().id;
	const QString channelId = project_.channels.isEmpty() ? QString() : project_.channels.first().id;
	for (const auto &row : list.rows) {
		if (present.contains(row.id))
			continue;
		RundownItem item;
		item.id = newId();
		item.templateId = templateId;
		item.channelId = channelId;
		item.listId = list.id;
		item.rowId = row.id;
		project_.rundown.append(item);
	}
	if (selected_ < 0 && !project_.rundown.isEmpty())
		selected_ = 0;
	blog(LOG_INFO, "[quick-overlay] list '%s': %d rows, %d columns, separator '%s'", list.name.toUtf8().constData(),
	     int(list.rows.size()), int(list.columns.size()),
	     read.separator == QLatin1Char('\t') ? "tab" : QString(read.separator).toUtf8().constData());
	Q_EMIT configurationChanged();
	Q_EMIT stateChanged();
	return true;
}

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
