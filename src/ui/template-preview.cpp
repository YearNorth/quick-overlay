// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 YearNorth
#include "ui/template-preview.hpp"

#include <obs-module.h>

#include <QKeyEvent>
#include <QMouseEvent>

#include <algorithm>
#include <cmath>

namespace quickoverlay {

namespace {
constexpr uint32_t ground = 0xFF5A5A5A;    // Mid grey: dark and light titles both show.
constexpr uint32_t outside = 0xFF231F1C;   // The panel's background, #1c1f23 in ABGR.
constexpr uint32_t selection = 0xFFE07F4C; // #4c7fe0, the panel's accent.
constexpr float handlePoints = 10.0f;

QRectF fitAspect(double width, double height, double aspect)
{
	if (width <= 0 || height <= 0 || aspect <= 0)
		return {};
	double w = width;
	double h = width / aspect;
	if (h > height) {
		h = height;
		w = height * aspect;
	}
	return {(width - w) / 2.0, (height - h) / 2.0, w, h};
}

void fillRect(float x, float y, float width, float height, uint32_t abgr)
{
	if (width <= 0 || height <= 0)
		return;
	gs_effect_t *solid = obs_get_base_effect(OBS_EFFECT_SOLID);
	gs_eparam_t *color = gs_effect_get_param_by_name(solid, "color");
	vec4 value;
	vec4_from_rgba(&value, abgr);
	gs_effect_set_vec4(color, &value);
	gs_matrix_push();
	gs_matrix_translate3f(x, y, 0.0f);
	while (gs_effect_loop(solid, "Solid"))
		gs_draw_sprite(nullptr, 0, uint32_t(width), uint32_t(height));
	gs_matrix_pop();
}
} // namespace

// ---- PreviewScene ------------------------------------------------------------------------------

PreviewScene::PreviewScene()
{
	scene_ = obs_scene_create_private("QuickOverlay preview");
	// Shown while the editor is open: image sources load and texts draw as on air.
	obs_source_inc_showing(obs_scene_get_source(scene_));
}

PreviewScene::~PreviewScene()
{
	obs_source_dec_showing(obs_scene_get_source(scene_));
	layers::clear(scene_);
	obs_scene_release(scene_);
	layers::releaseAll(shared_);
	layers::releaseAll(own_);
}

void PreviewScene::build(const Project &project, const OverlayTemplate &tpl, const QHash<QString, QString> &values,
			 int step)
{
	const auto built =
		layers::build(scene_, project, tpl, values, step, shared_, own_, QStringLiteral("P "), false);
	layers::releaseUnused(shared_, built.sharedKeys);
}

// ---- TemplatePreview ---------------------------------------------------------------------------

TemplatePreview::TemplatePreview(QWidget *parent) : RenderSurface(parent)
{
	setFocusPolicy(Qt::ClickFocus);
	setMouseTracking(false);
	setMinimumSize(320, 180);
}

TemplatePreview::~TemplatePreview()
{
	shutdownDisplay(); // Before the members render() reads.
	std::lock_guard<std::mutex> lock(mutex_);
	obs_weak_source_release(scene_);
	scene_ = nullptr;
}

void TemplatePreview::setContent(obs_source_t *scene, const OverlayTemplate &tpl, int step)
{
	tpl_ = tpl;
	step_ = step;
	std::lock_guard<std::mutex> lock(mutex_);
	obs_weak_source_release(scene_);
	scene_ = scene ? obs_source_get_weak_source(scene) : nullptr;
	templateSize_ = QSizeF(std::max(1, tpl.width), std::max(1, tpl.height));
	const int i = indexOf(selected_);
	selectedRect_ = i >= 0 ? tpl_.layers[i].rect : QRectF();
}

void TemplatePreview::setSelected(const QString &layerId)
{
	selected_ = layerId;
	const int i = indexOf(layerId);
	std::lock_guard<std::mutex> lock(mutex_);
	selectedRect_ = i >= 0 ? tpl_.layers[i].rect : QRectF();
}

int TemplatePreview::indexOf(const QString &layerId) const
{
	for (int i = 0; i < tpl_.layers.size(); ++i)
		if (tpl_.layers[i].id == layerId)
			return i;
	return -1;
}

QRectF TemplatePreview::area() const
{
	return fitAspect(width(), height(), double(std::max(1, tpl_.width)) / std::max(1, tpl_.height));
}

QPointF TemplatePreview::toTemplate(const QPointF &p) const
{
	const QRectF a = area();
	if (a.isEmpty())
		return {};
	return {(p.x() - a.x()) / a.width() * tpl_.width, (p.y() - a.y()) / a.height() * tpl_.height};
}

void TemplatePreview::render(uint32_t width, uint32_t height)
{
	obs_source_t *scene = nullptr;
	QRectF selected;
	QSizeF size;
	{
		std::lock_guard<std::mutex> lock(mutex_);
		scene = scene_ ? obs_weak_source_get_source(scene_) : nullptr;
		selected = selectedRect_;
		size = templateSize_;
	}
	fillRect(0, 0, float(width), float(height), outside);
	const QRectF a = fitAspect(width, height, size.width() / size.height());
	fillRect(float(a.x()), float(a.y()), float(a.width()), float(a.height()), ground);
	obs_video_info video{};
	if (scene && obs_get_video_info(&video) && video.base_width && video.base_height) {
		// The scene is canvas-sized; the template's pixels are scaled to it by the same factor.
		gs_viewport_push();
		gs_projection_push();
		gs_matrix_push();
		gs_matrix_identity();
		gs_set_viewport(int(a.x()), int(a.y()), std::max(1, int(a.width())), std::max(1, int(a.height())));
		gs_ortho(0.0f, float(video.base_width), 0.0f, float(video.base_height), -100.0f, 100.0f);
		obs_source_video_render(scene);
		gs_matrix_pop();
		gs_projection_pop();
		gs_viewport_pop();
	}
	if (scene)
		obs_source_release(scene);
	if (!selected.isEmpty()) {
		const double k = a.width() / size.width();
		const float x = float(a.x() + selected.x() * k);
		const float y = float(a.y() + selected.y() * k);
		const float w = float(selected.width() * k);
		const float h = float(selected.height() * k);
		const float line = std::max(1.0f, float(devicePixelRatioF()));
		fillRect(x, y, w, line, selection);
		fillRect(x, y + h - line, w, line, selection);
		fillRect(x, y, line, h, selection);
		fillRect(x + w - line, y, line, h, selection);
		const float handle = handlePoints * float(devicePixelRatioF());
		fillRect(x + w - handle / 2, y + h - handle / 2, handle, handle, selection);
	}
}

void TemplatePreview::mousePressEvent(QMouseEvent *event)
{
	setFocus();
	const QPointF at = event->position();
	const QPointF t = toTemplate(at);
	const double k = area().width() / std::max(1, tpl_.width); // Points per template pixel.
	const double grab = (handlePoints / 2 + 4) / std::max(k, 0.0001);
	// The selected layer's corner first, even where another layer covers it.
	QString hit;
	const int current = indexOf(selected_);
	if (current >= 0) {
		const QRectF r = tpl_.layers[current].rect;
		if (std::abs(t.x() - r.right()) <= grab && std::abs(t.y() - r.bottom()) <= grab) {
			hit = selected_;
			drag_ = Drag::Resize;
		}
	}
	if (hit.isEmpty()) {
		// The topmost layer shown at this step.
		for (int i = int(tpl_.layers.size()) - 1; i >= 0; --i) {
			const auto &l = tpl_.layers[i];
			if (l.visibleInStep(step_) && l.rect.contains(t)) {
				hit = l.id;
				break;
			}
		}
		drag_ = hit.isEmpty() ? Drag::None : Drag::Move;
	}
	if (event->button() != Qt::LeftButton)
		drag_ = Drag::None;
	if (hit != selected_) {
		setSelected(hit);
		Q_EMIT layerSelected(hit);
	}
	const int i = indexOf(hit);
	dragStart_ = t;
	dragRect_ = i >= 0 ? tpl_.layers[i].rect : QRectF();
}

void TemplatePreview::mouseMoveEvent(QMouseEvent *event)
{
	if (drag_ == Drag::None || selected_.isEmpty())
		return;
	const QPointF d = toTemplate(event->position()) - dragStart_;
	QRectF r = dragRect_;
	if (drag_ == Drag::Move)
		r.translate(std::round(d.x()), std::round(d.y()));
	else
		r.setSize(QSizeF(std::max(4.0, std::round(dragRect_.width() + d.x())),
				 std::max(4.0, std::round(dragRect_.height() + d.y()))));
	Q_EMIT layerMoved(selected_, r);
}

void TemplatePreview::mouseReleaseEvent(QMouseEvent *)
{
	drag_ = Drag::None;
}

void TemplatePreview::keyPressEvent(QKeyEvent *event)
{
	const int i = indexOf(selected_);
	const int stepSize = event->modifiers() & Qt::ShiftModifier ? 10 : 1;
	QPointF d;
	switch (event->key()) {
	case Qt::Key_Left:
		d = {-double(stepSize), 0};
		break;
	case Qt::Key_Right:
		d = {double(stepSize), 0};
		break;
	case Qt::Key_Up:
		d = {0, -double(stepSize)};
		break;
	case Qt::Key_Down:
		d = {0, double(stepSize)};
		break;
	default:
		RenderSurface::keyPressEvent(event);
		return;
	}
	if (i >= 0)
		Q_EMIT layerMoved(selected_, tpl_.layers[i].rect.translated(d));
}

} // namespace quickoverlay
