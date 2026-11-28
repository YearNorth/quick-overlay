// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 YearNorth
#include "obs/integration.hpp"
#include "controller/overlay-controller.hpp"
#include "model/integration.hpp"

#include <obs.h>

#include <QMetaObject>
#include <QPointer>
#include <QThread>

namespace quickoverlay::integration {

namespace {

QPointer<OverlayController> target;
QByteArray lastState; // The last state announced, so the signal goes only when it changed.
bool registered = false;

// The show runs on the Qt thread; a call may come from any thread, and waits for its answer.
template<class F> void onShowThread(F &&f)
{
	OverlayController *controller = target;
	if (!controller)
		return;
	if (QThread::currentThread() == controller->thread())
		f(controller);
	else
		QMetaObject::invokeMethod(
			controller, [controller, &f] { f(controller); }, Qt::BlockingQueuedConnection);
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
	QByteArray json;
	onShowThread([&json](OverlayController *c) { json = stateOf(c); });
	calldata_set_string(call, "json", json.constData());
}

void prepareCall(void *, calldata_t *call)
{
	const QString id = QString::fromUtf8(calldata_string(call, "id"));
	bool ok = false;
	onShowThread([&](OverlayController *c) { ok = c->prepareItem(id); });
	calldata_set_bool(call, "ok", ok);
}

void takeCall(void *, calldata_t *call)
{
	const QString id = QString::fromUtf8(calldata_string(call, "id"));
	bool ok = false;
	onShowThread([&](OverlayController *c) {
		if (!id.isEmpty()) {
			ok = c->takeItem(id);
			return;
		}
		ok = c->channel().hasReady();
		c->take(); // As the panel's TAKE: what is ready.
	});
	calldata_set_bool(call, "ok", ok);
}

void clearCall(void *, calldata_t *)
{
	onShowThread([](OverlayController *c) { c->clear(); });
}

void announce()
{
	if (!target)
		return;
	const QByteArray state = stateOf(target);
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
