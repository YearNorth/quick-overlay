/*
QuickOverlay
Copyright (C) 2026 YearNorth

This program is free software; you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation; either version 2 of the License, or
(at your option) any later version.

This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.

You should have received a copy of the GNU General Public License along
with this program. If not, see <https://www.gnu.org/licenses/>
*/

#include <obs-module.h>
#include <obs-frontend-api.h>

#include <QMetaObject>
#include <QPointer>

#include "controller/overlay-controller.hpp"
#include "obs/channel-source.hpp"
#include "obs/integration.hpp"
#include "obs/overlay-hub.hpp"
#include "obs/remote.hpp"
#include "ui/overlay-dock.hpp"

OBS_DECLARE_MODULE()
// The locale functions are in obs/locale.cpp: the words are built into the plugin.

MODULE_EXPORT const char *obs_module_name(void)
{
	return "QuickOverlay";
}

MODULE_EXPORT const char *obs_module_description(void)
{
	return obs_module_text("QuickOverlay.Description");
}

namespace {

using quickoverlay::OverlayController;

constexpr const char *kDockId = "yearnorth-quickoverlay-dock";
QPointer<OverlayController> controller;
QPointer<quickoverlay::OverlayHub> renderer;
QPointer<quickoverlay::OverlayDock> dock;
bool registered = false;
// Key of the project in the scene collection: templates and rundown belong to the show.
constexpr const char *kConfigKey = "quick-overlay";
// Key of the hotkey bindings, saved with the collection like OBS's own frontend hotkeys.
constexpr const char *kHotkeysKey = "quick-overlay-hotkeys";

// The director's commands as OBS hotkeys: Settings → Hotkeys, and Stream Deck through OBS.
struct Command {
	const char *name; // Stable: the saved bindings refer to it.
	const char *textKey;
	void (OverlayController::*run)();
	obs_hotkey_id id = OBS_INVALID_HOTKEY_ID;
};
Command commands[] = {
	{"quick_overlay.take", "Hotkey.Take", &OverlayController::take},
	{"quick_overlay.continue", "Hotkey.Continue", &OverlayController::continueStep},
	{"quick_overlay.clear", "Hotkey.Clear", &OverlayController::clear},
	{"quick_overlay.next", "Hotkey.Next", &OverlayController::next},
	{"quick_overlay.previous", "Hotkey.Previous", &OverlayController::previous},
};

void on_hotkey(void *data, obs_hotkey_id, obs_hotkey_t *, bool pressed)
{
	if (!pressed || !controller)
		return;
	auto *command = static_cast<Command *>(data);
	// OBS calls hotkeys on its own thread: the show runs on the Qt thread.
	QMetaObject::invokeMethod(controller, [command] {
		if (controller)
			(controller->*(command->run))();
	});
}

void on_save_load(obs_data_t *data, bool saving, void *)
{
	if (!controller)
		return;
	if (saving) {
		obs_data_set_string(data, kConfigKey, controller->project().toJson().constData());
		obs_data_t *hotkeys = obs_data_create();
		for (const auto &c : commands) {
			obs_data_array_t *keys = obs_hotkey_save(c.id);
			obs_data_set_array(hotkeys, c.name, keys);
			obs_data_array_release(keys);
		}
		obs_data_set_obj(data, kHotkeysKey, hotkeys);
		obs_data_release(hotkeys);
		return;
	}
	// A collection without QuickOverlay gets the defaults: one theme, one channel, one lower third.
	controller->loadProject(quickoverlay::Project::fromJson(QByteArray(obs_data_get_string(data, kConfigKey))));
	obs_data_t *hotkeys = obs_data_get_obj(data, kHotkeysKey);
	for (const auto &c : commands) {
		obs_data_array_t *keys = hotkeys ? obs_data_get_array(hotkeys, c.name) : nullptr;
		obs_hotkey_load(c.id, keys); // No array: the command has no keys in this collection.
		obs_data_array_release(keys);
	}
	obs_data_release(hotkeys);
}

void on_frontend_event(enum obs_frontend_event event, void *)
{
	if (!controller)
		return;
	controller->handleFrontendEvent(event);
	// Scenes and sources of the outgoing collection are let go at CLEANUP, as EasyMatrix does; at
	// EXIT everything of ours is released before libobs checks that nothing is held.
	if (event == OBS_FRONTEND_EVENT_SCENE_COLLECTION_CLEANUP) {
		if (renderer)
			renderer->reset();
		// The outgoing collection is saved already. Forget its rundown and hotkeys: OBS does not
		// call the load for a new collection, and would save the outgoing ones into it.
		controller->forgetProject();
		for (const auto &c : commands)
			obs_hotkey_load(c.id, nullptr);
	}
	// The channel's own transition, or the one chosen in OBS when it has none.
	const bool transitions = event == OBS_FRONTEND_EVENT_TRANSITION_CHANGED ||
				 event == OBS_FRONTEND_EVENT_TRANSITION_LIST_CHANGED ||
				 event == OBS_FRONTEND_EVENT_SCENE_COLLECTION_CHANGED ||
				 event == OBS_FRONTEND_EVENT_FINISHED_LOADING;
	if (renderer && transitions)
		renderer->followTransition();
	if (dock && transitions)
		dock->refreshTransition();
	if (event == OBS_FRONTEND_EVENT_EXIT) {
		// First: no remote request may reach the panel from now on, while obs-websocket is
		// still loaded (it goes at module unload, maybe before this plugin).
		quickoverlay::remote::shutdown(true);
		quickoverlay::integration::uninstall();
		if (dock)
			dock->shutdown();
		if (renderer)
			renderer->shutdown();
		obs_frontend_remove_save_callback(on_save_load, nullptr);
		obs_frontend_remove_event_callback(on_frontend_event, nullptr);
		registered = false;
	}
}

} // namespace

bool obs_module_load(void)
{
	quickoverlay::channelsource::registerSource();
	// The preset themes carry names in OBS's language.
	QHash<QString, QString> names;
	for (const auto &key : quickoverlay::presetThemeKeys())
		names.insert(key, QString::fromUtf8(
					  obs_module_text((QByteArray("Theme.Preset.") + key.toLatin1()).constData())));
	quickoverlay::setPresetThemeNames(names);
	// The preset templates' names and fixed captions, in OBS's language too.
	QHash<QString, QString> texts;
	for (const auto &key : quickoverlay::presetTemplateKeys())
		texts.insert(QStringLiteral("template.") + key,
			     QString::fromUtf8(
				     obs_module_text((QByteArray("Template.Preset.") + key.toLatin1()).constData())));
	for (const char *label : {"label.next", "label.question"})
		texts.insert(QString::fromLatin1(label),
			     QString::fromUtf8(obs_module_text((QByteArray("Template.") + label).constData())));
	quickoverlay::setPresetTemplateTexts(texts);
	controller = new OverlayController;
	renderer = new quickoverlay::OverlayHub(controller, controller);
	QObject::connect(controller, &OverlayController::channelActions, renderer,
			 &quickoverlay::OverlayHub::apply);
	QObject::connect(controller, &OverlayController::transitionChosen, renderer,
			 &quickoverlay::OverlayHub::followTransition);
	dock = new quickoverlay::OverlayDock(controller);
	dock->setRenderer(renderer);
	if (!obs_frontend_add_dock_by_id(kDockId, obs_module_text("QuickOverlay.DockTitle"), dock)) {
		blog(LOG_ERROR, "[quick-overlay] failed to register dock '%s'", kDockId);
		delete dock;
		delete controller;
		return false;
	}
	for (auto &c : commands)
		c.id = obs_hotkey_register_frontend(c.name, obs_module_text(c.textKey), on_hotkey, &c);
	// Lists read and rundown changes are saved with the collection.
	QObject::connect(controller, &OverlayController::configurationChanged, [] { obs_frontend_save(); });
	obs_frontend_add_save_callback(on_save_load, nullptr);
	obs_frontend_add_event_callback(on_frontend_event, nullptr);
	registered = true;
	// For EasyMatrix's presets: titles prepared at a recall and put on air by its TAKE.
	quickoverlay::integration::install(controller);
	// For remote controls on obs-websocket (docs/INTEGRATION.md); registered at post load.
	quickoverlay::remote::install(controller);
	blog(LOG_INFO, "[quick-overlay] %s loaded (built for OBS %s)", QUICKOVERLAY_VERSION, QUICKOVERLAY_TESTED_OBS);
	return true;
}

// obs-websocket's vendors are registered only here, once every module is loaded (its header says so).
void obs_module_post_load(void)
{
	quickoverlay::remote::registerVendor();
}

void obs_module_unload(void)
{
	quickoverlay::remote::shutdown(false); // Normally done at EXIT, with obs-websocket still there.
	if (registered) {
		obs_frontend_remove_save_callback(on_save_load, nullptr);
		obs_frontend_remove_event_callback(on_frontend_event, nullptr);
		obs_frontend_remove_dock(kDockId);
		registered = false;
	}
	for (auto &c : commands)
		if (c.id != OBS_INVALID_HOTKEY_ID) {
			obs_hotkey_unregister(c.id);
			c.id = OBS_INVALID_HOTKEY_ID;
		}
	quickoverlay::integration::uninstall();
	if (renderer)
		renderer->shutdown();
	if (controller)
		controller->shutdown();
	delete dock;
	delete controller;
}
