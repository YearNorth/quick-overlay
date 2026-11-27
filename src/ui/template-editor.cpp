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
#include <QEvent>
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
	// The panel's look, tighter: small fields, grey labels on the left, one line per property.
	setStyleSheet(look::styleSheet() + QStringLiteral(R"(
QLineEdit, QSpinBox, QDoubleSpinBox, QComboBox, QFontComboBox { padding: 1px 5px; min-height: 18px; }
QPushButton { padding: 2px 8px; }
QPushButton[toggle="true"] { padding: 0; min-width: 24px; max-width: 24px; font-weight: 600; }
QPushButton[toggle="true"]:checked { background: #4c7fe0; border-color: #4c7fe0; color: white; }
#formLabel { color: #a0a3b4; }
#sectionTitle { margin-top: 4px; }
QListWidget::item { padding: 1px 4px; }
)"));
	setModal(false);
	setWindowFlag(Qt::WindowContextHelpButtonHint, false);
	resize(960, 580);

	auto label = [](const QString &t) {
		auto *l = new QLabel(t);
		l->setObjectName("formLabel");
		return l;
	};
	auto section = [](const QString &t) {
		auto *l = new QLabel(t);
		l->setObjectName("sectionTitle");
		return l;
	};
	auto form = [] {
		auto *f = new QFormLayout;
		f->setContentsMargins(0, 0, 0, 0);
		f->setHorizontalSpacing(8);
		f->setVerticalSpacing(4);
		f->setLabelAlignment(Qt::AlignLeft | Qt::AlignVCenter);
		f->setFormAlignment(Qt::AlignLeft | Qt::AlignTop);
		f->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
		f->setRowWrapPolicy(QFormLayout::DontWrapRows);
		return f;
	};
	// A number without arrows (the wheel and the keyboard still change it), a prefix saying what it is.
	auto number = [](int min, int max, const QString &prefix, const QString &suffix, const QString &tip) {
		auto *s = spin(min, max);
		s->setButtonSymbols(QAbstractSpinBox::NoButtons);
		s->setPrefix(prefix);
		s->setSuffix(suffix);
		s->setToolTip(tip);
		s->setMinimumWidth(48);
		return s;
	};
	auto toggle = [](const QString &t, const QString &tip) {
		auto *b = new QPushButton(t);
		b->setCheckable(true);
		b->setProperty("toggle", true);
		b->setToolTip(tip);
		return b;
	};

	// ---- Template tab
	auto *templatePage = new QWidget;
	auto *tp = new QVBoxLayout(templatePage);
	tp->setContentsMargins(6, 6, 6, 6);
	tp->setSpacing(4);
	templates_ = new QComboBox;
	auto *newTemplate = look::iconButton(look::icon::plus, text("Editor.Template.New.Tip"), QStringLiteral("+"));
	auto *removeTemplate =
		look::iconButton(look::icon::trash, text("Editor.Template.Remove.Tip"), QStringLiteral("-"));
	auto *templateRow = row({templates_, newTemplate, removeTemplate});
	templateRow->setStretch(0, 1);
	tp->addLayout(templateRow);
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
	auto *templateForm = form();
	templateForm->addRow(label(text("Editor.Name")), templateName_);
	auto *timing = row({steps_, label(text("Editor.AutoOut")), autoOut_});
	timing->setStretch(2, 1);
	templateForm->addRow(label(text("Editor.Steps")), timing);
	tp->addLayout(templateForm);

	auto *addLayer = look::iconButton(look::icon::plus, text("Editor.Layer.Add.Tip"), QStringLiteral("+"));
	layerUp_ = look::iconButton(look::icon::up, text("Editor.Layer.Up.Tip"), QStringLiteral("^"));
	layerDown_ = look::iconButton(look::icon::down, text("Editor.Layer.Down.Tip"), QStringLiteral("v"));
	layerRemove_ = look::iconButton(look::icon::trash, text("Editor.Layer.Remove.Tip"), QStringLiteral("-"));
	auto *layersRow = row({section(text("Editor.Layers")), addLayer, layerUp_, layerDown_, layerRemove_});
	layersRow->insertStretch(1, 1);
	tp->addLayout(layersRow);
	layers_ = new QListWidget;
	layers_->setToolTip(text("Editor.Layers.Tip"));
	layers_->setMinimumHeight(84);
	layers_->setMaximumHeight(120);
	tp->addWidget(layers_);

	// The selected layer, a property per line.
	layerBox_ = new QWidget;
	auto *lf = form();
	layerForm_ = lf;
	layerBox_->setLayout(lf);
	layerName_ = new QLineEdit;
	x_ = number(-8000, 16000, QStringLiteral("X "), QString(), text("Editor.Position"));
	y_ = number(-8000, 16000, QStringLiteral("Y "), QString(), text("Editor.Position"));
	w_ = number(1, 16000, QStringLiteral("↔ "), QString(), text("Editor.Size"));
	h_ = number(1, 16000, QStringLiteral("↕ "), QString(), text("Editor.Size"));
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
	radius_ = number(0, 4096, QString(), QStringLiteral(" px"), text("Editor.Radius.Tip"));
	opacity_ = number(0, 100, QString(), QStringLiteral(" %"), text("Editor.Opacity.Tip"));
	fontRef_ = new QComboBox;
	for (const char *key : fontKeys)
		fontRef_->addItem(text((QByteArray("Theme.Font.") + key).constData()),
				  QString::fromLatin1(themeRefPrefix) + QString::fromLatin1(key));
	fontRef_->addItem(text("Editor.Own"), QString());
	fontFamily_ = new QFontComboBox;
	fontSize_ = number(4, 400, QString(), QStringLiteral(" pt"), text("Editor.Font"));
	bold_ = toggle(text("Editor.Bold.Short"), text("Editor.Bold"));
	italic_ = toggle(text("Editor.Italic.Short"), text("Editor.Italic"));
	imagePath_ = new QLineEdit;
	auto *browse = new QPushButton(text("Editor.Image.Browse"));
	useThemeLogo_ = new QCheckBox(text("Editor.Image.ThemeLogo"));
	fromStep_ = spin(1, 10);
	untilStep_ = spin(0, 10);
	untilStep_->setSpecialValueText(text("Editor.UntilStep.End"));

	lf->addRow(label(text("Editor.Name")), layerName_);
	lf->addRow(label(text("Editor.Box")), row({x_, y_, w_, h_}));
	textRow_ = text_;
	lf->addRow(label(text("Editor.Text")), text_);
	auto *colorLine = row({colorRef_, colorSwatch_});
	colorLine->setStretch(0, 1);
	colorRow_ = wrap(colorLine);
	lf->addRow(label(text("Editor.Color")), colorRow_);
	radiusLabel_ = label(text("Editor.Radius"));
	auto *lookRow = row({radiusLabel_, radius_, label(text("Editor.Opacity")), opacity_});
	lookRow->setStretch(1, 1);
	lookRow->setStretch(3, 1);
	lf->addRow(label(text("Editor.Look")), lookRow);
	auto *fontLayout = new QVBoxLayout;
	fontLayout->setContentsMargins(0, 0, 0, 0);
	fontLayout->setSpacing(4);
	auto *fontLine = row({fontRef_, fontSize_, bold_, italic_});
	fontLine->setStretch(0, 1);
	fontLayout->addLayout(fontLine);
	fontLayout->addWidget(fontFamily_);
	fontRows_ = wrap(fontLayout);
	lf->addRow(label(text("Editor.Font")), fontRows_);
	auto *imageLayout = new QVBoxLayout;
	imageLayout->setContentsMargins(0, 0, 0, 0);
	imageLayout->setSpacing(4);
	auto *imageLine = row({imagePath_, browse});
	imageLine->setStretch(0, 1);
	imageLayout->addLayout(imageLine);
	imageLayout->addWidget(useThemeLogo_);
	imageRow_ = wrap(imageLayout);
	lf->addRow(label(text("Editor.Image")), imageRow_);
	auto *stepsRow = row({fromStep_, label(text("Editor.UntilStep")), untilStep_});
	stepsRow->setStretch(0, 1);
	stepsRow->setStretch(2, 1);
	lf->addRow(label(text("Editor.FromStep")), stepsRow);
	tp->addWidget(section(text("Editor.Layer")));
	tp->addWidget(layerBox_);

	tp->addStretch(1);

	// ---- Theme tab
	auto *themePage = new QWidget;
	auto *th = new QVBoxLayout(themePage);
	th->setContentsMargins(6, 6, 6, 6);
	th->setSpacing(4);
	themes_ = new QComboBox;
	themes_->setToolTip(text("Editor.Theme.Active.Tip"));
	auto *newTheme = look::iconButton(look::icon::plus, text("Editor.Theme.New.Tip"), QStringLiteral("+"));
	auto *removeTheme = look::iconButton(look::icon::trash, text("Editor.Theme.Remove.Tip"), QStringLiteral("-"));
	auto *themeRow = row({themes_, newTheme, removeTheme});
	themeRow->setStretch(0, 1);
	th->addLayout(themeRow);
	auto *tf = form();
	themeName_ = new QLineEdit;
	tf->addRow(label(text("Editor.Name")), themeName_);
	for (const char *key : colorKeys) {
		auto *button = new QPushButton;
		button->setIconSize(QSize(18, 10));
		button->setToolTip(text("Editor.Color.Pick.Tip"));
		button->setStyleSheet(QStringLiteral("text-align: left;"));
		themeColors_.append(button);
		tf->addRow(label(text((QByteArray("Theme.Color.") + key).constData())), button);
	}
	for (const char *key : fontKeys) {
		auto *family = new QFontComboBox;
		auto *size = number(4, 400, QString(), QStringLiteral(" pt"), text("Editor.Font"));
		auto *bold = toggle(text("Editor.Bold.Short"), text("Editor.Bold"));
		themeFonts_.append(family);
		themeFontSizes_.append(size);
		themeFontBold_.append(bold);
		auto *line = row({family, size, bold});
		line->setStretch(0, 1);
		tf->addRow(label(text((QByteArray("Theme.Font.") + key).constData())), line);
	}
	themeLogo_ = new QLineEdit;
	auto *browseLogo = new QPushButton(text("Editor.Image.Browse"));
	auto *logoLine = row({themeLogo_, browseLogo});
	logoLine->setStretch(0, 1);
	tf->addRow(label(text("Editor.Theme.Logo")), logoLine);
	th->addLayout(tf);
	auto *themeHint = new QLabel(text("Editor.Theme.Hint"));
	themeHint->setObjectName("muted");
	themeHint->setWordWrap(true);
	th->addWidget(themeHint);
	th->addStretch(1);

	// Long pages scroll, so the editor fits a laptop screen.
	// Only vertically: the page always takes the width of the visible area, never more, so the
	// column cannot slide sideways (with a trackpad either).
	auto scrolling = [this](QWidget *page) {
		auto *area = new QScrollArea;
		area->setWidget(page);
		area->setWidgetResizable(true);
		area->setFrameShape(QFrame::NoFrame);
		area->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
		page->setMinimumWidth(0);
		area->viewport()->installEventFilter(this);
		pages_.insert(area->viewport(), page);
		return area;
	};
	tabs_ = new QTabWidget;
	tabs_->addTab(scrolling(templatePage), text("Editor.Tab.Template"));
	tabs_->addTab(scrolling(themePage), text("Editor.Tab.Theme"));
	tabs_->setMinimumWidth(360);
	tabs_->setMaximumWidth(400);
	// Combo boxes ask for the width of their longest item (the font list's is huge): a short
	// minimum, so the column never grows past the tab. (The tabs are not the dialog's children
	// yet: they are searched themselves.)
	for (auto *combo : tabs_->findChildren<QComboBox *>()) {
		combo->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
		combo->setMinimumContentsLength(6);
	}

	// ---- Preview
	preview_ = new TemplatePreview;
	preview_->setToolTip(text("Editor.Preview.Tip"));
	previewData_ = new QComboBox;
	previewData_->setToolTip(text("Editor.Preview.Data.Tip"));
	previewStep_ = spin(1, 10);
	auto *revert = new QPushButton(text("Editor.Revert"));
	revert->setToolTip(text("Editor.Revert.Tip"));
	auto *close = new QPushButton(text("Editor.Close"));
	// One line under the preview: what it shows, at which step, and the editor's two buttons.
	auto *previewRow = row({label(text("Editor.Preview.Data")), previewData_, label(text("Editor.Preview.Step")),
				previewStep_, revert, close});
	previewRow->setStretch(1, 1);
	auto *hint = new QLabel(text("Editor.Preview.Hint"));
	hint->setObjectName("muted");
	hint->setWordWrap(true);
	auto *right = new QVBoxLayout;
	right->setSpacing(4);
	right->addWidget(preview_, 1);
	right->addWidget(hint);
	right->addLayout(previewRow);

	auto *body = new QHBoxLayout(this);
	body->setContentsMargins(8, 8, 8, 8);
	body->setSpacing(8);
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
	// New template: a copy of the chosen one, or one of the presets.
	connect(newTemplate, &QPushButton::clicked, this, [this, newTemplate] {
		if (!controller_)
			return;
		QMenu menu(this);
		auto *copyAction = menu.addAction(text("Editor.Template.Copy"));
		menu.addSection(text("Editor.Template.Presets"));
		QHash<const QAction *, QString> presets;
		for (const auto &key : presetTemplateKeys())
			presets.insert(
				menu.addAction(text((QByteArray("Template.Preset.") + key.toLatin1()).constData())),
				key);
		const QAction *chosen = menu.exec(newTemplate->mapToGlobal(QPoint(0, newTemplate->height())));
		OverlayTemplate t;
		if (chosen == copyAction && currentTemplate())
			t = copyOf(*currentTemplate());
		else if (presets.contains(chosen))
			t = presetTemplate(presets.value(chosen));
		else
			return;
		templateId_ = t.id;
		layerId_.clear();
		controller_->editTemplate(t);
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
	connect(radius_, &QSpinBox::valueChanged, this, [this](int v) { editLayer([&](Layer &l) { l.radius = v; }); });
	connect(opacity_, &QSpinBox::valueChanged, this,
		[this](int v) { editLayer([&](Layer &l) { l.opacity = v; }); });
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
			else
				l.font.size = 0; // Back to a theme font: the theme's size too.
			l.fontRef = ref;
		});
	});
	connect(fontFamily_, &QFontComboBox::currentFontChanged, this,
		[this](const QFont &f) { editLayer([&](Layer &l) { l.font.family = f.family(); }); });
	connect(fontSize_, &QSpinBox::valueChanged, this,
		[this](int v) { editLayer([&](Layer &l) { l.font.size = v; }); });
	connect(bold_, &QAbstractButton::toggled, this,
		[this](bool v) { editLayer([&](Layer &l) { l.font.bold = v; }); });
	connect(italic_, &QAbstractButton::toggled, this,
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
	// New theme: a copy of the active one, or one of the presets.
	connect(newTheme, &QPushButton::clicked, this, [this, newTheme] {
		if (!controller_)
			return;
		QMenu menu(this);
		auto *copyAction = menu.addAction(text("Editor.Theme.Copy"));
		menu.addSection(text("Editor.Theme.Presets"));
		QHash<QAction *, QString> presets;
		for (const auto &key : presetThemeKeys())
			presets.insert(menu.addAction(text((QByteArray("Theme.Preset.") + key.toLatin1()).constData())),
				       key);
		const QAction *chosen = menu.exec(newTheme->mapToGlobal(QPoint(0, newTheme->height())));
		Theme theme;
		if (chosen == copyAction && currentTheme()) {
			theme = *currentTheme();
			theme.id = newId();
			theme.name = text("Editor.Copy").arg(currentTheme()->name);
		} else if (presets.contains(const_cast<QAction *>(chosen))) {
			theme = presetTheme(presets.value(const_cast<QAction *>(chosen)));
		} else {
			return;
		}
		controller_->editTheme(theme);
		controller_->setActiveTheme(theme.id);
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
		connect(themeFontBold_[i], &QAbstractButton::toggled, this,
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

bool TemplateEditor::eventFilter(QObject *watched, QEvent *event)
{
	if (event->type() == QEvent::Resize)
		if (QWidget *page = pages_.value(watched))
			page->setFixedWidth(static_cast<QWidget *>(watched)->width());
	return QDialog::eventFilter(watched, event);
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
	// No layer chosen: empty fields, not the last layer's values.
	layerBox_->setVisible(l != nullptr);
	if (l) {
		setText(layerName_, l->name);
		x_->setValue(qRound(l->rect.x()));
		y_->setValue(qRound(l->rect.y()));
		w_->setValue(qRound(l->rect.width()));
		h_->setValue(qRound(l->rect.height()));
		const bool hasText = l->kind == LayerKind::Text || l->kind == LayerKind::Qr;
		text_->setEnabled(hasText);
		setText(text_, hasText ? l->text : QString());
		// Only what the layer's kind has: a text has a text, a colour and a font; a colour a colour
		// and corners; an image a file and corners. Opacity and steps for every kind.
		const bool isText = l->kind == LayerKind::Text || l->kind == LayerKind::Qr;
		const bool isImage = l->kind == LayerKind::Image;
		layerForm_->setRowVisible(text_, isText);
		layerForm_->setRowVisible(colorRow_, !isImage);
		layerForm_->setRowVisible(fontRows_, l->kind == LayerKind::Text);
		layerForm_->setRowVisible(imageRow_, isImage);
		radiusLabel_->setVisible(!isText);
		radius_->setVisible(!isText);
		colorRow_->setEnabled(l->kind != LayerKind::Image);
		const bool themeColor = l->color.startsWith(QLatin1String(themeRefPrefix));
		colorRef_->setCurrentIndex(themeColor ? qMax(0, colorRef_->findData(l->color))
						      : colorRef_->count() - 1);
		colorSwatch_->setIcon(swatch(project.resolveColor(l->color)));
		colorSwatch_->setEnabled(!themeColor);
		radius_->setEnabled(l->kind == LayerKind::Color || l->kind == LayerKind::Image);
		radius_->setValue(l->radius);
		opacity_->setValue(l->opacity);
		fontRows_->setEnabled(l->kind == LayerKind::Text);
		const bool themeFont = l->fontRef.startsWith(QLatin1String(themeRefPrefix));
		fontRef_->setCurrentIndex(themeFont ? qMax(0, fontRef_->findData(l->fontRef)) : fontRef_->count() - 1);
		const FontSpec font = project.resolveFont(*l);
		fontFamily_->setCurrentFont(QFont(font.family));
		fontSize_->setValue(qRound(font.size > 0 ? font.size : 40));
		bold_->setChecked(font.bold);
		italic_->setChecked(font.italic);
		// With a theme font only the size can be the layer's own.
		for (auto *w : std::initializer_list<QWidget *>{fontFamily_, bold_, italic_})
			w->setEnabled(!themeFont);
		fontSize_->setEnabled(true);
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
	const Theme *theme = nullptr;
	if (const auto *item = project.item(previewData_->currentData().toString())) {
		values = project.valuesFor(*item);
		theme = project.themeFor(*item); // The row's own theme, as on air.
	} else
		for (const auto &f : t->fields())
			values.insert(f, QStringLiteral("{%1}").arg(f));
	const int step = qBound(0, previewStep_->value() - 1, t->steps - 1);
	scene_->build(project, *t, values, step, theme);
	preview_->setContent(scene_->source(), *t, step);
	preview_->setSelected(layerId_);
}

} // namespace quickoverlay
