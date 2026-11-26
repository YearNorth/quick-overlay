// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 YearNorth
// From MultiMonitor (surface/render-surface.cpp), adapted from EasyMatrix (obs-surface.cpp).
#include "surface/render-surface.hpp"

#include <obs.h>

#include <QPlatformSurfaceEvent>
#include <QTimer>
#include <QWindow>

#include <algorithm>

namespace quickoverlay {

void logSurface(bool warning, const QString &text)
{
	blog(warning ? LOG_WARNING : LOG_INFO, "[quick-overlay] %s", text.toUtf8().constData());
}

RenderSurface::RenderSurface(QWidget *parent, Qt::WindowFlags flags) : QWidget(parent, flags)
{
	setAttribute(Qt::WA_DontCreateNativeAncestors);
	setAttribute(Qt::WA_NativeWindow);
	setAttribute(Qt::WA_PaintOnScreen);
	setAttribute(Qt::WA_NoSystemBackground);
	setAttribute(Qt::WA_OpaquePaintEvent);
	setAutoFillBackground(false);
	setMinimumSize(64, 36);
}

RenderSurface::~RenderSurface()
{
	destroyDisplay();
}

bool RenderSurface::hasDisplay() const
{
	return display_ != nullptr;
}

void RenderSurface::attachWindow()
{
	auto *handle = windowHandle();
	if (!handle || handle == attached_)
		return;
	attached_ = handle;
	handle->installEventFilter(this);
	connect(handle, &QWindow::screenChanged, this, [this] {
		resizeDisplay();
		if (display_)
			obs_display_update_color_space(display_);
	});
	connect(handle, &QWindow::visibleChanged, this, [this](bool visible) {
		if (display_)
			obs_display_set_enabled(display_, visible);
		if (visible)
			QTimer::singleShot(0, this, [this] { ensureDisplay(); });
	});
}

void RenderSurface::shutdownDisplay()
{
	stopped_ = true;
	destroyDisplay();
}

void RenderSurface::suspendDisplay()
{
	stopped_ = true;
	if (!display_)
		return;
	// Returns once a draw in progress has finished: nothing runs render() afterwards.
	obs_display_remove_draw_callback(display_, draw, this);
	obs_display_set_enabled(display_, false);
}

void RenderSurface::destroyDisplay()
{
	if (!display_)
		return;
	obs_display_remove_draw_callback(display_, draw, this);
	obs_display_destroy(display_);
	display_ = nullptr;
}

void RenderSurface::ensureDisplay()
{
	if (display_ || failed_ || stopped_ || !isVisible())
		return;
	attachWindow();
	if (!windowHandle() || !windowHandle()->isExposed())
		return;
	const auto pixels = (size() * devicePixelRatioF()).boundedTo(QSize(maxSurfacePixels, maxSurfacePixels));
	if (pixels.isEmpty())
		return;
	gs_init_data info{};
	info.cx = uint32_t(pixels.width());
	info.cy = uint32_t(pixels.height());
	info.format = GS_BGRA;
	info.zsformat = GS_ZS_NONE;
#ifdef _WIN32
	info.window.hwnd = reinterpret_cast<void *>(winId());
#elif defined(__APPLE__)
	info.window.view = reinterpret_cast<id>(winId());
#endif
	display_ = obs_display_create(&info, 0xFF000000);
	if (!display_) {
		failed_ = true;
		Q_EMIT displayFailed();
		return;
	}
	obs_display_add_draw_callback(display_, draw, this);
	Q_EMIT displayReady();
}

void RenderSurface::resizeDisplay()
{
	if (!display_)
		return;
	const auto pixels = (size() * devicePixelRatioF()).boundedTo(QSize(maxSurfacePixels, maxSurfacePixels));
	obs_display_resize(display_, uint32_t(std::max(1, pixels.width())), uint32_t(std::max(1, pixels.height())));
}

QPaintEngine *RenderSurface::paintEngine() const
{
	return nullptr;
}

void RenderSurface::paintEvent(QPaintEvent *)
{
	ensureDisplay();
}

void RenderSurface::resizeEvent(QResizeEvent *event)
{
	QWidget::resizeEvent(event);
	ensureDisplay();
	resizeDisplay();
}

void RenderSurface::showEvent(QShowEvent *event)
{
	QWidget::showEvent(event);
	attachWindow();
	if (display_)
		obs_display_set_enabled(display_, true);
	QTimer::singleShot(0, this, [this] { ensureDisplay(); });
}

void RenderSurface::hideEvent(QHideEvent *event)
{
	if (display_)
		obs_display_set_enabled(display_, false);
	QWidget::hideEvent(event);
}

bool RenderSurface::event(QEvent *event)
{
	if (event->type() == QEvent::PlatformSurface &&
	    static_cast<QPlatformSurfaceEvent *>(event)->surfaceEventType() ==
		    QPlatformSurfaceEvent::SurfaceAboutToBeDestroyed)
		destroyDisplay();
	if (event->type() == QEvent::DevicePixelRatioChange)
		resizeDisplay();
	if (event->type() == QEvent::WinIdChange)
		attachWindow();
	return QWidget::event(event);
}

bool RenderSurface::eventFilter(QObject *watched, QEvent *event)
{
	if (watched == windowHandle()) {
		if (event->type() == QEvent::PlatformSurface &&
		    static_cast<QPlatformSurfaceEvent *>(event)->surfaceEventType() ==
			    QPlatformSurfaceEvent::SurfaceAboutToBeDestroyed)
			destroyDisplay();
		else if (event->type() == QEvent::Expose)
			QTimer::singleShot(0, this, [this] { ensureDisplay(); });
	}
	return QWidget::eventFilter(watched, event);
}

void RenderSurface::draw(void *data, uint32_t width, uint32_t height)
{
	static_cast<RenderSurface *>(data)->render(width, height);
}

void RenderSurface::render(uint32_t, uint32_t) {}

} // namespace quickoverlay
