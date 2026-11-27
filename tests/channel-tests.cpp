// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 YearNorth
#include "model/channel-state.hpp"

#include <cstdio>

using namespace quickoverlay;

namespace {
int failures = 0;
void check(bool ok, const char *what)
{
	std::printf("%s %s\n", ok ? "PASS" : "FAIL", what);
	if (!ok)
		++failures;
}
bool is(const Actions &a, Action::Kind kind, Slot slot, Slot from = Slot::None)
{
	return a.size() == 1 && a[0].kind == kind && a[0].slot == slot && a[0].from == from;
}
} // namespace

int main()
{
	{
		ChannelState c;
		check(c.take(0).isEmpty() && c.next(0).isEmpty() && c.clear().isEmpty() && c.tick(1e9).isEmpty(),
		      "empty: nothing to do");
		check(c.cue({}).isEmpty(), "cue: an empty item is refused");
	}
	{
		ChannelState c;
		check(is(c.cue({"a", 1, 0}), Action::Prepare, Slot::A), "cue: into A first");
		check(!c.isOnAir() && c.readySlot() == Slot::A && c.readyItem() == QStringLiteral("a"),
		      "cue: ready, not on air");
		check(is(c.cue({"b", 1, 0}), Action::Prepare, Slot::A) && c.readyItem() == QStringLiteral("b"),
		      "cue: a new cue replaces the ready one in the same instance");
		check(is(c.take(0), Action::TakeIn, Slot::A, Slot::None), "take: from nothing to A");
		check(c.isOnAir() && c.onAirItem() == QStringLiteral("b") && !c.hasReady(),
		      "take: on air, nothing ready");
		check(is(c.cue({"c", 1, 0}), Action::Prepare, Slot::B), "cue: the next one goes into B");
		check(is(c.take(0), Action::TakeIn, Slot::B, Slot::A), "take: from A to B");
		check(is(c.cue({"d", 1, 0}), Action::Prepare, Slot::A), "cue: A is free again");
		check(c.take(0).size() == 1 && c.onAirSlot() == Slot::A, "take: A and B alternate");
		check(c.take(0).isEmpty(), "take: twice in a row does nothing the second time");
	}
	{
		// Continue: name, then role, then out.
		ChannelState c;
		c.cue({"speaker", 3, 0});
		c.take(0);
		const auto s1 = c.next(0);
		check(s1.size() == 1 && s1[0].kind == Action::ShowStep && s1[0].step == 1 && c.step() == 1,
		      "next: step 2");
		const auto s2 = c.next(0);
		check(s2.size() == 1 && s2[0].step == 2 && c.isOnAir(), "next: step 3, still on air");
		check(is(c.next(0), Action::TakeOut, Slot::A) && !c.isOnAir(), "next: after the last step, out");
		check(c.next(0).isEmpty(), "next: nothing on air, nothing to do");
	}
	{
		// Every step has its time: the next one shows by itself, and after the last one, out.
		ChannelState c;
		c.cue({"x", 3, 8000});
		c.take(1000);
		check(c.remainingMs(1000) == 8000 && !c.lastStep(), "timing: the first step's time starts at TAKE");
		check(c.tick(8999).isEmpty(), "timing: not before its time");
		const auto s2 = c.tick(9000);
		check(s2.size() == 1 && s2[0].kind == Action::ShowStep && s2[0].step == 1 &&
			      c.remainingMs(9000) == 8000,
		      "timing: step 2 by itself, with a time of its own");
		const auto manual = c.next(12000);
		check(manual.size() == 1 && manual[0].step == 2 && c.lastStep() && c.remainingMs(12000) == 8000,
		      "timing: Continue by hand starts the next step's time");
		check(is(c.tick(20000), Action::TakeOut, Slot::A) && !c.isOnAir(), "timing: after the last step, out");
		check(c.remainingMs(30000) == -1 && c.tick(30000).isEmpty(), "timing: once");
	}
	{
		ChannelState c;
		c.cue({"x", 1, 5000});
		c.take(0);
		check(c.remainingMs(1000) == 4000, "timing: a single step goes out after its time");
		c.cue({"y", 1, 0});
		c.take(2000);
		check(c.remainingMs(2000) == -1 && c.tick(10000).isEmpty(), "timing: by hand, nothing by itself");
		c.cue({"z", 1, 3000});
		c.take(10000);
		c.clear();
		check(c.tick(20000).isEmpty(), "timing: clear cancels it");
		check(c.remainingMs(99999) == -1 && c.remainingMs(0) == -1, "remaining: none when off air");
	}
	{
		// The editor changes the title on air: its new timing applies now.
		ChannelState c;
		c.cue({"x", 3, 0});
		c.take(0);
		c.next(100);
		c.next(200); // Step 3 of 3, by hand.
		check(c.retime({"other", 1, 1000}, 300).isEmpty() && c.remainingMs(300) == -1,
		      "retime: another item changes nothing");
		const auto shown = c.retime({"x", 2, 4000}, 1000);
		check(shown.size() == 1 && shown[0].kind == Action::ShowStep && shown[0].step == 1 && c.lastStep() &&
			      c.remainingMs(1000) == 4000,
		      "retime: fewer steps show the last one, a time from now");
		check(c.retime({"x", 2, 4000}, 3000).isEmpty() && c.remainingMs(3000) == 2000,
		      "retime: same time and steps (a text edited) keep the running time");
		check(is(c.tick(5000), Action::TakeOut, Slot::A), "retime: then out on the time");
	}
	{
		// TAKE on the title on air: updated in the other instance, at the same step.
		ChannelState c;
		c.cue({"x", 3, 8000});
		c.take(0);
		c.next(1000); // Step 2, its time from 1000.
		check(c.refresh({"other", 3, 8000}, 2000).isEmpty(), "refresh: only the title on air");
		const auto r = c.refresh({"x", 3, 8000}, 2000);
		check(r.size() == 1 && r[0].kind == Action::Refresh && r[0].slot == Slot::B && r[0].from == Slot::A &&
			      r[0].step == 1,
		      "refresh: to the free instance, at the step shown");
		check(c.onAirSlot() == Slot::B && c.step() == 1 && c.remainingMs(2000) == 7000,
		      "refresh: same timing keeps the running time");
		c.refresh({"x", 2, 3000}, 4000);
		check(c.onAirSlot() == Slot::A && c.remainingMs(4000) == 3000 && c.lastStep(),
		      "refresh: new timing starts again");
		// Something ready (the next item) moves to the instance that left.
		c.cue({"y", 1, 0});
		const auto withReady = c.refresh({"x", 2, 3000}, 5000);
		check(withReady.size() == 2 && withReady[1].kind == Action::Prepare && withReady[1].slot == Slot::A &&
			      c.readySlot() == Slot::A && c.onAirSlot() == Slot::B,
		      "refresh: what was ready is prepared again in the other instance");
	}
	{
		// Clear keeps what is ready.
		ChannelState c;
		c.cue({"a", 1, 0});
		c.take(0);
		c.cue({"b", 1, 0});
		check(is(c.clear(), Action::TakeOut, Slot::A) && c.readySlot() == Slot::B,
		      "clear: the ready one stays");
		check(is(c.take(0), Action::TakeIn, Slot::B, Slot::None), "take after clear: from nothing");
		check(is(c.clear(), Action::TakeOut, Slot::B), "clear: out");
		check(is(c.cue({"c", 1, 0}), Action::Prepare, Slot::B),
		      "cue after clear: into the instance that went out");
		check(c.readySlot() != c.onAirSlot(), "never ready and on air in the same instance");
		c.reset();
		check(!c.isOnAir() && !c.hasReady() && c.readySlot() == Slot::None, "reset");
	}

	{
		// The operator moves onto the title on air: nothing ready, and TAKE does not restart it.
		ChannelState c;
		c.cue({"a", 1, 0});
		c.take(0);
		c.cue({"b", 1, 0});
		c.uncue();
		check(!c.hasReady() && c.take(0).isEmpty() && c.onAirItem() == QStringLiteral("a"),
		      "uncue: nothing ready, TAKE does nothing");
		check(is(c.cue({"b", 1, 0}), Action::Prepare, Slot::B), "uncue: the free instance is still the same");
	}

	std::printf("%s: %d failure(s)\n", failures ? "FAILED" : "OK", failures);
	return failures ? 1 : 0;
}
