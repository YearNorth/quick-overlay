// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 YearNorth
#include "controller/overlay-controller.hpp"
#include "model/csv.hpp"
#include "model/sources.hpp"
#include "net/http-get.hpp"

#include <obs-frontend-api.h>
#include <obs-module.h>

#include <QCoreApplication>
#include <QFile>
#include <QFileInfo>
#include <QPointer>
#include <QSet>
#include <QUrl>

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
	case Action::Refresh:
		return "update";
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
		const Actions due = channel_.tick(now());
		apply(due, "time");
		if (!due.isEmpty())
			syncCue(); // A title that went out can be taken again.
		Q_EMIT stateChanged();
	});
}

void OverlayController::loadProject(const Project &project)
{
	++generation_;
	project_ = project;
	// Every row has a theme of its own: a row saved before (or without one) gets the default.
	if (const auto *theme = project_.activeTheme())
		for (auto &it : project_.rundown)
			if (!project_.theme(it.themeId))
				it.themeId = theme->id;
	channel_.reset();
	selected_ = project_.rundown.isEmpty() ? -1 : 0;
	updateTimer();
	syncCue();
	Q_EMIT projectEdited();
	Q_EMIT transitionChosen(); // The collection's own choice of transition.
	Q_EMIT stateChanged();
}

void OverlayController::forgetProject()
{
	saveLater_.stop(); // An edit still to save belongs to the outgoing collection, saved already.
	++generation_;
	project_ = Project::defaults();
	onAirCopy_ = {};
	onAirSignature_.clear();
	channel_.reset();
	tick_.stop();
	selected_ = project_.rundown.isEmpty() ? -1 : 0;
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

bool OverlayController::prepareItem(const QString &itemId)
{
	for (int i = 0; i < project_.rundown.size(); ++i)
		if (project_.rundown[i].id == itemId) {
			if (i != selected_)
				select(i);
			return true;
		}
	return false;
}

bool OverlayController::takeItem(const QString &itemId)
{
	if (!project_.item(itemId))
		return false;
	if (itemId == channel_.onAirItem())
		return true; // On air already: TAKE would only update it, and a preset does not.
	prepareItem(itemId);
	take();
	return true;
}

QString OverlayController::transition() const
{
	return project_.channels.isEmpty() ? QString() : project_.channels.first().transition;
}

void OverlayController::setTransition(const QString &name)
{
	if (project_.channels.isEmpty() || project_.channels.first().transition == name)
		return;
	project_.channels.first().transition = name;
	Q_EMIT transitionChosen();
	Q_EMIT stateChanged();
	saveLater_.start();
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
		apply(channel_.cue(cueFor(project_.rundown[selected_])), "selection");
}

void OverlayController::take()
{
	// TAKE on the title on air: it is updated to how it is now (look, theme, data, steps), at the
	// step it shows, without starting again.
	if (!channel_.hasReady() && !selectedId().isEmpty() && selectedId() == channel_.onAirItem()) {
		if (!canUpdate())
			return; // Nothing changed: no transition to make.
		const auto &item = project_.rundown[selected_];
		onAirCopy_ = item;
		apply(channel_.refresh(cueFor(item), now()), "update");
		onAirSignature_ = project_.renderSignature(item);
		Q_EMIT stateChanged();
		return;
	}
	const QString readyId = channel_.readyItem();
	const Actions actions = channel_.take(now());
	if (actions.isEmpty())
		return;
	if (const auto *item = project_.item(readyId)) {
		onAirSignature_ = project_.renderSignature(*item);
		onAirCopy_ = *item;
	}
	apply(actions, "take");
	// On to the next item, ready for the next TAKE. At the end of the rundown the selection stays
	// on the title on air, and nothing is ready.
	if (selected_ + 1 < project_.rundown.size())
		++selected_;
	syncCue();
	Q_EMIT stateChanged();
}

void OverlayController::continueStep()
{
	apply(channel_.next(now()), "continue");
	syncCue();
}

void OverlayController::clear()
{
	apply(channel_.clear(), "clear");
	syncCue();
}

void OverlayController::apply(const Actions &actions, const char *cause)
{
	if (actions.isEmpty())
		return;
	// The cause in the log (TAKE, Continue, Clear, time, edit): what happened can be told apart.
	for (const auto &a : actions) {
		const auto *item = project_.item(a.itemId);
		blog(a.kind == Action::Prepare ? LOG_DEBUG : LOG_INFO, "[quick-overlay] %s %s%s%s step %d (%s): %s",
		     kindName(a.kind), slotName(a.slot), a.from != Slot::None ? " from " : "",
		     a.from != Slot::None ? slotName(a.from) : "", a.step, cause,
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
			apply(channel_.cue(cueFor(*item)), "edit");
		else
			channel_.uncue(); // Its item was removed.
	}
	// The title on air keeps its look until the next TAKE, but its timing follows at once.
	if (channel_.isOnAir())
		if (const auto *item = project_.item(channel_.onAirItem())) {
			apply(channel_.retime(cueFor(*item), now()), "edit");
			updateTimer();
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
			// Its rows take the default theme.
			for (auto &it : project_.rundown)
				if (it.themeId == id)
					it.themeId = project_.activeThemeId;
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

namespace {
void logRead(const DataList &list, const csv::ReadResult &read)
{
	blog(LOG_INFO, "[quick-overlay] list '%s': %d rows, %d columns", list.name.toUtf8().constData(),
	     int(read.rows.size()), int(read.columns.size()));
}

// Why a link gave no list, in the operator's words.
QString linkError(const QString &error)
{
	return QString::fromUtf8(obs_module_text("Link.Failed")).arg(error);
}
} // namespace

void OverlayController::adopt(const DataList &previous, const csv::ReadResult &read)
{
	DataList list = csv::toList(read, previous);
	logRead(list, read);
	const QString selected = selectedId();
	bool known = false;
	for (const auto &l : project_.lists)
		known = known || l.id == list.id;
	if (known) {
		// Rows gone from the source take their rundown items with them.
		QStringList gone;
		for (const auto &r : previous.rows)
			if (!list.row(r.id))
				gone.append(r.id);
		project_.removeRows(list.id, gone);
		for (auto &l : project_.lists)
			if (l.id == list.id)
				l = list;
	} else {
		project_.lists.append(list);
	}
	// Rows new in the source go to the end of the rundown. A row the operator took out of the
	// rundown stays out: it is not new.
	QStringList fresh;
	for (const auto &row : list.rows)
		if (!previous.row(row.id))
			fresh.append(row.id);
	const auto items = project_.itemsForRows(list.id, fresh);
	project_.rundown += items;
	// The source's other named columns show in the rundown too (a "Room" column, say). Unnamed
	// ones (col1…) fill the templates' fields by position and need no column of their own.
	const QStringList fields = allFields();
	bool named = false;
	for (const auto &c : list.columns)
		named = named || fields.contains(c);
	if (named)
		for (const auto &c : list.columns)
			if (!fields.contains(c) && !project_.extraColumns.contains(c))
				project_.extraColumns.append(c);
	keepSelection(selected.isEmpty() && !items.isEmpty() ? items.first().id : selected);
	edited();
}

bool OverlayController::importFile(const QString &path, const QString &sheet, QString *error)
{
	QFile file(path);
	if (!file.open(QIODevice::ReadOnly)) {
		if (error)
			*error = file.errorString();
		return false;
	}
	const QByteArray data = file.readAll();
	const bool excel = sources::isXlsx(path);
	const QString source = QFileInfo(path).absoluteFilePath();
	DataList list;
	for (const auto &l : project_.lists)
		if (l.sourcePath == source && l.sheet == (excel ? sheet : QString()))
			list = l; // The same file and sheet again: its rows keep their ids.
	auto readWith = [&](bool header) {
		return excel ? sources::readXlsx(data, sheet, header) : csv::parse(data, header);
	};
	// A list read before keeps its choice; a new one: a header if its first row looks like one.
	auto read = readWith(list.id.isEmpty() || list.header);
	if (read.ok && list.id.isEmpty() && !csv::looksLikeHeader(read.columns, allFields())) {
		read = readWith(false);
		list.header = false;
	}
	if (!read.ok) {
		if (error)
			*error = read.error;
		return false;
	}
	if (list.id.isEmpty()) {
		list.id = newId();
		list.name = excel && !sheet.isEmpty()
				    ? QStringLiteral("%1 · %2").arg(QFileInfo(path).completeBaseName(), sheet)
				    : QFileInfo(path).completeBaseName();
	}
	list.sourcePath = source;
	list.sheet = excel ? sheet : QString();
	adopt(list, read);
	return true;
}

void OverlayController::importLink(const QString &link)
{
	QString error;
	if (sources::csvUrl(link, &error).isEmpty()) {
		Q_EMIT listRead(false, linkError(error));
		return;
	}
	fetch(link.trimmed(), QString());
}

void OverlayController::fetch(const QString &link, const QString &listId)
{
	const QString url = sources::csvUrl(link);
	joinFinished();
	++reading_;
	Q_EMIT stateChanged();
	QPointer<OverlayController> self(this);
	const quint64 generation = generation_;
	auto done = std::make_shared<std::atomic<bool>>(false);
	// Joined once ended or at shutdown, so the plugin's code is never unloaded under a download.
	std::thread thread([self, link, url, listId, generation, done] {
		QByteArray body;
		QString error;
		const bool ok = net::get(url, &body, &error);
		QMetaObject::invokeMethod(
			QCoreApplication::instance(),
			[self, link, listId, ok, body, error, generation] {
				if (!self)
					return;
				--self->reading_;
				if (generation != self->generation_) {
					// Started in another collection: its list does not belong here.
					blog(LOG_INFO, "[quick-overlay] link read for another scene collection: dropped");
					Q_EMIT self->stateChanged();
					return;
				}
				QString why = error;
				csv::ReadResult read;
				DataList list;
				for (const auto &l : self->project_.lists)
					if (listId.isEmpty() ? l.sourcePath == link : l.id == listId)
						list = l;
				// Google answers a sheet that is private or does not exist with its sign-in page or
				// with 401/403/404: the operator needs to know how to share it, not the code.
				const bool google = QUrl(link).host() == QLatin1String("docs.google.com");
				if ((ok && sources::looksLikeHtml(body)) ||
				    (!ok && google && error.startsWith(QLatin1String("HTTP 4"))))
					why = QString::fromUtf8(obs_module_text("Link.NotShared"));
				else if (ok) {
					// A list read before keeps its choice; a new one: a header if it looks like one.
					read = csv::parse(body, list.id.isEmpty() || list.header);
					if (read.ok && list.id.isEmpty() &&
					    !csv::looksLikeHeader(read.columns, self->allFields())) {
						read = csv::parse(body, false);
						list.header = false;
					}
				}
				if (!ok || !read.ok) {
					if (why.isEmpty())
						why = read.error;
					blog(LOG_WARNING, "[quick-overlay] link not read: %s",
					     why.toUtf8().constData());
					Q_EMIT self->listRead(false, linkError(why));
					Q_EMIT self->stateChanged();
					return;
				}
				const bool fresh = list.id.isEmpty();
				if (fresh) {
					list.id = newId();
					// A Google sheet is named so; any other CSV by its file name.
					const QUrl url(link);
					const QString file = QFileInfo(url.path()).completeBaseName();
					list.name = url.host() == QLatin1String("docs.google.com") || file.isEmpty()
							    ? QString::fromUtf8(obs_module_text("Link.ListName"))
							    : file;
				}
				list.sourcePath = link;
				self->adopt(list, read);
				Q_EMIT self->listRead(true, QString());
			},
			Qt::QueuedConnection);
		*done = true;
	});
	workers_.push_back({std::move(thread), done});
}

void OverlayController::joinFinished()
{
	for (auto it = workers_.begin(); it != workers_.end();) {
		if (*it->done) {
			if (it->thread.joinable())
				it->thread.join(); // Ended: returns at once.
			it = workers_.erase(it);
		} else {
			++it;
		}
	}
}

QStringList OverlayController::allFields() const
{
	QStringList fields;
	for (const auto &t : project_.templates)
		for (const auto &f : t.fields())
			if (!fields.contains(f))
				fields.append(f);
	return fields;
}

bool OverlayController::setListHeader(const QString &listId, bool header, QString *error)
{
	for (auto &l : project_.lists)
		if (l.id == listId) {
			if (l.header == header)
				return true;
			l.header = header;
			return reloadList(listId, error);
		}
	return false;
}

bool OverlayController::reloadList(const QString &listId, QString *error)
{
	const auto *l = project_.list(listId);
	if (!l || l->sourcePath.isEmpty()) {
		if (error)
			*error = QStringLiteral("no file");
		return false;
	}
	if (sources::isLink(l->sourcePath)) {
		fetch(l->sourcePath, listId);
		return true;
	}
	const DataList previous = *l;
	QFile file(previous.sourcePath);
	if (!file.open(QIODevice::ReadOnly)) {
		if (error)
			*error = file.errorString();
		return false;
	}
	const QByteArray data = file.readAll();
	const auto read = sources::isXlsx(previous.sourcePath)
				  ? sources::readXlsx(data, previous.sheet, previous.header)
				  : csv::parse(data, previous.header);
	if (!read.ok) {
		if (error)
			*error = read.error;
		return false;
	}
	adopt(previous, read);
	return true;
}

// ---- Rundown -----------------------------------------------------------------------------------

void OverlayController::addRundownItem(const RundownItem &item, int at)
{
	const int index = at >= 0 ? qMin(at, int(project_.rundown.size())) : selected_ + 1;
	project_.rundown.insert(qBound(0, index, int(project_.rundown.size())), item);
	keepSelection(item.id);
	edited();
}

void OverlayController::setItemsValue(const QStringList &itemIds, const QString &field, const QString &value)
{
	bool changed = false;
	for (const auto &id : itemIds)
		changed = project_.setItemValue(id, field, value) || changed;
	if (changed)
		edited();
}

void OverlayController::setItemsTemplate(const QStringList &itemIds, const QString &templateId)
{
	if (!project_.findTemplate(templateId))
		return;
	bool changed = false;
	for (auto &it : project_.rundown)
		if (itemIds.contains(it.id) && it.templateId != templateId) {
			it.templateId = templateId;
			changed = true;
		}
	if (changed)
		edited();
}

void OverlayController::setItemsTheme(const QStringList &itemIds, const QString &themeId)
{
	if (!project_.theme(themeId))
		return;
	bool changed = false;
	for (auto &it : project_.rundown)
		if (itemIds.contains(it.id) && it.themeId != themeId) {
			it.themeId = themeId;
			changed = true;
		}
	if (changed)
		edited();
}

bool OverlayController::canUpdate() const
{
	if (!channel_.isOnAir())
		return false;
	const auto *item = project_.item(channel_.onAirItem());
	return item && project_.renderSignature(*item) != onAirSignature_;
}

bool OverlayController::canTake() const
{
	if (channel_.hasReady())
		return true;
	return channel_.isOnAir() && !selectedId().isEmpty() && selectedId() == channel_.onAirItem() && canUpdate();
}

const RundownItem *OverlayController::onAirItemData() const
{
	if (!channel_.isOnAir())
		return nullptr;
	if (const auto *item = project_.item(channel_.onAirItem()))
		return item;
	return onAirCopy_.id == channel_.onAirItem() ? &onAirCopy_ : nullptr;
}

bool OverlayController::addColumn(const QString &name)
{
	const QString field = name.trimmed();
	if (field.isEmpty() || project_.rundownFields().contains(field) || field.contains(QLatin1Char('{')) ||
	    field.contains(QLatin1Char('}')))
		return false;
	project_.extraColumns.append(field);
	edited();
	return true;
}

bool OverlayController::renameColumn(const QString &from, const QString &to)
{
	if (!project_.renameField(from, to))
		return false;
	edited();
	return true;
}

bool OverlayController::removeColumn(const QString &field)
{
	if (!project_.removeField(field))
		return false;
	edited();
	return true;
}

bool OverlayController::reloadAll(QString *error)
{
	QStringList ids;
	for (const auto &l : project_.lists)
		if (!l.sourcePath.isEmpty())
			ids.append(l.id);
	bool ok = true;
	for (const auto &id : ids) {
		QString why;
		if (!reloadList(id, &why)) {
			ok = false;
			if (error)
				*error = why;
		}
	}
	return ok;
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
	// Downloads end within their timeout; their results are dropped (the controller is going).
	for (auto &w : workers_)
		if (w.thread.joinable())
			w.thread.join();
	workers_.clear();
}

} // namespace quickoverlay
