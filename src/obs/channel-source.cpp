// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 YearNorth
#include "obs/channel-source.hpp"

#include <obs-module.h>

#include <mutex>

namespace quickoverlay::channelsource {

namespace {
std::mutex mutex;
obs_weak_source_t *current = nullptr;

// A strong reference to the transition, or nullptr; the caller releases it.
obs_source_t *transition()
{
	std::lock_guard<std::mutex> lock(mutex);
	return current ? obs_weak_source_get_source(current) : nullptr;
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

void *create(obs_data_t *, obs_source_t *source)
{
	return source; // No state of its own: every channel source shows the same channel.
}

void destroy(void *) {}

uint32_t getWidth(void *)
{
	return canvasWidth();
}

uint32_t getHeight(void *)
{
	return canvasHeight();
}

void videoRender(void *, gs_effect_t *)
{
	if (obs_source_t *t = transition()) {
		obs_source_video_render(t);
		obs_source_release(t);
	}
}

// The transition, and through it the scenes and their sources, is shown and active when this
// source is: as for a nested scene.
void enumActive(void *data, obs_source_enum_proc_t callback, void *param)
{
	if (obs_source_t *t = transition()) {
		callback(static_cast<obs_source_t *>(data), t, param);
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
	info.get_width = getWidth;
	info.get_height = getHeight;
	info.video_render = videoRender;
	info.enum_active_sources = enumActive;
	info.icon_type = OBS_ICON_TYPE_TEXT;
	obs_register_source(&info);
}

void setTransition(obs_source_t *t)
{
	obs_weak_source_t *weak = t ? obs_source_get_weak_source(t) : nullptr;
	std::lock_guard<std::mutex> lock(mutex);
	obs_weak_source_release(current);
	current = weak;
}

} // namespace quickoverlay::channelsource
