// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 YearNorth
// What a channel does on Anteprima, Take, Continue and Clear, and when it goes out by itself.
// Only the rules: no OBS, no Qt GUI, no clock of its own (the caller passes the time), so it is
// tested on its own. The OBS side applies the actions it returns to the two private scenes.
//
// A channel has two instances of its template, A and B, like a character generator with two
// buffers: one on air, the other ready. Anteprima writes the next item into the free one; Take
// makes a transition from the one on air (or from nothing) to it, and the old one becomes free.
#pragma once

#include <QString>
#include <QVector>

namespace quickoverlay {

enum class Slot { None, A, B };

inline Slot otherSlot(Slot s)
{
	return s == Slot::A ? Slot::B : Slot::A;
}

struct Action {
	enum Kind {
		Prepare,  // Fill `slot` with `itemId`, showing its first step (it is not on air).
		TakeIn,   // Transition from `from` (None: from nothing) to `slot`, which goes on air.
		ShowStep, // Transition `slot` to step `step` (Continue).
		TakeOut,  // Transition from `slot` to nothing.
		Refresh,  // Fill `slot` with `itemId` at step `step` and transition from `from` to it: the
			  // title on air, updated (TAKE on it), without starting again.
	};
	Kind kind;
	Slot slot = Slot::None;
	Slot from = Slot::None;
	int step = 0;
	QString itemId;

	bool operator==(const Action &o) const
	{
		return kind == o.kind && slot == o.slot && from == o.from && step == o.step && itemId == o.itemId;
	}
};
using Actions = QVector<Action>;

struct Cue {
	QString itemId;
	int steps = 1;
	// How long each step stays on air: then the next step shows, and after the last one the
	// graphic goes out, as with Continue. 0 = only by hand.
	int autoOutMs = 0;
};

class ChannelState {
public:
	// Anteprima: the item goes into the free instance, replacing what was ready.
	Actions cue(const Cue &cue);
	// Nothing ready any more (the operator moved onto what is on air). The free instance keeps
	// what it held, unseen, until the next cue.
	void uncue() { readyCue_ = Cue(); }
	// Nothing ready: nothing happens. So a TAKE on the title already on air never restarts it.
	Actions take(qint64 nowMs);
	// The next step; after the last one, out.
	Actions next(qint64 nowMs);
	Actions clear();
	// The next step, or out, once the step's time is over. Call it often (the panel does, ten
	// times a second).
	Actions tick(qint64 nowMs);
	// The title on air changed in the editor or the rundown: its steps and time apply now. The
	// step's time starts again only when the time or the steps changed; with fewer steps than the
	// one shown, the last one shows (a ShowStep). Nothing for another item.
	Actions retime(const Cue &cue, qint64 nowMs);
	// TAKE on the title on air: the free instance gets it as it is now (look, data, steps) at the
	// step shown, and a transition goes to it. The step keeps its time unless the time or the
	// steps changed. What was ready is prepared again in the instance that left.
	Actions refresh(const Cue &cue, qint64 nowMs);
	// Whether the time running out ends the graphic (last step) or shows the next step.
	bool lastStep() const { return step_ + 1 >= onAirCue_.steps; }
	// Forgets everything without actions: a new collection, or OBS closing.
	void reset() { *this = ChannelState(); }

	bool isOnAir() const { return onAir_ != Slot::None; }
	Slot onAirSlot() const { return onAir_; }
	QString onAirItem() const { return onAirCue_.itemId; }
	int step() const { return step_; }
	int steps() const { return onAirCue_.steps; }
	bool hasReady() const { return !readyCue_.itemId.isEmpty(); }
	Slot readySlot() const { return hasReady() ? ready_ : Slot::None; }
	QString readyItem() const { return readyCue_.itemId; }
	// Milliseconds before the next step or the out, or -1 when only by hand.
	qint64 remainingMs(qint64 nowMs) const;

private:
	void armAutoOut(qint64 nowMs);

	Slot onAir_ = Slot::None;
	Slot ready_ = Slot::A; // The free instance, where the next cue goes.
	Cue onAirCue_;
	Cue readyCue_;
	int step_ = 0;
	qint64 outAt_ = -1;
};

} // namespace quickoverlay
