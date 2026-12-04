// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 YearNorth
// The channels on air, since 1.2.0: the Rundown's, always there, where each row shows its own
// theme, and one for every theme that some QuickOverlay source asks for in its properties
// (channel-source.hpp). TAKE, Continue, Clear and the panel's transition reach every channel at
// once, so a title goes on air in every theme together.
//
// A channel for a theme is made when a source asks for it and the theme exists, and let go when no
// source asks for it any more or the theme is deleted: the sources then draw the Rundown's. The
// sources' wishes are read on the UI thread, twice a second and at every action of the channel.
// A channel made while titles are on air shows them at once, without a transition.
#pragma once

#include "obs/overlay-renderer.hpp"

#include <QHash>
#include <QObject>
#include <QSet>
#include <QTimer>

namespace quickoverlay {

class OverlayController;

class OverlayHub : public QObject {
	Q_OBJECT

public:
	explicit OverlayHub(OverlayController *controller, QObject *parent = nullptr);
	~OverlayHub() override;

	// As OverlayRenderer's, for every channel.
	void apply(const Actions &actions);
	void reset();
	void shutdown();
	void followTransition();
	// The Rundown's channel: the panel's bar follows it.
	float progress() const;

Q_SIGNALS:
	void transitionStarted();

private:
	// The channels the sources ask for, made and let go; the new ones, already caught up.
	QSet<QString> sync();

	QPointer<OverlayController> controller_;
	OverlayRenderer *main_ = nullptr;
	QHash<QString, OverlayRenderer *> themed_; // By theme id.
	QTimer poll_;
	bool down_ = false;
};

} // namespace quickoverlay
