// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 YearNorth
// Puts a channel on screen: the OBS side of ChannelState's actions. Everything here runs on the UI
// thread; the only thing the render thread sees is the transition, through the channel source.
//
// A channel is three private scenes (A, B and an empty one) and a private transition:
// - Prepare rebuilds the free scene from the item's template and values (layer-scene.hpp);
// - TAKE starts the transition to that scene, out starts it to the empty scene;
// - Continue shows or hides the layers of the scene on air, each with its own fade.
// The transition is a private copy of FlyingLayers when it is installed (the user's own, settings
// included, if they have one), otherwise a fade: with FlyingLayers the layers that two titles share
// fly from one to the other, and the shared ones (bands, logos) stay still.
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
	explicit OverlayRenderer(OverlayController *controller, QObject *parent = nullptr);
	~OverlayRenderer() override;

	void apply(const Actions &actions);
	// A new scene collection: back to nothing on screen, the transition kept.
	void reset();
	// OBS is closing: every scene, source and the transition released, before libobs goes.
	void shutdown();

private:
	struct SlotScene {
		obs_scene_t *scene = nullptr;
		QString itemId;
		QString templateId;
		layers::BuiltScene built;
	};

	bool ensure();
	obs_source_t *makeTransition();
	SlotScene &slotScene(Slot slot) { return slot == Slot::B ? b_ : a_; }
	void prepare(Slot slot, const QString &itemId);
	void transitionTo(obs_source_t *destination);
	void settle();
	void clearSlot(SlotScene &slot);

	QPointer<OverlayController> controller_;
	obs_scene_t *empty_ = nullptr;
	SlotScene a_;
	SlotScene b_;
	obs_source_t *transition_ = nullptr;
	obs_source_t *destination_ = nullptr; // Where the transition is going; a scene of ours.
	bool transitioning_ = false;
	QTimer settle_;
	// Prepares asked during a transition wait for its end: the free scene may still be leaving.
	QVector<Action> pending_;
	layers::SourceCache shared_; // Layers without fields, shared by A and B.
	layers::SourceCache own_;    // Layers with fields, by scene.
};

} // namespace quickoverlay
