// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 YearNorth
// Puts a channel on screen: the OBS side of ChannelState's actions. Everything here runs on the UI
// thread; the only thing the render thread sees is the transition, through the channel source.
//
// A channel is three private scenes (A, B and an empty one) and a private transition:
// - Prepare rebuilds the free scene from the item's template and values (layer-scene.hpp);
// - TAKE starts the transition to that scene, out starts it to the empty scene;
// - Continue shows or hides the layers of the scene on air, each with its own fade.
// The transition is, as in EasyMatrix, a private copy of one of the user's own, settings included,
// followed when its settings change: the channel's own kind, chosen in the panel by name, or the one
// chosen in OBS's transitions when the channel has none (or its own is gone), followed when that
// choice changes too. A Fade when it cannot be copied. With FlyingLayers the layers that two titles
// share fly from one to the other, and the shared ones (bands, logos) stay still. The duration is
// OBS's, read at every TAKE.
//
// Since 1.2.0 there is one channel per theme some source asks for (overlay-hub.hpp): `themeKey` is
// that theme, or empty for the Rundown's channel, where each row shows its own theme.
#pragma once

#include "model/channel-state.hpp"
#include "model/project.hpp"
#include "obs/layer-scene.hpp"

#include <obs.h>

#include <QObject>
#include <QPointer>
#include <QTimer>

namespace quickoverlay {

class OverlayController;

class OverlayRenderer : public QObject {
	Q_OBJECT

public:
	OverlayRenderer(OverlayController *controller, const QString &themeKey, QObject *parent = nullptr);
	~OverlayRenderer() override;

	void apply(const Actions &actions);
	// A channel made while titles are cued or on air: the title on air shown at once, at its step,
	// without a transition, and the next one prepared. From the controller's state.
	void catchUp();
	const QString &themeKey() const { return themeKey_; }
	// A new scene collection: back to nothing on screen, the transition kept.
	void reset();
	// OBS is closing: every scene, source and the transition released, before libobs goes.
	void shutdown();
	// The channel's transition changed, or OBS's chosen one, or the list, or the collection: the
	// channel takes it, at once or at the end of the transition running. Nothing to do when it is
	// still the same transition.
	void followTransition();
	// How far the transition running is, 0 to 1; -1 when none runs. For the panel's bar.
	float progress() const;

Q_SIGNALS:
	void transitionStarted();

private:
	struct SlotScene {
		obs_scene_t *scene = nullptr;
		QString itemId;
		QString templateId;
		layers::BuiltScene built;
	};

	bool ensure();
	// The user's transition the channel should copy now: its own by name, else OBS's chosen one.
	// A new reference, or null.
	obs_source_t *wantedOrigin() const;
	obs_source_t *makeTransition();
	void unwatchOrigin();
	void mirrorOrigin();
	static void originUpdated(void *data, calldata_t *call);
	// The channel's own transition renamed in OBS: the channel keeps it under its new name.
	static void originRenamed(void *data, calldata_t *call);
	SlotScene &slotScene(Slot slot) { return slot == Slot::B ? b_ : a_; }
	void prepare(Slot slot, const QString &itemId, int step = 0);
	void transitionTo(obs_source_t *destination);
	void settle();
	void clearSlot(SlotScene &slot);

	QPointer<OverlayController> controller_;
	QString themeKey_; // Empty: the Rundown's channel.
	obs_scene_t *empty_ = nullptr;
	SlotScene a_;
	SlotScene b_;
	obs_source_t *transition_ = nullptr;
	obs_source_t *destination_ = nullptr; // Where the transition is going; a scene of ours.
	bool transitioning_ = false;
	bool swapPending_ = false;
	obs_weak_source_t *origin_ = nullptr; // The user's transition the copy follows.
	QTimer settle_;
	// Prepares asked during a transition wait for its end: the free scene may still be leaving.
	QVector<Action> pending_;
	layers::SourceCache shared_; // Every layer, by what it shows: shared by A and B.
};

} // namespace quickoverlay
