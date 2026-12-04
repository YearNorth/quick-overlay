// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 YearNorth
// The "QuickOverlay" source: what the operator adds to the scenes where titles belong. It draws a
// channel's private transition, so the titles go wherever the scene goes: OBS's Program, and with
// EasyMatrix only the outputs whose scene contains it (the LED wall's scene does not).
//
// Since 1.2.0 a source has a theme in its properties: "Follow Rundown" (empty, the default: each
// row's theme, as before) or one of the themes. Each theme asked by some source has a channel of its
// own (overlay-hub.hpp), moved by the same TAKE, Continue and Clear; a source draws the channel of
// its theme, or the Rundown's while that one does not exist (just asked, or the theme was deleted).
//
// Without QuickOverlay's channel running it draws nothing and has the canvas size.
#pragma once

#include <obs.h>

#include <QSet>
#include <QString>
#include <QVector>

namespace quickoverlay::channelsource {

inline constexpr const char *id = "quick_overlay_channel";
// The source's setting: a theme id, or empty for "Follow Rundown".
inline constexpr const char *themeSetting = "theme";

void registerSource();
// What the sources of `themeKey` draw: that channel's transition, or nothing. Empty key: the
// Rundown's channel. Held weakly, so a source never keeps it alive; any thread may draw while the
// UI thread changes it.
void setTransition(const QString &themeKey, obs_source_t *transition);
// The themes the sources ask for now, the Rundown's (empty) left out. Any thread.
QSet<QString> wantedThemes();

// The themes the properties list, id and name in order: published by the UI thread.
struct ThemeName {
	QString id;
	QString name;
};
void publishThemes(const QVector<ThemeName> &themes);

} // namespace quickoverlay::channelsource
