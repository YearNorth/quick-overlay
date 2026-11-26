// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 YearNorth
// The "QuickOverlay" source: what the operator adds to the scenes where titles belong. It draws the
// channel's private transition, so the titles go wherever the scene goes: OBS's Program, and with
// EasyMatrix only the outputs whose scene contains it (the LED wall's scene does not).
//
// Without QuickOverlay's channel running it draws nothing and has the canvas size.
#pragma once

#include <obs.h>

namespace quickoverlay::channelsource {

inline constexpr const char *id = "quick_overlay_channel";

void registerSource();
// What every channel source draws: the channel's transition, or nothing. Held weakly, so a source
// never keeps it alive; any thread may draw while the UI thread changes it.
void setTransition(obs_source_t *transition);

} // namespace quickoverlay::channelsource
