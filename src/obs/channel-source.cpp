// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 YearNorth
#include "obs/channel-source.hpp"

#include <obs-module.h>

#include <QHash>

#include <mutex>

namespace quickoverlay::channelsource {

namespace {
struct Instance {
	obs_source_t *source = nullptr;
	QString theme; // Empty: Follow Rundown.
};

std::mutex mutex;
QHash<QString, obs_weak_source_t *> transitions; // By theme key; "" is the Rundown's channel.
QSet<Instance *> instances;                      // Every live source.
QVector<ThemeName> themeNames;

// A strong reference to the transition a source draws, or nullptr; the caller releases it. A theme
// without a channel of its own (yet) draws the Rundown's.
obs_source_t *transitionFor(Instance *instance)
{
	std::lock_guard<std::mutex> lock(mutex);
	obs_weak_source_t *weak = transitions.value(instance->theme, nullptr);
	if (!weak)
		weak = transitions.value(QString(), nullptr);
	return weak ? obs_weak_source_get_source(weak) : nullptr;
}

uint32_t canvasWidth()
{
	obs_video_info video{};
	return obs_get_video_info(&video) ? video.base_width : 0;
}

uint32_t canvasHeight()
{
	obs_video_info video{};
	return obs_get_video_info(&video) ? video.base_height : 0;
}

const char *getName(void *)
{
	return obs_module_text("Source.Channel");
}

void *create(obs_data_t *settings, obs_source_t *source)
{
	auto *instance = new Instance;
	instance->source = source;
	instance->theme = QString::fromUtf8(obs_data_get_string(settings, themeSetting));
	std::lock_guard<std::mutex> lock(mutex);
	instances.insert(instance);
	return instance;
}

void destroy(void *data)
{
	auto *instance = static_cast<Instance *>(data);
	{
		std::lock_guard<std::mutex> lock(mutex);
		instances.remove(instance);
	}
	delete instance;
}

void update(void *data, obs_data_t *settings)
{
	const QString theme = QString::fromUtf8(obs_data_get_string(settings, themeSetting));
	std::lock_guard<std::mutex> lock(mutex);
	static_cast<Instance *>(data)->theme = theme;
}

void getDefaults(obs_data_t *settings)
{
	obs_data_set_default_string(settings, themeSetting, "");
}

obs_properties_t *getProperties(void *data)
{
	QString chosen;
	QVector<ThemeName> themes;
	{
		std::lock_guard<std::mutex> lock(mutex);
		if (data)
			chosen = static_cast<Instance *>(data)->theme;
		themes = themeNames;
	}
	obs_properties_t *props = obs_properties_create();
	obs_property_t *list = obs_properties_add_list(props, themeSetting, obs_module_text("Source.Theme"),
						       OBS_COMBO_TYPE_LIST, OBS_COMBO_FORMAT_STRING);
	obs_property_list_add_string(list, obs_module_text("Source.Theme.Rundown"), "");
	bool known = false;
	for (const ThemeName &theme : themes) {
		obs_property_list_add_string(list, theme.name.toUtf8().constData(), theme.id.toUtf8().constData());
		known = known || theme.id == chosen;
	}
	// A theme deleted since: listed, greyed, so the choice does not change by itself; the source
	// shows each row's theme meanwhile.
	if (!chosen.isEmpty() && !known) {
		const size_t at = obs_property_list_add_string(list, obs_module_text("Source.Theme.Missing"),
							       chosen.toUtf8().constData());
		obs_property_list_item_disable(list, at, true);
	}
	obs_property_set_long_description(list, obs_module_text("Source.Theme.Tip"));
	return props;
}

uint32_t getWidth(void *)
{
	return canvasWidth();
}

uint32_t getHeight(void *)
{
	return canvasHeight();
}

void videoRender(void *data, gs_effect_t *)
{
	if (obs_source_t *t = transitionFor(static_cast<Instance *>(data))) {
		obs_source_video_render(t);
		obs_source_release(t);
	}
}

// The transition, and through it the scenes and their sources, is shown and active when this
// source is: as for a nested scene.
void enumActive(void *data, obs_source_enum_proc_t callback, void *param)
{
	auto *instance = static_cast<Instance *>(data);
	if (obs_source_t *t = transitionFor(instance)) {
		callback(instance->source, t, param);
		obs_source_release(t);
	}
}
} // namespace

void registerSource()
{
	obs_source_info info{};
	info.id = id;
	info.type = OBS_SOURCE_TYPE_INPUT;
	info.output_flags = OBS_SOURCE_VIDEO | OBS_SOURCE_CUSTOM_DRAW;
	info.get_name = getName;
	info.create = create;
	info.destroy = destroy;
	info.update = update;
	info.get_defaults = getDefaults;
	info.get_properties = getProperties;
	info.get_width = getWidth;
	info.get_height = getHeight;
	info.video_render = videoRender;
	info.enum_active_sources = enumActive;
	info.icon_type = OBS_ICON_TYPE_TEXT;
	obs_register_source(&info);
}

void setTransition(const QString &themeKey, obs_source_t *t)
{
	obs_weak_source_t *weak = t ? obs_source_get_weak_source(t) : nullptr;
	std::lock_guard<std::mutex> lock(mutex);
	obs_weak_source_release(transitions.take(themeKey));
	if (weak)
		transitions.insert(themeKey, weak);
}

QSet<QString> wantedThemes()
{
	std::lock_guard<std::mutex> lock(mutex);
	QSet<QString> out;
	for (const Instance *instance : std::as_const(instances))
		if (!instance->theme.isEmpty())
			out.insert(instance->theme);
	return out;
}

void publishThemes(const QVector<ThemeName> &themes)
{
	std::lock_guard<std::mutex> lock(mutex);
	themeNames = themes;
}

} // namespace quickoverlay::channelsource
