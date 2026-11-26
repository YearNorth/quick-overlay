// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 YearNorth
#include "obs/layer-scene.hpp"

#include <obs-module.h>

#include <cstring>

#include <QColor>
#include <QCryptographicHash>
#include <QDir>
#include <QFileInfo>
#include <QImage>
#include <QPainter>
#include <QVector>

#include <algorithm>

namespace quickoverlay::layers {

namespace {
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

// A shape drawn once and kept as a PNG in the plugin's configuration folder, named by what it is:
// a rounded rectangle in a colour (colour layers), or white for the corners' mask (image layers).
QString shapeFile(const QSize &size, const QColor &color, double radius)
{
	if (size.isEmpty())
		return {};
	const QByteArray what = QByteArray::number(size.width()) + 'x' + QByteArray::number(size.height()) + ':' +
				QByteArray::number(color.rgba()) + ':' + QByteArray::number(radius, 'f', 2);
	char *folder = obs_module_config_path("shapes");
	const QString dir = QString::fromUtf8(folder ? folder : "");
	bfree(folder);
	if (dir.isEmpty() || !QDir().mkpath(dir))
		return {};
	const QString path = dir + QStringLiteral("/%1.png").arg(QString::fromLatin1(
					   QCryptographicHash::hash(what, QCryptographicHash::Sha1).toHex().left(16)));
	if (QFileInfo::exists(path))
		return path;
	QImage image(size, QImage::Format_ARGB32_Premultiplied);
	image.fill(Qt::transparent);
	QPainter painter(&image);
	painter.setRenderHint(QPainter::Antialiasing);
	painter.setPen(Qt::NoPen);
	painter.setBrush(color);
	const double r = std::min(radius, std::min(size.width(), size.height()) / 2.0);
	painter.drawRoundedRect(QRectF(QPointF(0, 0), QSizeF(size)), r, r);
	painter.end();
	return image.save(path, "PNG") ? path : QString();
}

const char *filterId(const char *v2, const char *v1)
{
	return obs_source_get_display_name(v2) ? v2 : obs_source_get_display_name(v1) ? v1 : nullptr;
}

// Adds, updates or (with no settings) removes one of our filters on a source.
void setFilter(obs_source_t *source, const char *name, const char *id, obs_data_t *settings)
{
	obs_source_t *filter = obs_source_get_filter_by_name(source, name);
	if (!settings || !id) {
		if (filter) {
			obs_source_filter_remove(source, filter);
			obs_source_release(filter);
		}
		return;
	}
	if (filter) {
		obs_source_update(filter, settings);
		obs_source_release(filter);
		return;
	}
	filter = obs_source_create_private(id, name, settings);
	if (filter) {
		obs_source_filter_add(source, filter);
		obs_source_release(filter);
	}
}

// Opacity for every kind; rounded corners on images through an alpha mask (a colour layer with
// corners is already a rounded image).
void applyEffects(obs_source_t *source, const Layer &layer, double scale)
{
	const char *colorFilter = filterId("color_filter_v2", "color_filter");
	if (layer.opacity < 100 && colorFilter) {
		obs_data_t *settings = obs_data_create();
		// Version 2 takes 0 to 1, version 1 a percentage.
		if (strcmp(colorFilter, "color_filter_v2") == 0)
			obs_data_set_double(settings, "opacity", layer.opacity / 100.0);
		else
			obs_data_set_int(settings, "opacity", layer.opacity);
		setFilter(source, "QuickOverlay opacity", colorFilter, settings);
		obs_data_release(settings);
	} else {
		setFilter(source, "QuickOverlay opacity", nullptr, nullptr);
	}

	QString mask;
	if (layer.kind == LayerKind::Image && layer.radius > 0) {
		// The mask has the image's own size: the radius is what the box shows, back to its pixels.
		const QSize native(int(obs_source_get_width(source)), int(obs_source_get_height(source)));
		if (!native.isEmpty()) {
			const double shown = std::min(layer.rect.width() * scale / native.width(),
						      layer.rect.height() * scale / native.height());
			mask = shapeFile(native, Qt::white, layer.radius * scale / std::max(shown, 0.0001));
		}
	}
	const char *maskFilter = filterId("mask_filter_v2", "mask_filter");
	if (!mask.isEmpty() && maskFilter) {
		obs_data_t *settings = obs_data_create();
		obs_data_set_string(settings, "type", "mask_alpha_filter.effect");
		obs_data_set_string(settings, "image_path", mask.toUtf8().constData());
		obs_data_set_bool(settings, "stretch", true);
		setFilter(source, "QuickOverlay corners", maskFilter, settings);
		obs_data_release(settings);
	} else {
		setFilter(source, "QuickOverlay corners", nullptr, nullptr);
	}
}

bool hasFields(const Layer &layer)
{
	return (layer.kind == LayerKind::Text || layer.kind == LayerKind::Qr) && !fieldNames(layer.text).isEmpty();
}

// The settings of a layer's source, at the canvas scale. Sets `id` to the source type, or nullptr.
obs_data_t *layerSettings(const Project &project, const Layer &layer, const QHash<QString, QString> &values,
			  double scale, const char *&id)
{
	obs_data_t *settings = obs_data_create();
	id = nullptr;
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
	case LayerKind::Color: {
		const QSize size(qMax(1, qRound(layer.rect.width() * scale)),
				 qMax(1, qRound(layer.rect.height() * scale)));
		if (layer.radius > 0) {
			// Rounded: the shape drawn once as an image of the box's size.
			id = "image_source";
			const QString file =
				shapeFile(size, QColor(project.resolveColor(layer.color)), layer.radius * scale);
			obs_data_set_string(settings, "file", file.toUtf8().constData());
			break;
		}
		id = "color_source_v3";
		obs_data_set_int(settings, "color", obsColor(project.resolveColor(layer.color)));
		obs_data_set_int(settings, "width", size.width());
		obs_data_set_int(settings, "height", size.height());
		break;
	}
	case LayerKind::Image: {
		id = "image_source";
		QString path = layer.imagePath;
		if (path == QLatin1String("theme:logo"))
			path = project.activeTheme() ? project.activeTheme()->logoPath : QString();
		obs_data_set_string(settings, "file", path.toUtf8().constData());
		break;
	}
	case LayerKind::Qr:
		break; // Version 1.1.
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

// The source of a layer: from the shared cache by its settings, or this scene's own.
obs_source_t *sourceFor(const Project &project, const Layer &layer, const QHash<QString, QString> &values, double scale,
			SourceCache &shared, SourceCache &own, const QString &ownPrefix, QSet<QString> &sharedKeys)
{
	const char *id = nullptr;
	obs_data_t *settings = layerSettings(project, layer, values, scale, id);
	obs_source_t *source = nullptr;
	if (id) {
		const QString kind = QString::number(int(layer.kind));
		if (hasFields(layer)) {
			const QString key = ownPrefix + layer.id + ':' + kind;
			source = own.value(key);
			if (source) {
				obs_source_update(source, settings);
			} else {
				const QString name = QStringLiteral("QuickOverlay %1%2 · %3")
							     .arg(ownPrefix, layer.name, layer.id.left(8));
				source = obs_source_create_private(id, name.toUtf8().constData(), settings);
				if (source)
					own.insert(key, source);
			}
		} else {
			// The same settings, the same source: in A, in B and in the next title.
			// Corners and opacity are filters, not settings: they make another source too.
			const QByteArray json = QByteArray(obs_data_get_json(settings)) + "|r" +
						QByteArray::number(layer.radius) + "|o" +
						QByteArray::number(layer.opacity);
			const QString key =
				layer.id + ':' + kind + ':' +
				QString::fromLatin1(
					QCryptographicHash::hash(json, QCryptographicHash::Sha1).toHex().left(12));
			source = shared.value(key);
			if (!source) {
				// The name tells FlyingLayers which layers are the same.
				const QString name = QStringLiteral("QuickOverlay %1 · %2")
							     .arg(layer.name, key.mid(layer.id.size() + 1));
				source = obs_source_create_private(id, name.toUtf8().constData(), settings);
				if (source)
					shared.insert(key, source);
			}
			if (source)
				sharedKeys.insert(key);
		}
	}
	obs_data_release(settings);
	if (source)
		applyEffects(source, layer, scale);
	return source;
}
} // namespace

double canvasScale(const OverlayTemplate &tpl)
{
	obs_video_info video{};
	return obs_get_video_info(&video) && tpl.width > 0 ? double(video.base_width) / tpl.width : 1.0;
}

void clear(obs_scene_t *scene)
{
	QVector<obs_sceneitem_t *> items;
	obs_scene_enum_items(
		scene,
		[](obs_scene_t *, obs_sceneitem_t *item, void *param) {
			static_cast<QVector<obs_sceneitem_t *> *>(param)->append(item);
			return true;
		},
		&items);
	for (auto *item : items)
		obs_sceneitem_remove(item);
}

BuiltScene build(obs_scene_t *scene, const Project &project, const OverlayTemplate &tpl,
		 const QHash<QString, QString> &values, int step, SourceCache &shared, SourceCache &own,
		 const QString &ownPrefix, bool stepFades)
{
	BuiltScene built;
	clear(scene);
	const double scale = canvasScale(tpl);
	for (const auto &layer : tpl.layers) {
		obs_source_t *source =
			sourceFor(project, layer, values, scale, shared, own, ownPrefix, built.sharedKeys);
		if (!source)
			continue;
		obs_sceneitem_t *item = obs_scene_add(scene, source);
		if (!item)
			continue;
		placeItem(item, layer, scale);
		if (stepFades && (layer.fromStep > 0 || layer.untilStep >= 0)) {
			obs_source_t *fade = obs_source_create_private("fade_transition", nullptr, nullptr);
			for (bool show : {true, false}) {
				obs_sceneitem_set_transition(item, show, fade);
				obs_sceneitem_set_transition_duration(item, show, stepFadeMs);
			}
			obs_source_release(fade);
		}
		obs_sceneitem_set_visible(item, layer.visibleInStep(step));
		built.items.insert(layer.id, item);
	}
	return built;
}

void showStep(const OverlayTemplate &tpl, const BuiltScene &built, int step)
{
	for (const auto &layer : tpl.layers)
		if (auto *item = built.items.value(layer.id))
			obs_sceneitem_set_visible(item, layer.visibleInStep(step));
}

void releaseUnused(SourceCache &cache, const QSet<QString> &keep)
{
	for (auto i = cache.begin(); i != cache.end();) {
		if (keep.contains(i.key())) {
			++i;
			continue;
		}
		obs_source_release(i.value());
		i = cache.erase(i);
	}
}

void releaseAll(SourceCache &cache)
{
	for (auto *source : cache)
		obs_source_release(source);
	cache.clear();
}

} // namespace quickoverlay::layers
