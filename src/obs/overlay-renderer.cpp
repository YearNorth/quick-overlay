// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 YearNorth
#include "obs/overlay-renderer.hpp"
#include "controller/overlay-controller.hpp"
#include "obs/channel-source.hpp"

#include <obs-frontend-api.h>
#include <obs-module.h>

#include <QColor>
#include <QFileInfo>

namespace quickoverlay {

namespace {
constexpr const char *flyingLayersId = "flying_layers_transition";
constexpr uint32_t stepFadeMs = 300;

// OBS colours are 0xAABBGGRR. An unreadable colour is transparent, so a typo never shows white.
uint32_t obsColor(const QString &text)
{
	const QColor c(text);
	if (!c.isValid())
		return 0;
	return (uint32_t(c.alpha()) << 24) | (uint32_t(c.blue()) << 16) | (uint32_t(c.green()) << 8) |
	       uint32_t(c.red());
}

const char *textSourceId()
{
#ifdef _WIN32
	static const char *ids[] = {"text_gdiplus_v3", "text_gdiplus_v2", "text_gdiplus"};
#else
	static const char *ids[] = {"text_ft2_source_v2", "text_ft2_source"};
#endif
	for (const auto *id : ids)
		if (obs_source_get_display_name(id))
			return id;
	return nullptr;
}

bool hasFields(const Layer &layer)
{
	return (layer.kind == LayerKind::Text || layer.kind == LayerKind::Qr) && !fieldNames(layer.text).isEmpty();
}

// The settings of a layer's source, at the canvas scale. Sets `id` to the source type.
obs_data_t *layerSettings(const Project &project, const Layer &layer, const QHash<QString, QString> &values,
			  double scale, const char *&id)
{
	obs_data_t *settings = obs_data_create();
	switch (layer.kind) {
	case LayerKind::Text: {
		id = textSourceId();
		const FontSpec spec = project.resolveFont(layer);
		obs_data_t *font = obs_data_create();
		obs_data_set_string(font, "face", spec.family.isEmpty() ? "Arial" : spec.family.toUtf8().constData());
		obs_data_set_int(font, "size", qMax(1, qRound((spec.size > 0 ? spec.size : 40) * scale)));
		obs_data_set_int(font, "flags", (spec.bold ? OBS_FONT_BOLD : 0) | (spec.italic ? OBS_FONT_ITALIC : 0));
		obs_data_set_string(font, "style", spec.bold ? "Bold" : "Regular");
		obs_data_set_obj(settings, "font", font);
		obs_data_release(font);
		obs_data_set_string(settings, "text", fillFields(layer.text, values).toUtf8().constData());
		const uint32_t color = obsColor(project.resolveColor(layer.color));
#ifdef _WIN32
		obs_data_set_int(settings, "color", color & 0xFFFFFF);
		obs_data_set_int(settings, "opacity", qRound((color >> 24) * 100.0 / 255.0));
#else
		obs_data_set_int(settings, "color1", color);
		obs_data_set_int(settings, "color2", color);
#endif
		break;
	}
	case LayerKind::Color:
		id = "color_source_v3";
		obs_data_set_int(settings, "color", obsColor(project.resolveColor(layer.color)));
		obs_data_set_int(settings, "width", qMax(1, qRound(layer.rect.width() * scale)));
		obs_data_set_int(settings, "height", qMax(1, qRound(layer.rect.height() * scale)));
		break;
	case LayerKind::Image: {
		id = "image_source";
		QString path = layer.imagePath;
		if (path == QLatin1String("theme:logo"))
			path = project.activeTheme() ? project.activeTheme()->logoPath : QString();
		obs_data_set_string(settings, "file", path.toUtf8().constData());
		break;
	}
	case LayerKind::Qr:
		id = nullptr; // Version 1.1.
		break;
	}
	return settings;
}

void placeItem(obs_sceneitem_t *item, const Layer &layer, double scale)
{
	vec2 pos;
	vec2_set(&pos, float(layer.rect.x() * scale), float(layer.rect.y() * scale));
	obs_sceneitem_set_alignment(item, OBS_ALIGN_LEFT | OBS_ALIGN_TOP);
	obs_sceneitem_set_pos(item, &pos);
	vec2 bounds;
	vec2_set(&bounds, float(layer.rect.width() * scale), float(layer.rect.height() * scale));
	switch (layer.kind) {
	case LayerKind::Text:
		// Shrunk if too long for its box, never enlarged; left aligned, centred in height.
		obs_sceneitem_set_bounds_type(item, OBS_BOUNDS_MAX_ONLY);
		obs_sceneitem_set_bounds_alignment(item, OBS_ALIGN_LEFT);
		obs_sceneitem_set_bounds(item, &bounds);
		break;
	case LayerKind::Image:
	case LayerKind::Qr:
		obs_sceneitem_set_bounds_type(item, OBS_BOUNDS_SCALE_INNER);
		obs_sceneitem_set_bounds_alignment(item, OBS_ALIGN_CENTER);
		obs_sceneitem_set_bounds(item, &bounds);
		break;
	case LayerKind::Color:
		break; // The colour source has the box's size.
	}
}
} // namespace

OverlayRenderer::OverlayRenderer(OverlayController *controller, QObject *parent)
	: QObject(parent),
	  controller_(controller)
{
	// As EasyMatrix: a private transition never ends by itself (libobs waits for its audio, which
	// only OBS's mixer moves on), so its end is read from its time.
	settle_.setInterval(50);
	connect(&settle_, &QTimer::timeout, this, &OverlayRenderer::settle);
}

OverlayRenderer::~OverlayRenderer()
{
	shutdown();
}

bool OverlayRenderer::ensure()
{
	if (transition_)
		return true;
	transition_ = makeTransition();
	if (!transition_)
		return false;
	empty_ = obs_scene_create_private("QuickOverlay (empty)");
	a_.scene = obs_scene_create_private("QuickOverlay A");
	b_.scene = obs_scene_create_private("QuickOverlay B");
	obs_video_info video{};
	if (obs_get_video_info(&video))
		obs_transition_set_size(transition_, video.base_width, video.base_height);
	destination_ = obs_scene_get_source(empty_);
	obs_transition_set(transition_, destination_);
	channelsource::setTransition(transition_);
	return true;
}

obs_source_t *OverlayRenderer::makeTransition()
{
	obs_source_t *t = nullptr;
	// The user's own FlyingLayers, with its settings, if there is one in OBS's transitions.
	obs_frontend_source_list list{};
	obs_frontend_get_transitions(&list);
	for (size_t i = 0; i < list.sources.num && !t; ++i)
		if (strcmp(obs_source_get_id(list.sources.array[i]), flyingLayersId) == 0) {
			t = obs_source_duplicate(list.sources.array[i], "QuickOverlay transition", true);
			if (t == list.sources.array[i]) { // Not duplicable: comes back as itself.
				obs_source_release(t);
				t = nullptr;
			}
		}
	obs_frontend_source_list_free(&list);
	if (!t && obs_source_get_display_name(flyingLayersId))
		t = obs_source_create_private(flyingLayersId, "QuickOverlay transition", nullptr);
	transitionName_ = t ? QStringLiteral("FlyingLayers") : QString();
	if (!t && obs_source_get_display_name("fade_transition")) {
		t = obs_source_create_private("fade_transition", "QuickOverlay transition", nullptr);
		transitionName_ = QStringLiteral("Fade");
	}
	if (!t) {
		blog(LOG_WARNING, "[quick-overlay] no transition available");
		return nullptr;
	}
	blog(LOG_INFO, "[quick-overlay] channel transition: %s", transitionName_.toUtf8().constData());
	return t;
}

void OverlayRenderer::apply(const Actions &actions)
{
	if (!controller_ || !ensure())
		return;
	for (const auto &action : actions) {
		switch (action.kind) {
		case Action::Prepare:
			if (transitioning_)
				pending_.append(action);
			else
				prepare(action.slot, action.itemId);
			break;
		case Action::TakeIn:
			// A TAKE during a transition: the last one ends at once (libobs would do the same), so
			// the scene that was leaving can be prepared without being seen.
			if (transitioning_) {
				settle_.stop();
				obs_transition_set(transition_, destination_);
				transitioning_ = false;
			}
			// A prepare still waiting belongs to this TAKE: it goes first.
			for (const auto &p : pending_)
				prepare(p.slot, p.itemId);
			pending_.clear();
			transitionTo(obs_scene_get_source(slotScene(action.slot).scene));
			break;
		case Action::ShowStep:
			showStep(action.slot, action.step);
			break;
		case Action::TakeOut:
			transitionTo(obs_scene_get_source(empty_));
			break;
		}
	}
}

void OverlayRenderer::transitionTo(obs_source_t *destination)
{
	const Project &project = controller_->project();
	const uint32_t ms = project.channels.isEmpty() ? 800u : uint32_t(project.channels.first().transitionMs);
	destination_ = destination;
	if (ms == 0 || !obs_transition_start(transition_, OBS_TRANSITION_MODE_AUTO, ms, destination)) {
		obs_transition_set(transition_, destination);
		transitioning_ = false;
		return;
	}
	transitioning_ = true;
	settle_.start();
}

void OverlayRenderer::settle()
{
	if (!transition_ || obs_transition_get_time(transition_) < 1.0f)
		return;
	settle_.stop();
	// The destination alone: the scene that left is free again, and not shown any more.
	obs_transition_set(transition_, destination_);
	transitioning_ = false;
	const auto waiting = pending_;
	pending_.clear();
	for (const auto &p : waiting)
		prepare(p.slot, p.itemId);
}

void OverlayRenderer::clearScene(SlotScene &slot)
{
	QVector<obs_sceneitem_t *> items;
	obs_scene_enum_items(
		slot.scene,
		[](obs_scene_t *, obs_sceneitem_t *item, void *param) {
			static_cast<QVector<obs_sceneitem_t *> *>(param)->append(item);
			return true;
		},
		&items);
	for (auto *item : items)
		obs_sceneitem_remove(item);
	slot.items.clear();
	slot.itemId.clear();
	slot.templateId.clear();
}

obs_source_t *OverlayRenderer::sourceFor(const Project &project, const Layer &layer,
					 const QHash<QString, QString> &values, Slot slot, double scale)
{
	const char *id = nullptr;
	obs_data_t *settings = layerSettings(project, layer, values, scale, id);
	obs_source_t *source = nullptr;
	if (id) {
		const bool perSlot = hasFields(layer);
		// The kind is in the key: a layer that changed kind gets a new source.
		const QString key = (perSlot ? QString(slot == Slot::B ? "B:" : "A:") : QString()) + layer.id + ':' +
				    QString::number(int(layer.kind));
		auto &cache = perSlot ? own_ : shared_;
		source = cache.value(key);
		if (source) {
			obs_source_update(source, settings);
		} else {
			// The name tells FlyingLayers which layers are the same: shared ones keep theirs in A and B.
			const QString name = QStringLiteral("QuickOverlay %1%2 · %3")
						     .arg(perSlot ? (slot == Slot::B ? "B " : "A ") : "")
						     .arg(layer.name, layer.id.left(8));
			source = obs_source_create_private(id, name.toUtf8().constData(), settings);
			if (source)
				cache.insert(key, source);
		}
	} else if (layer.kind == LayerKind::Qr) {
		blog(LOG_DEBUG, "[quick-overlay] QR layers come with version 1.1");
	}
	obs_data_release(settings);
	return source;
}

void OverlayRenderer::prepare(Slot slot, const QString &itemId)
{
	const Project &project = controller_->project();
	const auto *item = project.item(itemId);
	const auto *tpl = item ? project.findTemplate(item->templateId) : nullptr;
	auto &target = slotScene(slot);
	clearScene(target);
	if (!tpl)
		return;
	obs_video_info video{};
	const double scale = obs_get_video_info(&video) && tpl->width > 0 ? double(video.base_width) / tpl->width : 1.0;
	const auto values = project.valuesFor(*item);
	for (const auto &layer : tpl->layers) {
		obs_source_t *source = sourceFor(project, layer, values, slot, scale);
		if (!source)
			continue;
		obs_sceneitem_t *sceneItem = obs_scene_add(target.scene, source);
		if (!sceneItem)
			continue;
		placeItem(sceneItem, layer, scale);
		// Layers that come and go with Continue fade in and out.
		if (layer.fromStep > 0 || layer.untilStep >= 0) {
			obs_source_t *fade = obs_source_create_private("fade_transition", nullptr, nullptr);
			for (bool show : {true, false}) {
				obs_sceneitem_set_transition(sceneItem, show, fade);
				obs_sceneitem_set_transition_duration(sceneItem, show, stepFadeMs);
			}
			obs_source_release(fade);
		}
		obs_sceneitem_set_visible(sceneItem, layer.visibleInStep(0));
		target.items.insert(layer.id, sceneItem);
	}
	target.itemId = itemId;
	target.templateId = tpl->id;
}

void OverlayRenderer::showStep(Slot slot, int step)
{
	const Project &project = controller_->project();
	const auto &target = slotScene(slot);
	const auto *tpl = project.findTemplate(target.templateId);
	if (!tpl)
		return;
	for (const auto &layer : tpl->layers)
		if (auto *item = target.items.value(layer.id))
			obs_sceneitem_set_visible(item, layer.visibleInStep(step));
}

void OverlayRenderer::reset()
{
	settle_.stop();
	pending_.clear();
	transitioning_ = false;
	if (!transition_)
		return;
	destination_ = obs_scene_get_source(empty_);
	obs_transition_set(transition_, destination_);
	clearScene(a_);
	clearScene(b_);
}

void OverlayRenderer::shutdown()
{
	settle_.stop();
	pending_.clear();
	channelsource::setTransition(nullptr);
	if (transition_) {
		obs_transition_clear(transition_);
		obs_source_release(transition_);
		transition_ = nullptr;
	}
	for (auto *slot : {&a_, &b_})
		if (slot->scene) {
			clearScene(*slot);
			obs_scene_release(slot->scene);
			slot->scene = nullptr;
		}
	if (empty_) {
		obs_scene_release(empty_);
		empty_ = nullptr;
	}
	for (auto *cache : {&shared_, &own_}) {
		for (auto *source : *cache)
			obs_source_release(source);
		cache->clear();
	}
	destination_ = nullptr;
	transitioning_ = false;
}

} // namespace quickoverlay
