// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 YearNorth
// The editor's preview: the title as TAKE will put it on air, drawn by OBS from a private scene
// built with the same code as the channel's (layer-scene.hpp), at the canvas's aspect on a grey
// ground so that transparency shows. Layers are selected with a click, moved by dragging, resized
// from the bottom right corner, and nudged with the arrows (Shift: 10 pixels).
#pragma once

#include "model/project.hpp"
#include "obs/layer-scene.hpp"
#include "surface/render-surface.hpp"

#include <obs.h>

#include <mutex>

namespace quickoverlay {

// A private scene showing one template with one set of values, for the preview.
class PreviewScene {
public:
	PreviewScene();
	~PreviewScene();
	PreviewScene(const PreviewScene &) = delete;
	PreviewScene &operator=(const PreviewScene &) = delete;

	void build(const Project &project, const OverlayTemplate &tpl, const QHash<QString, QString> &values, int step,
		   const Theme *theme = nullptr);
	obs_source_t *source() const { return obs_scene_get_source(scene_); }

private:
	obs_scene_t *scene_ = nullptr;
	layers::SourceCache shared_;
};

class TemplatePreview final : public RenderSurface {
	Q_OBJECT

public:
	explicit TemplatePreview(QWidget *parent = nullptr);
	~TemplatePreview() override;
	QSize sizeHint() const override { return {640, 360}; }

	// What to draw (held weakly: the editor owns the scene) and the layers the mouse can reach,
	// in template pixels, from the bottom up.
	void setContent(obs_source_t *scene, const OverlayTemplate &tpl, int step);
	void setSelected(const QString &layerId);

Q_SIGNALS:
	void layerSelected(const QString &layerId); // Empty: nothing.
	void layerMoved(const QString &layerId, const QRectF &rect);

protected:
	void render(uint32_t width, uint32_t height) override;
	void mousePressEvent(QMouseEvent *) override;
	void mouseMoveEvent(QMouseEvent *) override;
	void mouseReleaseEvent(QMouseEvent *) override;
	void keyPressEvent(QKeyEvent *) override;

private:
	QRectF area() const; // Where the canvas is, in widget points.
	QPointF toTemplate(const QPointF &widgetPoint) const;
	int indexOf(const QString &layerId) const;

	// Read by the render thread.
	std::mutex mutex_;
	obs_weak_source_t *scene_ = nullptr;
	QRectF selectedRect_; // Template pixels.
	QSizeF templateSize_{1920, 1080};

	// UI thread only.
	OverlayTemplate tpl_;
	int step_ = 0;
	QString selected_;
	enum class Drag { None, Move, Resize } drag_ = Drag::None;
	QPointF dragStart_;
	QRectF dragRect_;
};

} // namespace quickoverlay
