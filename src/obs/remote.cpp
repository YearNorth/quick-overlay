// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 YearNorth
#include "obs/remote.hpp"
#include "controller/overlay-controller.hpp"
#include "model/integration.hpp"

#include <obs-module.h>

#include <algorithm>
// The only file that includes it: it defines a static proc handler of its own.
#include <obs-websocket-api.h>

#include <QByteArray>
#include <QElapsedTimer>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMetaObject>
#include <QPointer>
#include <QThread>
#include <QTimer>

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <functional>
#include <memory>
#include <mutex>

namespace quickoverlay::remote {

namespace {

constexpr const char *kVendor = "QuickOverlay";
// Longest wait for OBS's UI thread; then the answer is busy. Short enough for obs-websocket's
// pool to finish at OBS's exit, long enough for a TAKE while OBS loads a scene.
constexpr int kWaitMs = 2000;
// Events: at most one every so often, the last state of a burst of changes.
constexpr int kEventGapMs = 100;

QPointer<OverlayController> target;
obs_websocket_vendor vendor = nullptr;
std::atomic<bool> closing{false};
QPointer<QTimer> eventTimer;
QElapsedTimer lastEvent;
QByteArray lastEventState; // The same state is not sent twice.

// What a request answers: ok, the error code when not, and its own fields.
struct Reply {
	bool ok = true;
	const char *error = nullptr;
	QJsonObject data;
};

Reply fail(const char *error)
{
	Reply r;
	r.ok = false;
	r.error = error;
	return r;
}

// A request on its way to the UI thread. Shared, so a reply that comes after the wait has ended
// writes into memory still alive and nobody reads it.
struct Pending {
	std::mutex mutex;
	std::condition_variable done;
	bool finished = false;
	Reply reply;
};

using Work = std::function<Reply(OverlayController *)>;

// Runs work on the controller's thread and waits for it: never longer than kWaitMs, and not at
// all once OBS is closing.
Reply onShowThread(Work work)
{
	if (closing)
		return fail("not-available");
	OverlayController *controller = target;
	if (!controller)
		return fail("not-available");
	if (QThread::currentThread() == controller->thread())
		return work(controller);
	auto pending = std::make_shared<Pending>();
	QPointer<OverlayController> guard = controller;
	const bool posted = QMetaObject::invokeMethod(
		controller,
		[pending, guard, work] {
			Reply reply = guard && !closing ? work(guard) : fail("not-available");
			std::lock_guard<std::mutex> lock(pending->mutex);
			pending->reply = reply;
			pending->finished = true;
			pending->done.notify_all();
		},
		Qt::QueuedConnection);
	if (!posted)
		return fail("busy");
	std::unique_lock<std::mutex> lock(pending->mutex);
	const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(kWaitMs);
	// In short steps, so OBS closing ends the wait at once.
	while (!pending->finished && !closing && std::chrono::steady_clock::now() < deadline)
		pending->done.wait_for(lock, std::chrono::milliseconds(50));
	if (pending->finished)
		return pending->reply;
	return fail(closing ? "not-available" : "busy");
}

// ---- Reading a request's data (obs-websocket turns its JSON into obs_data) ----

bool has(obs_data_t *data, const char *name, obs_data_type type)
{
	obs_data_item_t *item = obs_data_item_byname(data, name);
	const bool found = item && obs_data_item_gettype(item) == type;
	obs_data_item_release(&item);
	return found;
}

QString idOf(obs_data_t *data)
{
	return has(data, "id", OBS_DATA_STRING) ? QString::fromUtf8(obs_data_get_string(data, "id")) : QString();
}

// ---- Answering ----

void answer(obs_data_t *response, const Reply &reply)
{
	if (!reply.data.isEmpty()) {
		const QByteArray json = QJsonDocument(reply.data).toJson(QJsonDocument::Compact);
		obs_data_t *fields = obs_data_create_from_json(json.constData());
		if (fields) {
			obs_data_apply(response, fields);
			obs_data_release(fields);
		}
	}
	obs_data_set_bool(response, "ok", reply.ok);
	if (!reply.ok)
		obs_data_set_string(response, "error", reply.error);
}

// The same state as quick_overlay_state (obs/integration.cpp).
QByteArray stateOf(const OverlayController *c)
{
	return integration::stateJson(c->project(), c->channel().readyItem(), c->channel().onAirItem());
}

// The panel's TAKE has something to do: a title ready, or the title on air selected and changed
// since it went on air (TAKE then updates it), as the panel enables its TAKE.
bool canTake(const OverlayController *c)
{
	const ChannelState &channel = c->channel();
	if (channel.hasReady())
		return true;
	const int selected = c->selected();
	const auto &rundown = c->project().rundown;
	const bool selectedOnAir = selected >= 0 && selected < rundown.size() &&
				   rundown[selected].id == channel.onAirItem() && channel.isOnAir();
	return selectedOnAir && c->canUpdate();
}

// ---- The requests ----

void getVersion(obs_data_t *, obs_data_t *response, void *)
{
	Reply r;
	r.data = QJsonObject{{"api", integration::apiVersion}, {"version", QStringLiteral(QUICKOVERLAY_VERSION)}};
	answer(response, r);
}

void getState(obs_data_t *, obs_data_t *response, void *)
{
	answer(response, onShowThread([](OverlayController *c) {
		       Reply r;
		       r.data = QJsonDocument::fromJson(stateOf(c)).object();
		       return r;
	       }));
}

void prepare(obs_data_t *request, obs_data_t *response, void *)
{
	const QString id = idOf(request);
	if (id.isEmpty())
		return answer(response, fail("invalid-data"));
	answer(response, onShowThread([id](OverlayController *c) {
		       return c->prepareItem(id) ? Reply() : fail("unknown-id");
	       }));
}

void take(obs_data_t *request, obs_data_t *response, void *)
{
	// With an id: that title, as EasyMatrix's TAKE. Without: the panel's TAKE, the title ready.
	const QString id = idOf(request);
	if (has(request, "id", OBS_DATA_STRING) && id.isEmpty())
		return answer(response, fail("invalid-data"));
	answer(response, onShowThread([id](OverlayController *c) {
		       if (!id.isEmpty())
			       return c->takeItem(id) ? Reply() : fail("unknown-id");
		       if (!canTake(c))
			       return fail("not-available"); // Nothing ready, nothing to update.
		       c->take();
		       return Reply();
	       }));
}

void clear(obs_data_t *, obs_data_t *response, void *)
{
	answer(response, onShowThread([](OverlayController *c) {
		       c->clear(); // Nothing on air: nothing to do.
		       return Reply();
	       }));
}

void continueRequest(obs_data_t *, obs_data_t *response, void *)
{
	// The panel's Continue: the title on air goes to its next step, after the last one it goes out.
	answer(response, onShowThread([](OverlayController *c) {
		       if (!c->channel().isOnAir())
			       return fail("not-available"); // No title on air.
		       c->continueStep();
		       return Reply();
	       }));
}

void next(obs_data_t *, obs_data_t *response, void *)
{
	// The panel's Next: the selection, the title ready, moves to the next item of the rundown.
	answer(response, onShowThread([](OverlayController *c) {
		       c->next(); // At the last item: nothing to do.
		       return Reply();
	       }));
}

struct Request {
	const char *name;
	obs_websocket_request_callback_function callback;
};

const Request requests[] = {
	{"GetVersion", getVersion}, {"GetState", getState},        {"Prepare", prepare}, {"Take", take},
	{"Clear", clear},           {"Continue", continueRequest}, {"Next", next},
};

// ---- The event ----

void sendEvent()
{
	if (closing || !vendor || !target)
		return;
	const QByteArray state = stateOf(target);
	if (state == lastEventState)
		return;
	lastEventState = state;
	lastEvent.restart();
	obs_data_t *data = obs_data_create_from_json(state.constData());
	if (!data)
		return;
	obs_websocket_vendor_emit_event(vendor, "StateChanged", data);
	obs_data_release(data);
}

// A change: the event goes at once, or, after one sent less than kEventGapMs ago, with the
// state as it is at the end of the gap.
void scheduleEvent()
{
	if (closing || !vendor || !eventTimer || eventTimer->isActive())
		return;
	const qint64 since = lastEvent.isValid() ? lastEvent.elapsed() : kEventGapMs;
	eventTimer->start(int(std::max<qint64>(0, kEventGapMs - since)));
}

} // namespace

void install(OverlayController *controller)
{
	target = controller;
	closing = false;
	eventTimer = new QTimer(controller);
	eventTimer->setSingleShot(true);
	QObject::connect(eventTimer, &QTimer::timeout, controller, &sendEvent);
	// Selection, TAKE, Continue, Clear, auto out, and an edited rundown (titles, order).
	QObject::connect(controller, &OverlayController::stateChanged, controller, &scheduleEvent);
	QObject::connect(controller, &OverlayController::projectEdited, controller, &scheduleEvent);
}

void registerVendor()
{
	if (vendor || !target)
		return;
	const unsigned int api = obs_websocket_get_api_version();
	if (api == 0) {
		blog(LOG_INFO, "[quick-overlay] obs-websocket not available: no remote commands");
		return;
	}
	vendor = obs_websocket_register_vendor(kVendor);
	if (!vendor) {
		blog(LOG_WARNING, "[quick-overlay] obs-websocket did not register the vendor '%s'", kVendor);
		return;
	}
	int count = 0;
	for (const auto &r : requests)
		if (obs_websocket_vendor_register_request(vendor, r.name, r.callback, nullptr))
			++count;
		else
			blog(LOG_WARNING, "[quick-overlay] obs-websocket did not register the request '%s'", r.name);
	blog(LOG_INFO, "[quick-overlay] remote commands on obs-websocket (API %u): vendor '%s', %d requests", api,
	     kVendor, count);
}

void shutdown(bool unregister)
{
	closing = true;
	if (eventTimer)
		eventTimer->stop();
	if (vendor && unregister)
		for (const auto &r : requests)
			obs_websocket_vendor_unregister_request(vendor, r.name);
	// obs-websocket keeps the vendor itself (it has no call to remove it); nothing reaches it any more.
	if (unregister)
		vendor = nullptr;
	target = nullptr;
}

} // namespace quickoverlay::remote
