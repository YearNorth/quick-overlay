// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 YearNorth
#include "model/channel-state.hpp"

#include <QtGlobal>

namespace quickoverlay {

Actions ChannelState::cue(const Cue &c)
{
	if (c.itemId.isEmpty())
		return {};
	readyCue_ = c;
	readyCue_.steps = qMax(1, c.steps);
	readyCue_.autoOutMs = qMax(0, c.autoOutMs);
	return {{Action::Prepare, ready_, Slot::None, 0, c.itemId}};
}

Actions ChannelState::take(qint64 nowMs)
{
	if (!hasReady())
		return {};
	const Action action{Action::TakeIn, ready_, onAir_, 0, readyCue_.itemId};
	onAir_ = ready_;
	onAirCue_ = readyCue_;
	step_ = 0;
	ready_ = otherSlot(onAir_);
	readyCue_ = Cue();
	armAutoOut(nowMs); // The first step's time starts now.
	return {action};
}

Actions ChannelState::next(qint64 nowMs)
{
	if (!isOnAir())
		return {};
	if (step_ + 1 >= onAirCue_.steps)
		return clear();
	++step_;
	armAutoOut(nowMs); // Each step has its own time, from when it shows.
	return {{Action::ShowStep, onAir_, Slot::None, step_, onAirCue_.itemId}};
}

Actions ChannelState::clear()
{
	if (!isOnAir())
		return {};
	const Action action{Action::TakeOut, onAir_, Slot::None, step_, onAirCue_.itemId};
	// The instance that went out is free; what is ready stays ready in the other one.
	if (!hasReady())
		ready_ = onAir_;
	onAir_ = Slot::None;
	onAirCue_ = Cue();
	step_ = 0;
	outAt_ = -1;
	return {action};
}

Actions ChannelState::tick(qint64 nowMs)
{
	// Time over: on to the next step, or out after the last one, as Continue does.
	if (outAt_ >= 0 && nowMs >= outAt_)
		return next(nowMs);
	return {};
}

Actions ChannelState::retime(const Cue &c, qint64 nowMs)
{
	if (!isOnAir() || c.itemId != onAirCue_.itemId)
		return {};
	const int steps = qMax(1, c.steps);
	const int autoOut = qMax(0, c.autoOutMs);
	const bool timing = steps != onAirCue_.steps || autoOut != onAirCue_.autoOutMs;
	onAirCue_.steps = steps;
	onAirCue_.autoOutMs = autoOut;
	if (timing)
		armAutoOut(nowMs);
	if (step_ <= steps - 1)
		return {};
	step_ = steps - 1; // Fewer steps than the one shown: the last one shows.
	return {{Action::ShowStep, onAir_, Slot::None, step_, onAirCue_.itemId}};
}

Actions ChannelState::refresh(const Cue &c, qint64 nowMs)
{
	if (!isOnAir() || c.itemId != onAirCue_.itemId)
		return {};
	const Slot from = onAir_;
	const Slot to = ready_; // The free instance; what was ready there goes to the one leaving.
	const bool timing = qMax(1, c.steps) != onAirCue_.steps || qMax(0, c.autoOutMs) != onAirCue_.autoOutMs;
	onAirCue_.steps = qMax(1, c.steps);
	onAirCue_.autoOutMs = qMax(0, c.autoOutMs);
	step_ = qMin(step_, onAirCue_.steps - 1);
	onAir_ = to;
	ready_ = from;
	if (timing)
		armAutoOut(nowMs);
	Actions actions{{Action::Refresh, to, from, step_, onAirCue_.itemId}};
	if (hasReady())
		actions.append({Action::Prepare, ready_, Slot::None, 0, readyCue_.itemId});
	return actions;
}

qint64 ChannelState::remainingMs(qint64 nowMs) const
{
	return outAt_ < 0 ? -1 : qMax<qint64>(0, outAt_ - nowMs);
}

void ChannelState::armAutoOut(qint64 nowMs)
{
	outAt_ = onAirCue_.autoOutMs > 0 ? nowMs + onAirCue_.autoOutMs : -1;
}

} // namespace quickoverlay
