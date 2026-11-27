// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 YearNorth
// A template's layers as OBS sources in a private scene: used by the channel (scenes A and B) and
// by the editor's preview, so what the editor shows is what TAKE puts on air.
//
// Every layer comes from a shared cache, keyed by what it shows (settings, corners, opacity): two
// scenes showing the same band, or the same name, show the same source, which FlyingLayers keeps
// still between two titles and through an update on air. A layer edited in the editor is a new
// source, so the one on air does not change until the next TAKE.
#pragma once

#include "model/project.hpp"

#include <obs.h>

#include <QHash>
#include <QSet>
#include <QString>

namespace quickoverlay::layers {

using SourceCache = QHash<QString, obs_source_t *>;

struct BuiltScene {
	QHash<QString, obs_sceneitem_t *> items; // By layer id; the scene holds them.
	QSet<QString> sharedKeys;                // The shared sources it uses.
};

// Template pixels to canvas pixels.
double canvasScale(const OverlayTemplate &tpl);

// Empties `scene` and adds the template's layers, from the bottom up, showing `step`. With
// `stepFades`, layers that come and go with Continue fade in and out.
// `theme`: the item's (Project::themeFor), or the event's when null.
BuiltScene build(obs_scene_t *scene, const Project &project, const OverlayTemplate &tpl,
		 const QHash<QString, QString> &values, int step, const Theme *theme, SourceCache &shared,
		 bool stepFades);
void clear(obs_scene_t *scene);
void showStep(const OverlayTemplate &tpl, const BuiltScene &built, int step);

// Lets go of the cached sources no scene uses any more (scenes keep their own references).
void releaseUnused(SourceCache &cache, const QSet<QString> &keep);
void releaseAll(SourceCache &cache);

} // namespace quickoverlay::layers
