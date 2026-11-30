// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 YearNorth
// Style sheet, palette and icons adapted from the EasyMatrix panel (matrix-dock.cpp), through
// MultiMonitor's look.cpp. TAKE is EasyMatrix's: red and bold.
#include "ui/look.hpp"

#include <obs-module.h>

#include <QMessageBox>
#include <QPixmap>
#include <QPushButton>
#include <QStyle>
#include <QVariant>

namespace quickoverlay::look {

const QColor surface(0x2D, 0x2F, 0x37);
const QColor surfaceHigh(0x38, 0x3B, 0x45);
const QColor line(0x3F, 0x42, 0x4E);
const QColor text(0xE9, 0xEA, 0xF0);
const QColor muted(0xA0, 0xA3, 0xB4);
const QColor accent(0x4C, 0x7F, 0xE0);
const QColor faint(0x6E, 0x71, 0x80);
const QColor live(0x2F, 0xAE, 0x3C);
const QColor onAir(0xE0, 0x39, 0x3A);
const QColor pending(0xE8, 0x93, 0x0F);

QString styleSheet()
{
	return QStringLiteral(R"(
#quickOverlay, QDialog, QMenu, QMessageBox { background: #23242b; color: #e9eaf0; }
#quickOverlay { font-size: 12px; }
QLabel { color: #e9eaf0; background: transparent; }
QPushButton, QToolButton { background: #2d2f37; color: #e9eaf0; border: 1px solid #3f424e; border-radius: 4px; padding: 3px 9px; min-height: 18px; }
QPushButton:hover, QToolButton:hover { background: #383b45; }
QPushButton:disabled, QToolButton:disabled { color: #6e7180; background: #292a31; border-color: #363842; }
QPushButton:checked, QToolButton:checked { background: #383b45; border-color: #4c7fe0; }
QPushButton:focus, QToolButton:focus { border-color: #3f424e; } /* OBS's themes mark the focused button: in the suite every button looks the same. */
QPushButton:checked:focus, QToolButton:checked:focus { border-color: #4c7fe0; }
QComboBox, QLineEdit, QSpinBox { background: #2d2f37; color: #e9eaf0; border: 1px solid #3f424e; border-radius: 4px; padding: 3px 6px; min-height: 18px; selection-background-color: #4c7fe0; }
QComboBox:hover, QLineEdit:hover, QSpinBox:hover { border-color: #4b4f5d; }
QComboBox:focus, QLineEdit:focus, QSpinBox:focus { border-color: #4c7fe0; }
QComboBox::drop-down { border: 0; width: 18px; }
QComboBox QAbstractItemView { background: #2d2f37; color: #e9eaf0; border: 1px solid #3f424e; selection-background-color: #4c7fe0; outline: 0; }
QCheckBox { color: #e9eaf0; }
QMenu { border: 1px solid #3f424e; padding: 4px; }
QMenu::item { padding: 4px 18px 4px 10px; border-radius: 3px; }
QMenu::item:selected { background: #4c7fe0; color: white; }
QMenu::item:disabled { color: #6e7180; }
QMenu::separator { height: 1px; background: #3f424e; margin: 4px 6px; }
QToolTip { background: #1a1b21; color: #e9eaf0; border: 1px solid #3f424e; }
QListWidget { background: #1c1d23; color: #e9eaf0; border: 1px solid #3f424e; border-radius: 4px; outline: 0; }
QListWidget::item { padding: 3px 6px; border-left: 3px solid transparent; }
QListWidget::item:selected { background: #383b45; color: #e9eaf0; }
QScrollBar:vertical { background: transparent; width: 8px; margin: 0; }
QScrollBar::handle:vertical { background: #3f424e; border-radius: 4px; min-height: 24px; }
QScrollBar:horizontal { background: transparent; height: 8px; margin: 0; }
QScrollBar::handle:horizontal { background: #3f424e; border-radius: 4px; min-width: 24px; }
QScrollBar::add-line, QScrollBar::sub-line { width: 0; height: 0; }
QScrollBar::add-page, QScrollBar::sub-page { background: transparent; }
QPushButton[iconOnly="true"] { padding: 0; min-width: 24px; max-width: 24px; min-height: 24px; max-height: 24px; }
#take { font-weight: 700; }
#take:enabled { background: #e0393a; border-color: #e0393a; color: white; }
#take:enabled:hover { background: #ef4a4b; }
#sectionTitle { font-weight: 600; }
QTabWidget::pane { border: 1px solid #3f424e; border-radius: 4px; top: -1px; }
QTabBar::tab { background: transparent; color: #a0a3b4; border: 1px solid #3f424e; padding: 4px 12px; min-height: 18px; }
QTabBar::tab:first { border-top-left-radius: 5px; }
QTabBar::tab:last { border-top-right-radius: 5px; border-left: 0; }
QTabBar::tab:selected { background: #383b45; color: #e9eaf0; }
QDoubleSpinBox, QFontComboBox { background: #2d2f37; color: #e9eaf0; border: 1px solid #3f424e; border-radius: 4px; padding: 3px 6px; min-height: 18px; }
QDoubleSpinBox:focus { border-color: #4c7fe0; }
QWidget:disabled QLabel { color: #6e7180; }
QScrollArea, QScrollArea > QWidget > QWidget { background: transparent; }
#step { color: #e9eaf0; font-weight: 600; }
#countdown { color: #e8930f; font-weight: 600; }
#notice, #muted { color: #a0a3b4; font-size: 11px; }
)");
}

namespace icon {
#define LINE(body) \
	"<g fill=\"none\" stroke=\"COLOR\" stroke-width=\"1.5\" stroke-linecap=\"round\" stroke-linejoin=\"round\">" body "</g>"
const char *previous = LINE(R"(<path d="M10 3.5L5.5 8l4.5 4.5"/>)");
const char *next = LINE(R"(<path d="M6 3.5l4.5 4.5L6 12.5"/>)");
// Two chevrons: on to the next step.
const char *continueStep = LINE(R"(<path d="M3.5 3.5L8 8l-4.5 4.5M8.5 3.5L13 8l-4.5 4.5"/>)");
// EasyMatrix's cross.
const char *clear = LINE(R"(<path d="M4 4l8 8M12 4l-8 8"/>)");
// A sheet with rows and an arrow in: read a list from a CSV file.
const char *importCsv = LINE(
	R"(<path d="M9.5 1.8H4a1 1 0 0 0-1 1v10.4a1 1 0 0 0 1 1h8a1 1 0 0 0 1-1V5.3z"/><path d="M9.5 1.8v3.5H13M5.5 8.5h5M5.5 11h5"/>)");
// EasyMatrix's information sign.
const char *info = LINE(R"(<circle cx="8" cy="8" r="6.2"/><path d="M8 7.2v4.2"/><circle cx="8" cy="4.9" r=".45"/>)");
// Three rows with bullets: the lists.
const char *lists = LINE(
	R"(<path d="M6 4h8M6 8h8M6 12h8"/><circle cx="2.8" cy="4" r=".6"/><circle cx="2.8" cy="8" r=".6"/><circle cx="2.8" cy="12" r=".6"/>)");
// EasyMatrix's layers, plus and trash.
const char *editor = LINE(R"(<path d="M8 2.2l6 3.1-6 3.1-6-3.1z"/><path d="M2 8.2l6 3.1 6-3.1M2 11l6 3.1 6-3.1"/>)");
const char *plus = LINE(R"(<path d="M8 3v10M3 8h10"/>)");
const char *trash =
	LINE(R"(<path d="M2.5 4.2h11M6.2 4.2V2.6h3.6v1.6M3.8 4.2l.7 9.2h7l.7-9.2M6.6 6.8v4.2M9.4 6.8v4.2"/>)");
// A circular arrow: read the file again.
const char *reload = LINE(R"(<path d="M13 8a5 5 0 1 1-1.5-3.6"/><path d="M11.8 1.8v2.8H9"/>)");
// A table with a row or a column marked, and a plus or a minus: rows and columns of the rundown.
const char *rowAdd =
	LINE(R"(<rect x="1.8" y="2.8" width="9" height="10.4" rx="1"/><path d="M1.8 8h9M13.2 6v4M11.2 8h4"/>)");
const char *rowRemove = LINE(R"(<rect x="1.8" y="2.8" width="9" height="10.4" rx="1"/><path d="M1.8 8h9M11.2 8h4"/>)");
const char *columnAdd =
	LINE(R"(<rect x="2.8" y="1.8" width="10.4" height="9" rx="1"/><path d="M8 1.8v9M8 11.2v4M6 13.2h4"/>)");
const char *columnRemove =
	LINE(R"(<rect x="2.8" y="1.8" width="10.4" height="9" rx="1"/><path d="M8 1.8v9M6 13.2h4"/>)");
const char *up = LINE(R"(<path d="M3.5 10L8 5.5l4.5 4.5"/>)");
const char *down = LINE(R"(<path d="M3.5 6L8 10.5 12.5 6"/>)");
#undef LINE
} // namespace icon

namespace {
// Rendered through Qt's SVG image plugin, which OBS ships. A null pixmap means it is missing.
QPixmap svgPixmap(const char *body, const QColor &color, int points = 16)
{
	const int side = points * 2; // Drawn at 2x; Qt scales it down on standard screens.
	const QByteArray svg = QByteArray("<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 16 16\" width=\"") +
			       QByteArray::number(side) + "\" height=\"" + QByteArray::number(side) + "\">" +
			       QByteArray(body).replace("COLOR", color.name().toLatin1()) + "</svg>";
	QPixmap pixmap;
	if (!pixmap.loadFromData(svg, "SVG"))
		return {};
	pixmap.setDevicePixelRatio(2.0);
	return pixmap;
}
} // namespace

QIcon lineIcon(const char *body)
{
	QIcon result;
	const auto normal = svgPixmap(body, text);
	if (normal.isNull())
		return result;
	result.addPixmap(normal, QIcon::Normal);
	result.addPixmap(svgPixmap(body, faint), QIcon::Disabled);
	return result;
}

QPushButton *iconButton(const char *body, const QString &description, const QString &fallbackText)
{
	auto *button = new QPushButton;
	button->setProperty("iconOnly", true);
	button->setIcon(lineIcon(body));
	if (button->icon().isNull()) // Without the SVG plugin: a letter rather than a blank button.
		button->setText(fallbackText);
	button->setToolTip(description);
	button->setAccessibleName(description);
	button->setIconSize(QSize(14, 14));
	button->setFixedSize(26, 26);
	return button;
}

void setStyleProperty(QWidget *widget, const char *name, const QString &value)
{
	if (widget->property(name).toString() == value)
		return;
	widget->setProperty(name, value);
	widget->style()->unpolish(widget);
	widget->style()->polish(widget);
}

bool confirm(QWidget *parent, const QString &title, const QString &question, const QString &action)
{
	QMessageBox box(parent);
	box.setStyleSheet(styleSheet());
	box.setIcon(QMessageBox::Warning);
	box.setWindowTitle(title);
	box.setTextFormat(Qt::PlainText); // Names are data, never markup.
	box.setText(question);
	auto *accept = box.addButton(action, QMessageBox::AcceptRole);
	auto *cancel = box.addButton(QString::fromUtf8(obs_module_text("Common.Cancel")), QMessageBox::RejectRole);
	box.setDefaultButton(cancel);
	box.exec();
	return box.clickedButton() == accept;
}

} // namespace quickoverlay::look
