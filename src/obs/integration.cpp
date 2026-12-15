// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 YearNorth
#include "obs/integration.hpp"
#include "controller/overlay-controller.hpp"
#include "model/integration.hpp"

#include <obs.h>

#include <QMetaObject>
#include <QThread>

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <functional>
#include <memory>
#include <mutex>

namespace quickoverlay::integration {

namespace {

// Longest wait for OBS's UI thread, as the remote commands' (obs/remote.cpp): a caller on a thread
// the UI thread is waiting for (rendering, OBS closing) gets "not done" instead of freezing OBS.
constexpr int kWaitMs = 2000;

std::atomic<OverlayController *> target{nullptr};
QByteArray lastState; // The last state announced, so the signal goes only when it changed.
bool registered = false;

// What a call answers. Shared with the UI thread, so work that comes after the wait has ended
// finds it still alive, sees it abandoned and does nothing: a call that answered false did nothing.
struct Answer {
	std::mutex mutex;
	std::condition_variable done;
	bool finished = false;
	bool abandoned = false; // The caller stopped waiting: the work is not done any more.
	bool ok = false;
	QByteArray json;
};

// Runs work on the show's (Qt's) thread and waits for it, never longer than kWaitMs. A call may
// come from any thread. Null when it did not run: QuickOverlay gone, or the UI thread busy.
std::shared_ptr<Answer> onShowThread(std::function<void(OverlayController *, Answer &)> work)
{
	OverlayController *controller = target;
	if (!controller)
		return nullptr;
	auto answer = std::make_shared<Answer>();
	if (QThread::currentThread() == controller->thread()) {
		work(controller, *answer);
		return answer;
	}
	const bool posted = QMetaObject::invokeMethod(
		controller,
		[answer, work] {
			std::lock_guard<std::mutex> lock(answer->mutex);
			OverlayController *c = target;
			if (answer->abandoned || !c)
				return;
			work(c, *answer);
			answer->finished = true;
			answer->done.notify_all();
		},
		Qt::QueuedConnection);
	if (!posted)
		return nullptr;
	std::unique_lock<std::mutex> lock(answer->mutex);
	const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(kWaitMs);
	// In short steps, so QuickOverlay going (uninstall) ends the wait at once.
	while (!answer->finished && target && std::chrono::steady_clock::now() < deadline)
		answer->done.wait_for(lock, std::chrono::milliseconds(50));
	if (!answer->finished) {
		answer->abandoned = true;
		blog(LOG_WARNING, "[quick-overlay] integration call not answered: OBS's UI thread busy or closing");
		return nullptr;
	}
	return answer;
}

QByteArray stateOf(const OverlayController *c)
{
	return stateJson(c->project(), c->channel().readyItem(), c->channel().onAirItem());
}

void apiCall(void *, calldata_t *call)
{
	calldata_set_int(call, "version", target ? apiVersion : 0);
}

void stateCall(void *, calldata_t *call)
{
	const auto answer = onShowThread([](OverlayController *c, Answer &a) { a.json = stateOf(c); });
	calldata_set_string(call, "json", answer ? answer->json.constData() : "");
}

void prepareCall(void *, calldata_t *call)
{
	const QString id = QString::fromUtf8(calldata_string(call, "id"));
	const auto answer = onShowThread([id](OverlayController *c, Answer &a) { a.ok = c->prepareItem(id); });
	calldata_set_bool(call, "ok", answer && answer->ok);
}

void takeCall(void *, calldata_t *call)
{
	const QString id = QString::fromUtf8(calldata_string(call, "id"));
	const auto answer = onShowThread([id](OverlayController *c, Answer &a) {
		if (!id.isEmpty()) {
			a.ok = c->takeItem(id);
			return;
		}
		// As the panel's TAKE and the remote one: what is ready, or the title on air updated.
		a.ok = c->canTake();
		if (a.ok)
			c->take();
	});
	calldata_set_bool(call, "ok", answer && answer->ok);
}

void clearCall(void *, calldata_t *)
{
	onShowThread([](OverlayController *c, Answer &) { c->clear(); });
}

void announce()
{
	const OverlayController *controller = target;
	if (!controller)
		return;
	const QByteArray state = stateOf(controller);
	if (state == lastState)
		return;
	lastState = state;
	calldata_t call = {};
	calldata_set_int(&call, "api", apiVersion);
	signal_handler_signal(obs_get_signal_handler(), "quick_overlay_changed", &call);
	calldata_free(&call);
}

} // namespace

void install(OverlayController *controller)
{
	target = controller;
	lastState.clear();
	if (!registered) {
		proc_handler_t *procs = obs_get_proc_handler();
		proc_handler_add(procs, "void quick_overlay_api(out int version)", apiCall, nullptr);
		proc_handler_add(procs, "void quick_overlay_state(out string json)", stateCall, nullptr);
		proc_handler_add(procs, "void quick_overlay_prepare(in string id, out bool ok)", prepareCall, nullptr);
		proc_handler_add(procs, "void quick_overlay_take(in string id, out bool ok)", takeCall, nullptr);
		proc_handler_add(procs, "void quick_overlay_clear()", clearCall, nullptr);
		signal_handler_add(obs_get_signal_handler(), "void quick_overlay_changed(int api)");
		registered = true;
	}
	// Selection, TAKE, Clear, an edited rundown: the others hear of it, once per change.
	QObject::connect(controller, &OverlayController::stateChanged, controller, &announce);
	QObject::connect(controller, &OverlayController::projectEdited, controller, &announce);
}

void uninstall()
{
	target = nullptr;
	lastState.clear();
}

} // namespace quickoverlay::integration
