// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 YearNorth
// What QuickOverlay tells the other plugins of the suite, EasyMatrix's presets first: the rundown
// items by stable id, which one is ready and which one is on air. Without OBS, so it is tested on its
// own; obs/integration.hpp puts it behind OBS's proc handler. See docs/INTEGRATION.md.
#pragma once

#include "model/project.hpp"

#include <QByteArray>
#include <QString>

namespace quickoverlay::integration {

// Raised only when a call or a field changes meaning; new fields keep the version.
constexpr int apiVersion = 1;

// {"api":1,"ready":"<id>","onAir":"<id>","items":[{"id","title","template"}…]}, in rundown order.
QByteArray stateJson(const Project &project, const QString &readyId, const QString &onAirId);

} // namespace quickoverlay::integration
