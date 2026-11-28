// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 YearNorth
// QuickOverlay for the other plugins of the suite, through OBS's own proc handler and signals: no
// shared library, nothing to link, and nothing happens when no one calls. EasyMatrix's presets use
// it to prepare a title when a preset is recalled and to put it on air with their TAKE. The calls
// and their meaning are in docs/INTEGRATION.md; model/integration.hpp builds what they return.
#pragma once

namespace quickoverlay {

class OverlayController;

namespace integration {

// Registers the calls and the signal on OBS's global handlers, for this controller.
void install(OverlayController *controller);
// The controller is going: the calls answer as if QuickOverlay had nothing (OBS has no way to
// remove a proc handler call).
void uninstall();

} // namespace integration
} // namespace quickoverlay
