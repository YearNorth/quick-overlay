// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 YearNorth
// The editor: templates and their layers, themes, and the preview of the title as TAKE will put
// it on air. Not modal: it stays open during the show beside the panel, whose commands and hotkeys
// keep working. Every change is live: the preview and the ready instance follow at once, what is
// on air at the next TAKE. Annulla puts back the project as it was when the editor opened.
#pragma once

#include "model/project.hpp"

#include <QDialog>
#include <QHash>
#include <QPointer>

#include <functional>
#include <memory>

class QAbstractButton;
class QCheckBox;
class QComboBox;
class QDoubleSpinBox;
class QFontComboBox;
class QFormLayout;
class QLabel;
class QLineEdit;
class QListWidget;
class QPushButton;
class QSpinBox;
class QTabWidget;
class QWidget;

namespace quickoverlay {

class OverlayController;
class PreviewScene;
class TemplatePreview;

class TemplateEditor final : public QDialog {
	Q_OBJECT

public:
	explicit TemplateEditor(OverlayController *controller, QWidget *parent = nullptr);
	~TemplateEditor() override;
	// Stops the preview drawing at once; the owner deletes the editor a little later.
	void retirePreview();

protected:
	bool eventFilter(QObject *watched, QEvent *event) override;

private:
	// Widgets from the project; `updating_` keeps their signals from writing back.
	void refresh();
	void refreshTemplate(bool preferReady = false);
	void refreshLayer();
	void refreshTheme();
	void rebuildPreview();

	const OverlayTemplate *currentTemplate() const;
	const Layer *currentLayer() const;
	const Theme *currentTheme() const;
	// Applies `change` to a copy of the current template (or layer) and hands it to the controller.
	template<typename Change> void editTemplate(Change change);
	template<typename Change> void editLayer(Change change);
	template<typename Change> void editTheme(Change change);

	void addLayer(LayerKind kind);
	void moveLayer(int delta);
	void pickColor(QPushButton *swatch, const QString &current, const std::function<void(const QString &)> &apply);

	QPointer<OverlayController> controller_;
	Project original_; // For Annulla.
	QString templateId_;
	QString layerId_;
	bool updating_ = false;
	QHash<QObject *, QWidget *> pages_; // Scroll area viewport → its page, kept as wide as it.
	QString lastReady_;                 // The preview jumps to a new ready item, and only then.

	std::unique_ptr<PreviewScene> scene_;
	TemplatePreview *preview_ = nullptr;
	QComboBox *previewData_ = nullptr;
	QSpinBox *previewStep_ = nullptr;

	QTabWidget *tabs_ = nullptr;
	// Template.
	QComboBox *templates_ = nullptr;
	QLineEdit *templateName_ = nullptr;
	QSpinBox *steps_ = nullptr;
	QDoubleSpinBox *autoOut_ = nullptr;
	QListWidget *layers_ = nullptr;
	QPushButton *layerUp_ = nullptr;
	QPushButton *layerDown_ = nullptr;
	QPushButton *layerRemove_ = nullptr;
	// Layer.
	QWidget *layerBox_ = nullptr;
	QLineEdit *layerName_ = nullptr;
	QSpinBox *x_ = nullptr;
	QSpinBox *y_ = nullptr;
	QSpinBox *w_ = nullptr;
	QSpinBox *h_ = nullptr;
	QWidget *textRow_ = nullptr;
	QLineEdit *text_ = nullptr;
	QWidget *colorRow_ = nullptr;
	QComboBox *colorRef_ = nullptr;
	QPushButton *colorSwatch_ = nullptr;
	QWidget *fontRows_ = nullptr;
	QComboBox *fontRef_ = nullptr;
	QFontComboBox *fontFamily_ = nullptr;
	QSpinBox *fontSize_ = nullptr;
	QAbstractButton *bold_ = nullptr;
	QAbstractButton *italic_ = nullptr;
	QSpinBox *radius_ = nullptr;
	QSpinBox *opacity_ = nullptr;
	QLabel *radiusLabel_ = nullptr;
	QFormLayout *layerForm_ = nullptr; // Its rows follow the chosen layer's kind.
	QWidget *imageRow_ = nullptr;
	QLineEdit *imagePath_ = nullptr;
	QCheckBox *useThemeLogo_ = nullptr;
	QSpinBox *fromStep_ = nullptr;
	QSpinBox *untilStep_ = nullptr;
	// Theme.
	QComboBox *themes_ = nullptr;
	QLineEdit *themeName_ = nullptr;
	QVector<QPushButton *> themeColors_;
	QVector<QFontComboBox *> themeFonts_;
	QVector<QSpinBox *> themeFontSizes_;
	QVector<QAbstractButton *> themeFontBold_;
	QLineEdit *themeLogo_ = nullptr;
};

} // namespace quickoverlay
