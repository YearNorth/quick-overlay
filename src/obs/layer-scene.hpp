// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 YearNorth
// A template's layers as OBS sources in a private scene: used by the channel (scenes A and B) and
// by the editor's preview, so what the editor shows is what TAKE puts on air.
//
// Layers without fields (bands, logos) come from a shared cache, keyed by their settings: two
// scenes showing the same band show the same source, which FlyingLayers keeps still between two
// titles. A band edited in the editor is a new source, so the one on air does not change until the
// next TAKE. Layers with fields have a source per scene, updated in place.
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
BuiltScene build(obs_scene_t *scene, const Project &project, const OverlayTemplate &tpl,
		 const QHash<QString, QString> &values, int step, SourceCache &shared, SourceCache &own,
		 const QString &ownPrefix, bool stepFades);
void clear(obs_scene_t *scene);
void showStep(const OverlayTemplate &tpl, const BuiltScene &built, int step);

// Lets go of the cached sources no scene uses any more (scenes keep their own references).
void releaseUnused(SourceCache &cache, const QSet<QString> &keep);
void releaseAll(SourceCache &cache);

} // namespace quickoverlay::layers
