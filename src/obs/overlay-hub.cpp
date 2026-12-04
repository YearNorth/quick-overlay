// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 YearNorth
#include "obs/overlay-hub.hpp"
#include "controller/overlay-controller.hpp"
#include "obs/channel-source.hpp"

#include <obs-module.h>

namespace quickoverlay {

OverlayHub::OverlayHub(OverlayController *controller, QObject *parent)
	: QObject(parent),
	  controller_(controller),
	  main_(new OverlayRenderer(controller, QString(), this))
{
	connect(main_, &OverlayRenderer::transitionStarted, this, &OverlayHub::transitionStarted);
	poll_.setInterval(500);
	connect(&poll_, &QTimer::timeout, this, [this] { sync(); });
	poll_.start();
}

OverlayHub::~OverlayHub()
{
	shutdown();
}

QSet<QString> OverlayHub::sync()
{
	QSet<QString> made;
	if (down_ || !controller_)
		return made;
	const Project &project = controller_->project();
	// The names the sources' properties list, in the panel's order.
	QVector<channelsource::ThemeName> names;
	for (const Theme &theme : project.themes)
		names.append({theme.id, theme.name});
	channelsource::publishThemes(names);

	QSet<QString> wanted;
	for (const QString &theme : channelsource::wantedThemes())
		if (project.theme(theme))
			wanted.insert(theme);
	for (auto it = themed_.begin(); it != themed_.end();) {
		if (wanted.contains(it.key())) {
			++it;
			continue;
		}
		blog(LOG_INFO, "[quick-overlay] channel for theme %s let go", it.key().toUtf8().constData());
		OverlayRenderer *channel = it.value();
		it = themed_.erase(it);
		channel->shutdown();
		delete channel;
	}
	for (const QString &theme : wanted) {
		if (themed_.contains(theme))
			continue;
		auto *channel = new OverlayRenderer(controller_, theme, this);
		themed_.insert(theme, channel);
		const Theme *t = project.theme(theme);
		blog(LOG_INFO, "[quick-overlay] channel for theme %s", t ? t->name.toUtf8().constData() : "");
		channel->catchUp(); // Titles already cued or on air: shown at once in this theme.
		made.insert(theme);
	}
	return made;
}

void OverlayHub::apply(const Actions &actions)
{
	// The controller's state already includes these actions: a channel made now caught up with
	// them, and does not take them again.
	const QSet<QString> made = sync();
	main_->apply(actions);
	for (auto it = themed_.cbegin(); it != themed_.cend(); ++it)
		if (!made.contains(it.key()))
			it.value()->apply(actions);
}

void OverlayHub::reset()
{
	main_->reset();
	for (OverlayRenderer *channel : std::as_const(themed_))
		channel->reset();
}

void OverlayHub::shutdown()
{
	down_ = true;
	poll_.stop();
	for (OverlayRenderer *channel : std::as_const(themed_)) {
		channel->shutdown();
		delete channel;
	}
	themed_.clear();
	if (main_)
		main_->shutdown();
}

void OverlayHub::followTransition()
{
	main_->followTransition();
	for (OverlayRenderer *channel : std::as_const(themed_))
		channel->followTransition();
}

float OverlayHub::progress() const
{
	return main_->progress();
}

} // namespace quickoverlay
