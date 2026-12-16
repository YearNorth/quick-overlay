// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 YearNorth
#include "obs/overlay-renderer.hpp"
#include "controller/overlay-controller.hpp"
#include "obs/channel-source.hpp"

#include <obs-frontend-api.h>
#include <obs-module.h>

#include <algorithm>
#include <cstring>

namespace quickoverlay {

namespace {
constexpr const char *transitionName = "QuickOverlay transition";
} // namespace

OverlayRenderer::OverlayRenderer(OverlayController *controller, const QString &themeKey, QObject *parent)
	: QObject(parent),
	  controller_(controller),
	  themeKey_(themeKey)
{
	// As EasyMatrix: a private transition never ends by itself (libobs waits for its audio, which
	// only OBS's mixer moves on), so its end is read from its time.
	settle_.setInterval(50);
	connect(&settle_, &QTimer::timeout, this, &OverlayRenderer::settle);
}

OverlayRenderer::~OverlayRenderer()
{
	shutdown();
}

bool OverlayRenderer::ensure()
{
	if (transition_)
		return true;
	transition_ = makeTransition();
	if (!transition_)
		return false;
	empty_ = obs_scene_create_private("QuickOverlay (empty)");
	a_.scene = obs_scene_create_private("QuickOverlay A");
	b_.scene = obs_scene_create_private("QuickOverlay B");
	obs_video_info video{};
	if (obs_get_video_info(&video))
		obs_transition_set_size(transition_, video.base_width, video.base_height);
	destination_ = obs_scene_get_source(empty_);
	obs_transition_set(transition_, destination_);
	channelsource::setTransition(themeKey_, transition_);
	return true;
}

obs_source_t *OverlayRenderer::wantedOrigin() const
{
	const QString own = controller_ ? controller_->transition() : QString();
	if (!own.isEmpty()) {
		obs_frontend_source_list list = {};
		obs_frontend_get_transitions(&list);
		obs_source_t *found = nullptr;
		for (size_t i = 0; i < list.sources.num; ++i)
			if (!found && QString::fromUtf8(obs_source_get_name(list.sources.array[i])) == own)
				found = obs_source_get_ref(list.sources.array[i]);
		obs_frontend_source_list_free(&list);
		if (found)
			return found;
		// Deleted in OBS: OBS's chosen one meanwhile, the channel's choice kept for when it is back.
	}
	return obs_frontend_get_current_transition();
}

obs_source_t *OverlayRenderer::makeTransition()
{
	// As EasyMatrix: a private copy of the user's transition, settings included: the channel's own
	// (Dissolvenza, Taglio, FlyingLayers…) or the one chosen in OBS's transitions.
	unwatchOrigin();
	obs_source_t *t = nullptr;
	if (obs_source_t *user = wantedOrigin()) {
		t = obs_source_duplicate(user, transitionName, true);
		if (t == user) { // Not duplicable: it comes back as itself, and is OBS's own.
			obs_source_release(t);
			t = nullptr;
		}
		if (t) {
			origin_ = obs_source_get_weak_source(user);
			auto *signals = obs_source_get_signal_handler(user);
			signal_handler_connect(signals, "update", originUpdated, this);
			signal_handler_connect(signals, "rename", originRenamed, this);
			if (themeKey_.isEmpty())
				blog(LOG_INFO, "[quick-overlay] channel transition: %s: %s (%s)",
				     controller_ && !controller_->transition().isEmpty() ? "own" : "OBS",
				     obs_source_get_name(user), obs_source_get_id(user));
		}
		obs_source_release(user);
	}
	if (!t && obs_source_get_display_name("fade_transition")) {
		t = obs_source_create_private("fade_transition", transitionName, nullptr);
		if (themeKey_.isEmpty())
			blog(LOG_INFO, "[quick-overlay] channel transition: Fade");
	}
	if (t && obs_source_get_type(t) != OBS_SOURCE_TYPE_TRANSITION) {
		obs_source_release(t);
		t = nullptr;
	}
	if (!t)
		blog(LOG_WARNING, "[quick-overlay] no transition available");
	return t;
}

void OverlayRenderer::unwatchOrigin()
{
	if (!origin_)
		return;
	if (obs_source_t *user = obs_weak_source_get_source(origin_)) {
		auto *signals = obs_source_get_signal_handler(user);
		signal_handler_disconnect(signals, "update", originUpdated, this);
		signal_handler_disconnect(signals, "rename", originRenamed, this);
		obs_source_release(user);
	}
	obs_weak_source_release(origin_);
	origin_ = nullptr;
}

void OverlayRenderer::originUpdated(void *data, calldata_t *)
{
	// Any thread: the copy takes the settings on the UI thread.
	auto *self = static_cast<OverlayRenderer *>(data);
	QMetaObject::invokeMethod(self, [self] { self->mirrorOrigin(); }, Qt::QueuedConnection);
}

void OverlayRenderer::originRenamed(void *data, calldata_t *call)
{
	auto *self = static_cast<OverlayRenderer *>(data);
	const QString from = QString::fromUtf8(calldata_string(call, "prev_name"));
	const QString to = QString::fromUtf8(calldata_string(call, "new_name"));
	QMetaObject::invokeMethod(
		self,
		[self, from, to] {
			if (self->controller_ && self->controller_->transition() == from)
				self->controller_->setTransition(to);
		},
		Qt::QueuedConnection);
}

void OverlayRenderer::mirrorOrigin()
{
	if (!transition_ || !origin_)
		return;
	obs_source_t *user = obs_weak_source_get_source(origin_);
	if (!user)
		return;
	// Exactly the user's settings, keys reset to default included: an update would only merge.
	obs_data_t *settings = obs_source_get_settings(user);
	obs_source_reset_settings(transition_, settings);
	obs_data_release(settings);
	obs_source_release(user);
}

void OverlayRenderer::followTransition()
{
	// Only once the channel exists; and not during a transition: at its end (settle).
	if (!transition_)
		return;
	if (transitioning_) {
		swapPending_ = true;
		return;
	}
	swapPending_ = false;
	// Still the same transition: the copy already follows its settings.
	if (obs_source_t *wanted = wantedOrigin()) {
		obs_weak_source_t *weak = obs_source_get_weak_source(wanted);
		const bool same = origin_ && weak == origin_;
		obs_weak_source_release(weak);
		obs_source_release(wanted);
		if (same)
			return;
	}
	obs_source_t *t = makeTransition();
	if (!t)
		return; // The old one stays.
	obs_video_info video{};
	if (obs_get_video_info(&video))
		obs_transition_set_size(t, video.base_width, video.base_height);
	obs_transition_set(t, destination_);
	obs_source_t *old = transition_;
	transition_ = t;
	channelsource::setTransition(themeKey_, transition_);
	obs_transition_clear(old);
	obs_source_release(old);
}

void OverlayRenderer::apply(const Actions &actions)
{
	if (!controller_ || !ensure())
		return;
	for (const auto &action : actions) {
		switch (action.kind) {
		case Action::Prepare:
			if (transitioning_)
				pending_.append(action);
			else
				prepare(action.slot, action.itemId);
			break;
		case Action::TakeIn:
			// A TAKE during a transition: the last one ends at once (libobs would do the same), so
			// the scene that was leaving can be prepared without being seen.
			if (transitioning_) {
				settle_.stop();
				obs_transition_set(transition_, destination_);
				transitioning_ = false;
			}
			// A prepare still waiting belongs to this TAKE: it goes first.
			for (const auto &p : pending_)
				prepare(p.slot, p.itemId);
			pending_.clear();
			transitionTo(obs_scene_get_source(slotScene(action.slot).scene));
			break;
		case Action::ShowStep: {
			const auto &slot = slotScene(action.slot);
			if (const auto *tpl = controller_->project().findTemplate(slot.templateId))
				layers::showStep(*tpl, slot.built, action.step);
			break;
		}
		case Action::TakeOut:
			transitionTo(obs_scene_get_source(empty_));
			break;
		case Action::Refresh:
			// The title on air, as it is now, at its step: a transition from the old version.
			if (transitioning_) {
				settle_.stop();
				obs_transition_set(transition_, destination_);
				transitioning_ = false;
			}
			// A prepare still waiting for that instance is older than this update: dropped, or at
			// the end of the transition it would put the next title in place of the one on air.
			pending_.erase(std::remove_if(pending_.begin(), pending_.end(),
						      [&](const Action &p) { return p.slot == action.slot; }),
				       pending_.end());
			prepare(action.slot, action.itemId, action.step);
			transitionTo(obs_scene_get_source(slotScene(action.slot).scene));
			break;
		}
	}
}

void OverlayRenderer::catchUp()
{
	if (!controller_ || !ensure())
		return;
	const ChannelState &channel = controller_->channel();
	if (channel.isOnAir()) {
		prepare(channel.onAirSlot(), channel.onAirItem(), channel.step());
		destination_ = obs_scene_get_source(slotScene(channel.onAirSlot()).scene);
		obs_transition_set(transition_, destination_);
	}
	if (channel.hasReady())
		prepare(channel.readySlot(), channel.readyItem());
}

void OverlayRenderer::transitionTo(obs_source_t *destination)
{
	// OBS's transition duration, read at every TAKE, as EasyMatrix's TAKE does.
	const uint32_t ms = uint32_t(qMax(0, obs_frontend_get_transition_duration()));
	destination_ = destination;
	if (ms == 0 || !obs_transition_start(transition_, OBS_TRANSITION_MODE_AUTO, ms, destination)) {
		obs_transition_set(transition_, destination);
		transitioning_ = false;
		return;
	}
	transitioning_ = true;
	settle_.start();
	Q_EMIT transitionStarted();
}

float OverlayRenderer::progress() const
{
	return transitioning_ && transition_ ? qBound(0.0f, obs_transition_get_time(transition_), 1.0f) : -1.0f;
}

void OverlayRenderer::settle()
{
	if (!transition_ || obs_transition_get_time(transition_) < 1.0f)
		return;
	settle_.stop();
	// The destination alone: the scene that left is free again, and not shown any more.
	obs_transition_set(transition_, destination_);
	transitioning_ = false;
	const auto waiting = pending_;
	pending_.clear();
	for (const auto &p : waiting)
		prepare(p.slot, p.itemId);
	if (swapPending_)
		followTransition(); // OBS's transition changed during this one.
}

void OverlayRenderer::clearSlot(SlotScene &slot)
{
	if (slot.scene)
		layers::clear(slot.scene);
	slot.built = {};
	slot.itemId.clear();
	slot.templateId.clear();
}

void OverlayRenderer::prepare(Slot slot, const QString &itemId, int step)
{
	const Project &project = controller_->project();
	const auto *item = project.item(itemId);
	// The title on air removed from the rundown stays on air: a channel made since shows it too.
	if (!item && itemId == controller_->channel().onAirItem())
		item = controller_->onAirItemData();
	const auto *tpl = item ? project.findTemplate(item->templateId) : nullptr;
	auto &target = slotScene(slot);
	clearSlot(target);
	if (tpl) {
		// The source's theme while it exists; otherwise the row's (Follow Rundown).
		const Theme *chosen = themeKey_.isEmpty() ? nullptr : project.theme(themeKey_);
		target.built = layers::build(target.scene, project, *tpl, project.valuesFor(*item), step,
					     chosen ? chosen : project.themeFor(*item), shared_, true);
		target.itemId = itemId;
		target.templateId = tpl->id;
	}
	// Shared sources neither scene shows any more: an edited band, a title gone.
	layers::releaseUnused(shared_, a_.built.sharedKeys + b_.built.sharedKeys);
}

void OverlayRenderer::reset()
{
	settle_.stop();
	pending_.clear();
	transitioning_ = false;
	if (!transition_)
		return;
	destination_ = obs_scene_get_source(empty_);
	obs_transition_set(transition_, destination_);
	clearSlot(a_);
	clearSlot(b_);
	layers::releaseAll(shared_);
}

void OverlayRenderer::shutdown()
{
	settle_.stop();
	pending_.clear();
	channelsource::setTransition(themeKey_, nullptr);
	unwatchOrigin();
	swapPending_ = false;
	if (transition_) {
		obs_transition_clear(transition_);
		obs_source_release(transition_);
		transition_ = nullptr;
	}
	for (auto *slot : {&a_, &b_})
		if (slot->scene) {
			clearSlot(*slot);
			obs_scene_release(slot->scene);
			slot->scene = nullptr;
		}
	if (empty_) {
		obs_scene_release(empty_);
		empty_ = nullptr;
	}
	layers::releaseAll(shared_);
	destination_ = nullptr;
	transitioning_ = false;
}

} // namespace quickoverlay
