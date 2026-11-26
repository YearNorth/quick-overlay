// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 YearNorth
// A widget OBS draws into, from MultiMonitor (itself from EasyMatrix): an obs_display on the native
// view (NSView, HWND). Its owner suspends it before closing and destroys it a little later, as
// libobs-opengl may still have an update queued for the view.
#pragma once
#include <QPointer>
#include <QWidget>
#include <QWindow>
#include <cstdint>

struct obs_display;

namespace quickoverlay {

// Beyond this size per side Metal aborts the process.
constexpr int maxSurfacePixels = 16384;

void logSurface(bool warning, const QString &text);

class RenderSurface : public QWidget {
	Q_OBJECT

public:
	explicit RenderSurface(QWidget *parent = nullptr, Qt::WindowFlags flags = {});
	~RenderSurface() override;
	void shutdownDisplay(); // Destroys the display: nothing is drawn any more.
	void suspendDisplay();  // Stops drawing at once; the display stays until shutdownDisplay().
	bool hasDisplay() const;

Q_SIGNALS:
	void displayFailed();
	void displayReady();

protected:
	QPaintEngine *paintEngine() const override;
	void paintEvent(QPaintEvent *) override;
	void resizeEvent(QResizeEvent *) override;
	void showEvent(QShowEvent *) override;
	void hideEvent(QHideEvent *) override;
	bool event(QEvent *) override;
	bool eventFilter(QObject *, QEvent *) override;
	void attachWindow();
	// Runs on the graphics thread. Subclasses that override it must call shutdownDisplay() in
	// their own destructor, before their members go.
	virtual void render(uint32_t width, uint32_t height);

private:
	void ensureDisplay();
	void resizeDisplay();
	void destroyDisplay();
	static void draw(void *data, uint32_t width, uint32_t height);
	struct obs_display *display_ = nullptr;
	QPointer<QWindow> attached_;
	bool failed_ = false;
	bool stopped_ = false;
};

} // namespace quickoverlay
