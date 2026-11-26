// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 YearNorth
#include "ui/template-editor.hpp"
#include "controller/overlay-controller.hpp"
#include "ui/look.hpp"
#include "ui/template-preview.hpp"

#include <obs-module.h>

#include <QCheckBox>
#include <QColorDialog>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QFileDialog>
#include <QFontComboBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QPainter>
#include <QPushButton>
#include <QScrollArea>
#include <QSpinBox>
#include <QTabWidget>
#include <QVBoxLayout>

namespace quickoverlay {

namespace {
QString text(const char *key)
{
	return QString::fromUtf8(obs_module_text(key));
}

const char *colorKeys[] = {themeKey::primary, themeKey::secondary, themeKey::text, themeKey::background};
const char *fontKeys[] = {themeKey::titles, themeKey::body};

QString kindText(LayerKind kind)
{
	switch (kind) {
	case LayerKind::Color:
		return text("Editor.Kind.Color");
	case LayerKind::Image:
		return text("Editor.Kind.Image");
	case LayerKind::Qr:
		return text("Editor.Kind.Qr");
	case LayerKind::Text:
		break;
	}
	return text("Editor.Kind.Text");
}

// A colour sample for a button; a chequer behind it shows transparency.
QIcon swatch(const QString &color)
{
	QPixmap pixmap(36, 20);
	pixmap.setDevicePixelRatio(2.0);
	pixmap.fill(Qt::transparent);
	QPainter p(&pixmap);
	p.fillRect(QRectF(0, 0, 18, 10), QColor(0xCC, 0xCC, 0xCC));
	for (int x = 0; x < 18; x += 5)
		for (int y = (x / 5) % 2 * 5; y < 10; y += 10)
			p.fillRect(QRectF(x, y, 5, 5), QColor(0x88, 0x88, 0x88));
	const QColor c(color);
	if (c.isValid())
		p.fillRect(QRectF(0, 0, 18, 10), c);
	p.setPen(QColor(0x3F, 0x42, 0x4E));
	p.drawRect(QRectF(0.5, 0.5, 17, 9));
	return QIcon(pixmap);
}

QString colorName(const QColor &c)
{
	return c.alpha() == 255 ? c.name(QColor::HexRgb).toUpper() : c.name(QColor::HexArgb).toUpper();
}

// Sets a widget's value without its signal, and a line edit's text only when it differs (so the
// cursor stays where the operator is typing).
void setText(QLineEdit *edit, const QString &value)
{
	if (edit->text() != value)
		edit->setText(value);
}

QSpinBox *spin(int min, int max)
{
	auto *s = new QSpinBox;
	s->setRange(min, max);
	s->setKeyboardTracking(false);
	return s;
}

QHBoxLayout *row(std::initializer_list<QWidget *> widgets)
{
	auto *r = new QHBoxLayout;
	r->setContentsMargins(0, 0, 0, 0);
	r->setSpacing(6);
	for (auto *w : widgets)
		r->addWidget(w);
	return r;
}

QWidget *wrap(QLayout *layout)
{
	auto *w = new QWidget;
	w->setLayout(layout);
	return w;
}

OverlayTemplate copyOf(const OverlayTemplate &t)
{
	OverlayTemplate c = t;
	c.id = newId();
	c.name = text("Editor.Copy").arg(t.name);
	for (auto &l : c.layers)
		l.id = newId();
	return c;
}
} // namespace

TemplateEditor::TemplateEditor(OverlayController *controller, QWidget *parent)
	: QDialog(parent),
	  controller_(controller),
	  original_(controller->project()),
	  scene_(std::make_unique<PreviewScene>())
{
	setWindowTitle(text("Editor.Title"));
	setStyleSheet(look::styleSheet());
	setModal(false);
	setWindowFlag(Qt::WindowContextHelpButtonHint, false);
	resize(1100, 640);

	// ---- Template tab
	auto *templatePage = new QWidget;
	auto *tp = new QVBoxLayout(templatePage);
	tp->setContentsMargins(8, 8, 8, 8);
	tp->setSpacing(6);
	templates_ = new QComboBox;
	auto *newTemplate = look::iconButton(look::icon::plus, text("Editor.Template.New.Tip"), QStringLiteral("+"));
	auto *removeTemplate =
		look::iconButton(look::icon::trash, text("Editor.Template.Remove.Tip"), QStringLiteral("-"));
	auto *templateRow = row({templates_, newTemplate, removeTemplate});
	templateRow->setStretch(0, 1);
	tp->addLayout(templateRow);
	auto *templateForm = new QFormLayout;
	templateForm->setContentsMargins(0, 0, 0, 0);
	templateName_ = new QLineEdit;
	steps_ = spin(1, 10);
	steps_->setToolTip(text("Editor.Steps.Tip"));
	autoOut_ = new QDoubleSpinBox;
	autoOut_->setRange(0, 600);
	autoOut_->setDecimals(1);
	autoOut_->setSingleStep(0.5);
	autoOut_->setSuffix(QStringLiteral(" s"));
	autoOut_->setSpecialValueText(text("Editor.AutoOut.Manual"));
	autoOut_->setKeyboardTracking(false);
	autoOut_->setToolTip(text("Editor.AutoOut.Tip"));
	templateForm->addRow(text("Editor.Name"), templateName_);
	templateForm->addRow(text("Editor.Steps"), steps_);
	templateForm->addRow(text("Editor.AutoOut"), autoOut_);
	tp->addLayout(templateForm);

	auto *layersTitle = new QLabel(text("Editor.Layers"));
	layersTitle->setObjectName("sectionTitle");
	auto *addLayer = look::iconButton(look::icon::plus, text("Editor.Layer.Add.Tip"), QStringLiteral("+"));
	layerUp_ = look::iconButton(look::icon::up, text("Editor.Layer.Up.Tip"), QStringLiteral("^"));
	layerDown_ = look::iconButton(look::icon::down, text("Editor.Layer.Down.Tip"), QStringLiteral("v"));
	layerRemove_ = look::iconButton(look::icon::trash, text("Editor.Layer.Remove.Tip"), QStringLiteral("-"));
	auto *layersRow = row({layersTitle, addLayer, layerUp_, layerDown_, layerRemove_});
	layersRow->insertStretch(1, 1);
	tp->addLayout(layersRow);
	layers_ = new QListWidget;
	layers_->setToolTip(text("Editor.Layers.Tip"));
	layers_->setMinimumHeight(110);
	layers_->setMaximumHeight(160);
	tp->addWidget(layers_);

	// The selected layer.
	layerBox_ = new QWidget;
	auto *lf = new QFormLayout(layerBox_);
	lf->setContentsMargins(0, 4, 0, 0);
	layerName_ = new QLineEdit;
	x_ = spin(-8000, 16000);
	y_ = spin(-8000, 16000);
	w_ = spin(1, 16000);
	h_ = spin(1, 16000);
	text_ = new QLineEdit;
	text_->setToolTip(text("Editor.Text.Tip"));
	text_->setPlaceholderText(QStringLiteral("{name}"));
	colorRef_ = new QComboBox;
	for (const char *key : colorKeys)
		colorRef_->addItem(text((QByteArray("Theme.Color.") + key).constData()),
				   QString::fromLatin1(themeRefPrefix) + QString::fromLatin1(key));
	colorRef_->addItem(text("Editor.Own"), QString());
	colorSwatch_ = new QPushButton;
	colorSwatch_->setIconSize(QSize(18, 10));
	colorSwatch_->setToolTip(text("Editor.Color.Pick.Tip"));
	fontRef_ = new QComboBox;
	for (const char *key : fontKeys)
		fontRef_->addItem(text((QByteArray("Theme.Font.") + key).constData()),
				  QString::fromLatin1(themeRefPrefix) + QString::fromLatin1(key));
	fontRef_->addItem(text("Editor.Own"), QString());
	fontFamily_ = new QFontComboBox;
	fontSize_ = spin(4, 400);
	bold_ = new QCheckBox(text("Editor.Bold"));
	italic_ = new QCheckBox(text("Editor.Italic"));
	imagePath_ = new QLineEdit;
	auto *browse = new QPushButton(text("Editor.Image.Browse"));
	useThemeLogo_ = new QCheckBox(text("Editor.Image.ThemeLogo"));
	fromStep_ = spin(1, 10);
	untilStep_ = spin(0, 10);
	untilStep_->setSpecialValueText(text("Editor.UntilStep.End"));

	lf->addRow(text("Editor.Name"), layerName_);
	lf->addRow(text("Editor.Position"), wrap(row({x_, y_})));
	lf->addRow(text("Editor.Size"), wrap(row({w_, h_})));
	textRow_ = text_;
	lf->addRow(text("Editor.Text"), text_);
	colorRow_ = wrap(row({colorRef_, colorSwatch_}));
	lf->addRow(text("Editor.Color"), colorRow_);
	auto *fontLayout = new QVBoxLayout;
	fontLayout->setContentsMargins(0, 0, 0, 0);
	fontLayout->setSpacing(4);
	fontLayout->addLayout(row({fontRef_, fontSize_}));
	fontLayout->addWidget(fontFamily_);
	fontLayout->addLayout(row({bold_, italic_}));
	fontRows_ = wrap(fontLayout);
	lf->addRow(text("Editor.Font"), fontRows_);
	auto *imageLayout = new QVBoxLayout;
	imageLayout->setContentsMargins(0, 0, 0, 0);
	imageLayout->setSpacing(4);
	imageLayout->addLayout(row({imagePath_, browse}));
	imageLayout->addWidget(useThemeLogo_);
	imageRow_ = wrap(imageLayout);
	lf->addRow(text("Editor.Image"), imageRow_);
	auto *stepsRow = row({fromStep_, new QLabel(text("Editor.UntilStep")), untilStep_});
	lf->addRow(text("Editor.FromStep"), wrap(stepsRow));
	tp->addWidget(layerBox_);

	transitionMs_ = spin(0, 10000);
	transitionMs_->setSingleStep(100);
	transitionMs_->setSuffix(QStringLiteral(" ms"));
	transitionMs_->setToolTip(text("Editor.Transition.Tip"));
	auto *channelForm = new QFormLayout;
	channelForm->setContentsMargins(0, 4, 0, 0);
	channelForm->addRow(text("Editor.Transition"), transitionMs_);
	tp->addLayout(channelForm);
	tp->addStretch(1);

	// ---- Theme tab
	auto *themePage = new QWidget;
	auto *th = new QVBoxLayout(themePage);
	th->setContentsMargins(8, 8, 8, 8);
	th->setSpacing(6);
	themes_ = new QComboBox;
	themes_->setToolTip(text("Editor.Theme.Active.Tip"));
	auto *newTheme = look::iconButton(look::icon::plus, text("Editor.Theme.New.Tip"), QStringLiteral("+"));
	auto *removeTheme = look::iconButton(look::icon::trash, text("Editor.Theme.Remove.Tip"), QStringLiteral("-"));
	auto *themeRow = row({themes_, newTheme, removeTheme});
	themeRow->setStretch(0, 1);
	th->addLayout(themeRow);
	auto *tf = new QFormLayout;
	tf->setContentsMargins(0, 0, 0, 0);
	themeName_ = new QLineEdit;
	tf->addRow(text("Editor.Name"), themeName_);
	for (const char *key : colorKeys) {
		auto *button = new QPushButton;
		button->setIconSize(QSize(18, 10));
		button->setToolTip(text("Editor.Color.Pick.Tip"));
		themeColors_.append(button);
		tf->addRow(text((QByteArray("Theme.Color.") + key).constData()), button);
	}
	for (const char *key : fontKeys) {
		auto *family = new QFontComboBox;
		auto *size = spin(4, 400);
		auto *bold = new QCheckBox(text("Editor.Bold"));
		themeFonts_.append(family);
		themeFontSizes_.append(size);
		themeFontBold_.append(bold);
		auto *layout = new QVBoxLayout;
		layout->setContentsMargins(0, 0, 0, 0);
		layout->setSpacing(4);
		layout->addWidget(family);
		layout->addLayout(row({size, bold}));
		tf->addRow(text((QByteArray("Theme.Font.") + key).constData()), wrap(layout));
	}
	themeLogo_ = new QLineEdit;
	auto *browseLogo = new QPushButton(text("Editor.Image.Browse"));
	tf->addRow(text("Editor.Theme.Logo"), wrap(row({themeLogo_, browseLogo})));
	th->addLayout(tf);
	auto *themeHint = new QLabel(text("Editor.Theme.Hint"));
	themeHint->setObjectName("muted");
	themeHint->setWordWrap(true);
	th->addWidget(themeHint);
	th->addStretch(1);

	// Long pages scroll, so the editor fits a laptop screen.
	auto scrolling = [](QWidget *page) {
		auto *area = new QScrollArea;
		area->setWidget(page);
		area->setWidgetResizable(true);
		area->setFrameShape(QFrame::NoFrame);
		area->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
		return area;
	};
	tabs_ = new QTabWidget;
	tabs_->addTab(scrolling(templatePage), text("Editor.Tab.Template"));
	tabs_->addTab(scrolling(themePage), text("Editor.Tab.Theme"));
	tabs_->setMinimumWidth(340);
	tabs_->setMaximumWidth(420);

	// ---- Preview
	preview_ = new TemplatePreview;
	preview_->setToolTip(text("Editor.Preview.Tip"));
	previewData_ = new QComboBox;
	previewData_->setToolTip(text("Editor.Preview.Data.Tip"));
	previewStep_ = spin(1, 10);
	auto *previewRow = row({new QLabel(text("Editor.Preview.Data")), previewData_,
				new QLabel(text("Editor.Preview.Step")), previewStep_});
	previewRow->setStretch(1, 1);
	auto *hint = new QLabel(text("Editor.Preview.Tip"));
	hint->setObjectName("muted");
	hint->setWordWrap(true);
	auto *revert = new QPushButton(text("Editor.Revert"));
	revert->setToolTip(text("Editor.Revert.Tip"));
	auto *close = new QPushButton(text("Editor.Close"));
	auto *buttons = row({revert, close});
	buttons->insertStretch(0, 1);
	auto *right = new QVBoxLayout;
	right->setSpacing(6);
	right->addWidget(preview_, 1);
	right->addLayout(previewRow);
	right->addWidget(hint);
	right->addLayout(buttons);

	auto *body = new QHBoxLayout(this);
	body->setContentsMargins(10, 10, 10, 10);
	body->setSpacing(10);
	body->addWidget(tabs_);
	body->addLayout(right, 1);

	// ---- Template
	connect(templates_, &QComboBox::currentIndexChanged, this, [this] {
		if (updating_)
			return;
		templateId_ = templates_->currentData().toString();
		layerId_.clear();
		refresh();
	});
	connect(newTemplate, &QPushButton::clicked, this, [this] {
		if (const auto *t = currentTemplate()) {
			const auto copy = copyOf(*t);
			templateId_ = copy.id;
			layerId_.clear();
			controller_->editTemplate(copy);
		}
	});
	connect(removeTemplate, &QPushButton::clicked, this, [this] {
		if (controller_ && controller_->removeTemplate(templateId_)) {
			templateId_ = controller_->project().templates.first().id;
			layerId_.clear();
			refresh();
		}
	});
	connect(templateName_, &QLineEdit::textChanged, this,
		[this](const QString &v) { editTemplate([&](OverlayTemplate &t) { t.name = v; }); });
	connect(steps_, &QSpinBox::valueChanged, this, [this](int v) {
		editTemplate([&](OverlayTemplate &t) {
			t.steps = v;
			for (auto &l : t.layers) {
				l.fromStep = qMin(l.fromStep, v - 1);
				if (l.untilStep >= v - 1)
					l.untilStep = -1;
			}
		});
	});
	connect(autoOut_, &QDoubleSpinBox::valueChanged, this,
		[this](double v) { editTemplate([&](OverlayTemplate &t) { t.autoOutMs = qRound(v * 1000); }); });

	// ---- Layers
	connect(layers_, &QListWidget::itemSelectionChanged, this, [this] {
		if (updating_)
			return;
		layerId_ = layers_->currentItem() ? layers_->currentItem()->data(Qt::UserRole).toString() : QString();
		preview_->setSelected(layerId_);
		refreshLayer();
	});
	connect(addLayer, &QPushButton::clicked, this, [this, addLayer] {
		QMenu menu(this);
		for (auto kind : {LayerKind::Text, LayerKind::Color, LayerKind::Image}) {
			auto *action = menu.addAction(kindText(kind));
			connect(action, &QAction::triggered, this, [this, kind] { this->addLayer(kind); });
		}
		menu.exec(addLayer->mapToGlobal(QPoint(0, addLayer->height())));
	});
	connect(layerUp_, &QPushButton::clicked, this, [this] { moveLayer(1); });
	connect(layerDown_, &QPushButton::clicked, this, [this] { moveLayer(-1); });
	connect(layerRemove_, &QPushButton::clicked, this, [this] {
		const QString id = layerId_;
		layerId_.clear();
		editTemplate([&](OverlayTemplate &t) {
			for (int i = 0; i < t.layers.size(); ++i)
				if (t.layers[i].id == id) {
					t.layers.removeAt(i);
					break;
				}
		});
	});
	connect(layerName_, &QLineEdit::textChanged, this,
		[this](const QString &v) { editLayer([&](Layer &l) { l.name = v; }); });
	connect(x_, &QSpinBox::valueChanged, this, [this](int v) { editLayer([&](Layer &l) { l.rect.moveLeft(v); }); });
	connect(y_, &QSpinBox::valueChanged, this, [this](int v) { editLayer([&](Layer &l) { l.rect.moveTop(v); }); });
	connect(w_, &QSpinBox::valueChanged, this, [this](int v) { editLayer([&](Layer &l) { l.rect.setWidth(v); }); });
	connect(h_, &QSpinBox::valueChanged, this,
		[this](int v) { editLayer([&](Layer &l) { l.rect.setHeight(v); }); });
	connect(text_, &QLineEdit::textChanged, this,
		[this](const QString &v) { editLayer([&](Layer &l) { l.text = v; }); });
	connect(colorRef_, &QComboBox::currentIndexChanged, this, [this] {
		const QString ref = colorRef_->currentData().toString();
		editLayer([&](Layer &l) {
			// Own: starts from the colour the layer showed, so nothing jumps.
			l.color = ref.isEmpty() ? controller_->project().resolveColor(l.color) : ref;
		});
	});
	connect(colorSwatch_, &QPushButton::clicked, this, [this] {
		if (const auto *l = currentLayer())
			pickColor(colorSwatch_, controller_->project().resolveColor(l->color),
				  [this](const QString &c) { editLayer([&](Layer &layer) { layer.color = c; }); });
	});
	connect(fontRef_, &QComboBox::currentIndexChanged, this, [this] {
		const QString ref = fontRef_->currentData().toString();
		editLayer([&](Layer &l) {
			if (ref.isEmpty())
				l.font = controller_->project().resolveFont(l);
			l.fontRef = ref;
		});
	});
	connect(fontFamily_, &QFontComboBox::currentFontChanged, this,
		[this](const QFont &f) { editLayer([&](Layer &l) { l.font.family = f.family(); }); });
	connect(fontSize_, &QSpinBox::valueChanged, this,
		[this](int v) { editLayer([&](Layer &l) { l.font.size = v; }); });
	connect(bold_, &QCheckBox::toggled, this, [this](bool v) { editLayer([&](Layer &l) { l.font.bold = v; }); });
	connect(italic_, &QCheckBox::toggled, this,
		[this](bool v) { editLayer([&](Layer &l) { l.font.italic = v; }); });
	connect(imagePath_, &QLineEdit::editingFinished, this,
		[this] { editLayer([&](Layer &l) { l.imagePath = imagePath_->text().trimmed(); }); });
	connect(browse, &QPushButton::clicked, this, [this] {
		const QString path = QFileDialog::getOpenFileName(this, text("Editor.Image"), QString(),
								  text("Editor.Image.Filter"));
		if (!path.isEmpty())
			editLayer([&](Layer &l) { l.imagePath = path; });
	});
	connect(useThemeLogo_, &QCheckBox::toggled, this, [this](bool v) {
		editLayer([&](Layer &l) { l.imagePath = v ? QStringLiteral("theme:logo") : QString(); });
	});
	connect(fromStep_, &QSpinBox::valueChanged, this, [this](int v) {
		editLayer([&](Layer &l) {
			l.fromStep = v - 1;
			if (l.untilStep >= 0 && l.untilStep < l.fromStep)
				l.untilStep = l.fromStep;
		});
	});
	connect(untilStep_, &QSpinBox::valueChanged, this,
		[this](int v) { editLayer([&](Layer &l) { l.untilStep = v == 0 ? -1 : qMax(l.fromStep, v - 1); }); });
	connect(transitionMs_, &QSpinBox::valueChanged, this, [this](int v) {
		if (!updating_ && controller_)
			controller_->setTransitionMs(v);
	});

	// ---- Preview
	connect(preview_, &TemplatePreview::layerSelected, this, [this](const QString &id) {
		layerId_ = id;
		refreshTemplate();
		refreshLayer();
	});
	connect(preview_, &TemplatePreview::layerMoved, this, [this](const QString &id, const QRectF &r) {
		layerId_ = id;
		editLayer([&](Layer &l) { l.rect = r; });
	});
	connect(previewData_, &QComboBox::currentIndexChanged, this, [this] {
		if (!updating_)
			rebuildPreview();
	});
	connect(previewStep_, &QSpinBox::valueChanged, this, [this] {
		if (!updating_)
			rebuildPreview();
	});

	// ---- Theme
	connect(themes_, &QComboBox::currentIndexChanged, this, [this] {
		if (!updating_ && controller_)
			controller_->setActiveTheme(themes_->currentData().toString());
	});
	connect(newTheme, &QPushButton::clicked, this, [this] {
		if (const auto *t = currentTheme()) {
			Theme copy = *t;
			copy.id = newId();
			copy.name = text("Editor.Copy").arg(t->name);
			controller_->editTheme(copy);
			controller_->setActiveTheme(copy.id);
		}
	});
	connect(removeTheme, &QPushButton::clicked, this, [this] {
		if (controller_)
			controller_->removeTheme(controller_->project().activeThemeId);
	});
	connect(themeName_, &QLineEdit::textChanged, this,
		[this](const QString &v) { editTheme([&](Theme &t) { t.name = v; }); });
	for (int i = 0; i < themeColors_.size(); ++i) {
		const QString key = QString::fromLatin1(colorKeys[i]);
		connect(themeColors_[i], &QPushButton::clicked, this, [this, i, key] {
			if (const auto *t = currentTheme())
				pickColor(themeColors_[i], t->colors.value(key), [this, key](const QString &c) {
					editTheme([&](Theme &theme) { theme.colors.insert(key, c); });
				});
		});
	}
	for (int i = 0; i < themeFonts_.size(); ++i) {
		const QString key = QString::fromLatin1(fontKeys[i]);
		connect(themeFonts_[i], &QFontComboBox::currentFontChanged, this, [this, key](const QFont &f) {
			editTheme([&](Theme &t) { t.fonts[key].family = f.family(); });
		});
		connect(themeFontSizes_[i], &QSpinBox::valueChanged, this,
			[this, key](int v) { editTheme([&](Theme &t) { t.fonts[key].size = v; }); });
		connect(themeFontBold_[i], &QCheckBox::toggled, this,
			[this, key](bool v) { editTheme([&](Theme &t) { t.fonts[key].bold = v; }); });
	}
	connect(themeLogo_, &QLineEdit::editingFinished, this,
		[this] { editTheme([&](Theme &t) { t.logoPath = themeLogo_->text().trimmed(); }); });
	connect(browseLogo, &QPushButton::clicked, this, [this] {
		const QString path = QFileDialog::getOpenFileName(this, text("Editor.Theme.Logo"), QString(),
								  text("Editor.Image.Filter"));
		if (!path.isEmpty())
			editTheme([&](Theme &t) { t.logoPath = path; });
	});

	// ---- Bottom
	connect(revert, &QPushButton::clicked, this, [this] {
		if (controller_)
			controller_->restoreProject(original_);
	});
	connect(close, &QPushButton::clicked, this, &QDialog::close);

	connect(controller, &OverlayController::projectEdited, this, &TemplateEditor::refresh);
	// A new item ready: the preview shows it (stateChanged also comes ten times a second during
	// an auto out, which changes nothing here).
	connect(controller, &OverlayController::stateChanged, this, [this] {
		if (updating_ || !controller_ || controller_->channel().readyItem() == lastReady_)
			return;
		lastReady_ = controller_->channel().readyItem();
		if (const auto *item = controller_->project().item(lastReady_))
			if (controller_->project().findTemplate(item->templateId))
				templateId_ = item->templateId;
		refreshTemplate(true);
	});

	// Starts on the template of what is ready, else of the selected item, else the first.
	const auto &project = controller->project();
	const auto &channel = controller->channel();
	const RundownItem *start = channel.hasReady() ? project.item(channel.readyItem()) : nullptr;
	if (!start && controller->selected() >= 0 && controller->selected() < project.rundown.size())
		start = &project.rundown[controller->selected()];
	lastReady_ = channel.readyItem();
	templateId_ = start ? start->templateId : QString();
	if (!project.findTemplate(templateId_) && !project.templates.isEmpty())
		templateId_ = project.templates.first().id;
	refresh();
}

TemplateEditor::~TemplateEditor()
{
	// The preview stops drawing before the scene it draws goes.
	preview_->shutdownDisplay();
	scene_.reset();
}

void TemplateEditor::retirePreview()
{
	preview_->suspendDisplay();
}

const OverlayTemplate *TemplateEditor::currentTemplate() const
{
	return controller_ ? controller_->project().findTemplate(templateId_) : nullptr;
}

const Layer *TemplateEditor::currentLayer() const
{
	if (const auto *t = currentTemplate())
		for (const auto &l : t->layers)
			if (l.id == layerId_)
				return &l;
	return nullptr;
}

const Theme *TemplateEditor::currentTheme() const
{
	return controller_ ? controller_->project().activeTheme() : nullptr;
}

template<typename Change> void TemplateEditor::editTemplate(Change change)
{
	if (updating_ || !controller_)
		return;
	const auto *t = currentTemplate();
	if (!t)
		return;
	OverlayTemplate copy = *t;
	change(copy);
	controller_->editTemplate(copy);
}

template<typename Change> void TemplateEditor::editLayer(Change change)
{
	editTemplate([&](OverlayTemplate &t) {
		for (auto &l : t.layers)
			if (l.id == layerId_)
				change(l);
	});
}

template<typename Change> void TemplateEditor::editTheme(Change change)
{
	if (updating_ || !controller_)
		return;
	const auto *t = currentTheme();
	if (!t)
		return;
	Theme copy = *t;
	change(copy);
	controller_->editTheme(copy);
}

void TemplateEditor::addLayer(LayerKind kind)
{
	const auto *t = currentTemplate();
	if (!t)
		return;
	Layer l;
	l.id = newId();
	l.kind = kind;
	l.name = kindText(kind);
	// In the middle of the template, a size that suits the kind.
	const QSizeF size = kind == LayerKind::Text    ? QSizeF(t->width * 0.4, t->height * 0.06)
			    : kind == LayerKind::Image ? QSizeF(t->height * 0.15, t->height * 0.15)
						       : QSizeF(t->width * 0.3, t->height * 0.1);
	l.rect = QRectF(QPointF((t->width - size.width()) / 2, (t->height - size.height()) / 2), size);
	l.rect = QRectF(l.rect.toRect());
	if (kind == LayerKind::Text) {
		l.text = QStringLiteral("{name}");
		l.color = QStringLiteral("theme:text");
		l.fontRef = QStringLiteral("theme:body");
	} else if (kind == LayerKind::Color) {
		l.color = QStringLiteral("theme:primary");
	} else if (kind == LayerKind::Image) {
		l.imagePath = QStringLiteral("theme:logo");
	}
	layerId_ = l.id;
	editTemplate([&](OverlayTemplate &copy) { copy.layers.append(l); });
}

void TemplateEditor::moveLayer(int delta)
{
	editTemplate([&](OverlayTemplate &t) {
		for (int i = 0; i < t.layers.size(); ++i)
			if (t.layers[i].id == layerId_) {
				const int to = i + delta;
				if (to >= 0 && to < t.layers.size())
					t.layers.move(i, to);
				return;
			}
	});
}

void TemplateEditor::pickColor(QPushButton *button, const QString &current,
			       const std::function<void(const QString &)> &apply)
{
	const QColor initial = QColor(current).isValid() ? QColor(current) : QColor(Qt::white);
	QColorDialog dialog(initial, this);
	dialog.setOption(QColorDialog::ShowAlphaChannel);
	dialog.setWindowTitle(button->toolTip());
	// Live, as the rest of the editor: the preview follows the colour while it is chosen.
	connect(&dialog, &QColorDialog::currentColorChanged, this, [&](const QColor &c) { apply(colorName(c)); });
	if (dialog.exec() != QDialog::Accepted)
		apply(colorName(initial));
}

void TemplateEditor::refresh()
{
	if (!controller_)
		return;
	if (!currentTemplate() && !controller_->project().templates.isEmpty())
		templateId_ = controller_->project().templates.first().id;
	refreshTemplate();
	refreshLayer();
	refreshTheme();
}

void TemplateEditor::refreshTemplate(bool preferReady)
{
	const auto &project = controller_->project();
	const auto *t = currentTemplate();
	updating_ = true;
	templates_->clear();
	for (const auto &x : project.templates)
		templates_->addItem(x.name.isEmpty() ? QStringLiteral("—") : x.name, x.id);
	templates_->setCurrentIndex(templates_->findData(templateId_));
	if (t) {
		setText(templateName_, t->name);
		steps_->setValue(t->steps);
		autoOut_->setValue(t->autoOutMs / 1000.0);
		// The list shows the topmost layer first, as OBS's sources.
		layers_->clear();
		for (int i = int(t->layers.size()) - 1; i >= 0; --i) {
			const auto &l = t->layers[i];
			auto *item =
				new QListWidgetItem(QStringLiteral("%1  ·  %2").arg(l.name, kindText(l.kind)), layers_);
			item->setData(Qt::UserRole, l.id);
			if (l.id == layerId_)
				layers_->setCurrentItem(item);
		}
		if (!currentLayer())
			layerId_.clear();
		fromStep_->setMaximum(t->steps);
		untilStep_->setMaximum(t->steps);
		previewStep_->setMaximum(t->steps);
	}
	layerUp_->setEnabled(currentLayer() && t && t->layers.last().id != layerId_);
	layerDown_->setEnabled(currentLayer() && t && t->layers.first().id != layerId_);
	layerRemove_->setEnabled(currentLayer() != nullptr);
	if (!project.channels.isEmpty())
		transitionMs_->setValue(project.channels.first().transitionMs);

	// The data the preview fills the template with: what is ready, the rundown items using this
	// template, or the field names.
	const QString previous = previewData_->currentData().toString();
	previewData_->clear();
	const auto &channel = controller_->channel();
	if (channel.hasReady())
		if (const auto *item = project.item(channel.readyItem()); item && item->templateId == templateId_)
			previewData_->addItem(text("Editor.Preview.Ready").arg(project.titleOf(*item)), item->id);
	for (const auto &item : project.rundown)
		if (item.templateId == templateId_ && previewData_->findData(item.id) < 0)
			previewData_->addItem(project.titleOf(item), item.id);
	// A data of its own: an empty one would match the empty combo's "no data" when refilled.
	previewData_->addItem(text("Editor.Preview.Fields"), QStringLiteral("fields:"));
	const int keep = previewData_->findData(previous);
	previewData_->setCurrentIndex(preferReady || keep < 0 ? 0 : keep);
	updating_ = false;
	rebuildPreview();
}

void TemplateEditor::refreshLayer()
{
	const auto &project = controller_->project();
	const auto *l = currentLayer();
	updating_ = true;
	layerBox_->setEnabled(l != nullptr);
	if (l) {
		setText(layerName_, l->name);
		x_->setValue(qRound(l->rect.x()));
		y_->setValue(qRound(l->rect.y()));
		w_->setValue(qRound(l->rect.width()));
		h_->setValue(qRound(l->rect.height()));
		const bool hasText = l->kind == LayerKind::Text || l->kind == LayerKind::Qr;
		text_->setEnabled(hasText);
		setText(text_, hasText ? l->text : QString());
		colorRow_->setEnabled(l->kind != LayerKind::Image);
		const bool themeColor = l->color.startsWith(QLatin1String(themeRefPrefix));
		colorRef_->setCurrentIndex(themeColor ? qMax(0, colorRef_->findData(l->color))
						      : colorRef_->count() - 1);
		colorSwatch_->setIcon(swatch(project.resolveColor(l->color)));
		colorSwatch_->setEnabled(!themeColor);
		fontRows_->setEnabled(l->kind == LayerKind::Text);
		const bool themeFont = l->fontRef.startsWith(QLatin1String(themeRefPrefix));
		fontRef_->setCurrentIndex(themeFont ? qMax(0, fontRef_->findData(l->fontRef)) : fontRef_->count() - 1);
		const FontSpec font = project.resolveFont(*l);
		fontFamily_->setCurrentFont(QFont(font.family));
		fontSize_->setValue(qRound(font.size > 0 ? font.size : 40));
		bold_->setChecked(font.bold);
		italic_->setChecked(font.italic);
		for (auto *w : std::initializer_list<QWidget *>{fontFamily_, fontSize_, bold_, italic_})
			w->setEnabled(!themeFont);
		imageRow_->setEnabled(l->kind == LayerKind::Image);
		const bool logo = l->imagePath == QLatin1String("theme:logo");
		useThemeLogo_->setChecked(logo);
		setText(imagePath_, logo ? QString() : l->imagePath);
		imagePath_->setEnabled(!logo);
		fromStep_->setValue(l->fromStep + 1);
		untilStep_->setValue(l->untilStep < 0 ? 0 : l->untilStep + 1);
	}
	updating_ = false;
	preview_->setSelected(layerId_);
}

void TemplateEditor::refreshTheme()
{
	const auto &project = controller_->project();
	const auto *t = currentTheme();
	updating_ = true;
	themes_->clear();
	for (const auto &x : project.themes)
		themes_->addItem(x.name.isEmpty() ? QStringLiteral("—") : x.name, x.id);
	themes_->setCurrentIndex(themes_->findData(project.activeThemeId));
	if (t) {
		setText(themeName_, t->name);
		for (int i = 0; i < themeColors_.size(); ++i) {
			const QString value = t->colors.value(QString::fromLatin1(colorKeys[i]));
			themeColors_[i]->setIcon(swatch(value));
			themeColors_[i]->setText(value);
		}
		for (int i = 0; i < themeFonts_.size(); ++i) {
			const FontSpec f = t->fonts.value(QString::fromLatin1(fontKeys[i]));
			themeFonts_[i]->setCurrentFont(QFont(f.family));
			themeFontSizes_[i]->setValue(qRound(f.size > 0 ? f.size : 40));
			themeFontBold_[i]->setChecked(f.bold);
		}
		setText(themeLogo_, t->logoPath);
	}
	updating_ = false;
}

void TemplateEditor::rebuildPreview()
{
	if (!controller_)
		return;
	const auto &project = controller_->project();
	const auto *t = currentTemplate();
	if (!t)
		return;
	QHash<QString, QString> values;
	if (const auto *item = project.item(previewData_->currentData().toString()))
		values = project.valuesFor(*item);
	else
		for (const auto &f : t->fields())
			values.insert(f, QStringLiteral("{%1}").arg(f));
	const int step = qBound(0, previewStep_->value() - 1, t->steps - 1);
	scene_->build(project, *t, values, step);
	preview_->setContent(scene_->source(), *t, step);
	preview_->setSelected(layerId_);
}

} // namespace quickoverlay
