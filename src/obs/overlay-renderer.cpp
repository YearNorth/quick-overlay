// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 YearNorth
#include "obs/overlay-renderer.hpp"
#include "controller/overlay-controller.hpp"
#include "obs/channel-source.hpp"

#include <obs-frontend-api.h>
#include <obs-module.h>

#include <cstring>

namespace quickoverlay {

namespace {
constexpr const char *flyingLayersId = "flying_layers_transition";
} // namespace

OverlayRenderer::OverlayRenderer(OverlayController *controller, QObject *parent)
	: QObject(parent),
	  controller_(controller)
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
	channelsource::setTransition(transition_);
	return true;
}

obs_source_t *OverlayRenderer::makeTransition()
{
	obs_source_t *t = nullptr;
	QString name;
	// The user's own FlyingLayers, with its settings, if there is one in OBS's transitions.
	obs_frontend_source_list list{};
	obs_frontend_get_transitions(&list);
	for (size_t i = 0; i < list.sources.num && !t; ++i)
		if (strcmp(obs_source_get_id(list.sources.array[i]), flyingLayersId) == 0) {
			t = obs_source_duplicate(list.sources.array[i], "QuickOverlay transition", true);
			if (t == list.sources.array[i]) { // Not duplicable: comes back as itself.
				obs_source_release(t);
				t = nullptr;
			}
		}
	obs_frontend_source_list_free(&list);
	if (!t && obs_source_get_display_name(flyingLayersId))
		t = obs_source_create_private(flyingLayersId, "QuickOverlay transition", nullptr);
	if (t)
		name = QStringLiteral("FlyingLayers");
	if (!t && obs_source_get_display_name("fade_transition")) {
		t = obs_source_create_private("fade_transition", "QuickOverlay transition", nullptr);
		name = QStringLiteral("Fade");
	}
	if (!t) {
		blog(LOG_WARNING, "[quick-overlay] no transition available");
		return nullptr;
	}
	blog(LOG_INFO, "[quick-overlay] channel transition: %s", name.toUtf8().constData());
	return t;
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
			prepare(action.slot, action.itemId, action.step);
			transitionTo(obs_scene_get_source(slotScene(action.slot).scene));
			break;
		}
	}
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
	const auto *tpl = item ? project.findTemplate(item->templateId) : nullptr;
	auto &target = slotScene(slot);
	clearSlot(target);
	if (tpl) {
		target.built = layers::build(target.scene, project, *tpl, project.valuesFor(*item), step,
					     project.themeFor(*item), shared_, true);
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
	channelsource::setTransition(nullptr);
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
