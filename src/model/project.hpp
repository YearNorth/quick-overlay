// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 YearNorth
// What QuickOverlay shows and with which data: themes, templates, lists, the rundown and the
// channels, with their saved format. QtCore only, no OBS: tested on its own (tests/model-tests.cpp).
//
// Everything is addressed by a stable id, never by its name, which the user can change. The JSON
// has a schema version; objects that cannot be read are skipped, the rest of the file is kept.
#pragma once

#include <QByteArray>
#include <QHash>
#include <QRectF>
#include <QString>
#include <QStringList>
#include <QVector>

namespace quickoverlay {

// A new id, unique in practice (a UUID without braces).
QString newId();

// ---- Theme -------------------------------------------------------------------------------------
// The look shared by every template: a template names "primary" or "titles" and the active theme
// says what they are. Changing theme changes every template at once (a new event, a new client).

struct FontSpec {
	QString family;
	double size = 0; // Points at the template's size; 0 = not set.
	bool bold = false;
	bool italic = false;

	bool operator==(const FontSpec &o) const
	{
		return family == o.family && size == o.size && bold == o.bold && italic == o.italic;
	}
};

struct Theme {
	QString id;
	QString name;
	QHash<QString, QString> colors; // Key → "#RRGGBB" or "#AARRGGBB".
	QHash<QString, FontSpec> fonts; // Key → font.
	QString logoPath;               // Local file; empty = none.
};

// The keys every new theme has, so a template can count on them.
namespace themeKey {
inline constexpr const char *primary = "primary";
inline constexpr const char *secondary = "secondary";
inline constexpr const char *text = "text";
inline constexpr const char *background = "background";
inline constexpr const char *titles = "titles";
inline constexpr const char *body = "body";
} // namespace themeKey

// The themes every new collection starts with, and the editor offers to add: modern, calibrated for
// video (contrast, sizes), with fonts present on both macOS and Windows. Each has a stable key; its
// name is the one set with setPresetThemeNames (the plugin's language), else the key.
QStringList presetThemeKeys();
Theme presetTheme(const QString &key);
void setPresetThemeNames(const QHash<QString, QString> &names);
// A new theme: the first preset, with this name.
Theme defaultTheme(const QString &name);

// ---- Template ----------------------------------------------------------------------------------
// The graphic: layers on a canvas. On air it is a private OBS scene (two per channel, A/B); here it
// is only the description of it.

enum class LayerKind { Text, Image, Color, Qr };

// A colour or a font is either the layer's own or a reference to the theme ("theme:primary").
inline constexpr const char *themeRefPrefix = "theme:";

struct Layer {
	QString id;
	LayerKind kind = LayerKind::Text;
	QString name;
	QRectF rect;     // In the template's pixels.
	QString text;    // Text: may hold {field} placeholders. Qr: the encoded content, same rule.
	QString color;   // Text and Qr: ink; Color: fill. "#RRGGBB", "#AARRGGBB" or "theme:key".
	QString fontRef; // "theme:key" or empty for `font`.
	// The layer's own font when fontRef is empty; with a theme font, a size > 0 replaces the
	// theme's (a full screen title in the theme's font, larger).
	FontSpec font;
	QString imagePath; // Image: a local file; "theme:logo" for the theme's logo.
	// Rounded corners, in template pixels (colour and image layers); 0 = square.
	int radius = 0;
	// 0 to 100 %: the whole layer, on top of the alpha of its colour.
	int opacity = 100;
	// Steps (Continue): the layer is shown from `fromStep` to `untilStep` included; -1 = to the end.
	int fromStep = 0;
	int untilStep = -1;

	bool visibleInStep(int step) const { return step >= fromStep && (untilStep < 0 || step <= untilStep); }
};

struct OverlayTemplate {
	QString id;
	QString name;
	int width = 1920;
	int height = 1080;
	QVector<Layer> layers;
	int steps = 1; // Continue moves to the next step; after the last one the graphic goes out.
	// Out by itself this long after the last step is on air; 0 = by hand.
	int autoOutMs = 0;

	// The {field} names its text layers use, in order of first appearance.
	QStringList fields() const;
};

// "{name} – {role}" with the row's values; an unknown field becomes empty, "{{" and "}}" are braces.
QString fillFields(const QString &text, const QHash<QString, QString> &values);
QStringList fieldNames(const QString &text);

// The templates every new collection starts with, and the editor offers to add: lower thirds, next
// up, audience question, banner, full screen title, corner logo. All use the theme's colours and
// fonts, so they look right in every theme. Names and fixed captions ("Next up") come from
// setPresetTemplateTexts ("template.<key>", "label.next", "label.question"), else in English.
QStringList presetTemplateKeys();
OverlayTemplate presetTemplate(const QString &key);
void setPresetTemplateTexts(const QHash<QString, QString> &texts);

// ---- Lists -------------------------------------------------------------------------------------
// The data: speakers, programme, questions. Read from CSV or written in the panel.

struct DataRow {
	QString id;
	QStringList values; // One per column; missing ones are empty.
};

struct DataList {
	QString id;
	QString name;
	QStringList columns;
	QVector<DataRow> rows;
	QString sourcePath; // The file (CSV, Excel) or the link it was read from, if any.
	QString sheet;      // For an Excel workbook: the sheet, by name.
	bool header = true; // The source's first row names the columns.

	const DataRow *row(const QString &rowId) const;
	QHash<QString, QString> valuesOf(const DataRow &row) const;
};

// ---- Rundown -----------------------------------------------------------------------------------
// The show in order: items of any kind. An item points to a list row instead of copying it, so a
// correction in the list is on air too.

struct RundownItem {
	QString id;
	QString label; // Shown in the panel; empty = made from the data.
	QString templateId;
	QString channelId;
	QString listId; // With rowId: the data come from that row.
	QString rowId;
	// Own values: for items without a row, or corrections over the row's, kept when the source
	// is read again.
	QHash<QString, QString> values;
	// The row's theme. Every row has one; an empty or unknown one (a row from an older version)
	// reads as the default theme, the one the editor shows.
	QString themeId;
};

// A channel's transitions last as long as OBS's (Scene Transitions → Duration), as EasyMatrix's
// TAKE does: one duration for the whole suite. The kind is the channel's own, as EasyMatrix's:
// one of OBS's transitions by name, chosen in the panel; empty follows the one chosen in OBS.
struct Channel {
	QString id;
	QString name;
	QString transition;
};

// ---- Project -----------------------------------------------------------------------------------

struct Project {
	static constexpr int schemaVersion = 1;

	QVector<Theme> themes;
	QString activeThemeId;
	QVector<OverlayTemplate> templates;
	QVector<DataList> lists;
	QVector<RundownItem> rundown;
	QVector<Channel> channels;
	// Columns of the rundown the operator added, beyond the templates' fields.
	QStringList extraColumns;

	const Theme *theme(const QString &id) const;
	const Theme *activeTheme() const;
	const OverlayTemplate *findTemplate(const QString &id) const;
	const DataList *list(const QString &id) const;
	const RundownItem *item(const QString &id) const;

	// The values an item puts in its template: the row's, then the item's own on top. A template
	// field the list has no column for takes the column in the same position.
	QHash<QString, QString> valuesFor(const RundownItem &item) const;
	// What the operator reads in the rundown: the label, else the first non-empty value, else the template.
	QString titleOf(const RundownItem &item) const;
	// The values from the item's list row alone, without its corrections.
	QHash<QString, QString> sourceValuesFor(const RundownItem &item) const;
	// The item's own theme, else the event's.
	const Theme *themeFor(const RundownItem &item) const;
	// The theme reference resolved: "theme:primary" → "#…", a literal colour unchanged, unknown → empty.
	// Without a theme: the event's.
	QString resolveColor(const QString &color, const Theme *theme = nullptr) const;
	FontSpec resolveFont(const Layer &layer, const Theme *theme = nullptr) const;
	// Everything that decides how an item looks on air (its template's layers, steps and time, its
	// theme, its values): equal signatures, the same picture. TAKE on the title on air updates it
	// only when this changed.
	QByteArray renderSignature(const RundownItem &item) const;
	// How long each step of an item stays on air: its template's; 0 = by hand.
	int autoOutFor(const RundownItem &item) const;

	// ---- The rundown as a table: one row per item, one column per field.
	// The columns: the fields of the templates the rundown uses, in their order, then the ones
	// the operator added, then any other value an item has.
	QStringList rundownFields() const;
	bool fieldInUse(const QString &field) const; // A template uses it: it cannot be removed.
	// A cell written by the operator. For an item with a list row it is a correction, kept over
	// the row's value; writing the row's value back (or nothing) removes the correction.
	bool setItemValue(const QString &itemId, const QString &field, const QString &value);
	// A column renamed everywhere: templates' {fields}, items' values, lists' columns.
	bool renameField(const QString &from, const QString &to);
	// A column the templates do not use: gone from the added columns and the items' values.
	bool removeField(const QString &field);

	// Rundown and lists, keeping each other consistent: a removed row or list takes its rundown
	// items with it, so the rundown never shows an item that lost its data.
	bool moveRundownItem(int from, int to);
	void removeRundownItems(const QStringList &ids);
	void removeRows(const QString &listId, const QStringList &rowIds);
	void removeList(const QString &listId);
	// New rundown items for rows of a list, with a template and a channel (the first ones if empty).
	QVector<RundownItem> itemsForRows(const QString &listId, const QStringList &rowIds,
					  const QString &templateId = QString()) const;

	QByteArray toJson() const;
	// An empty or unreadable document gives `defaults()`; a newer schema is read as far as it can be.
	static Project fromJson(const QByteArray &json);
	// A new collection: one theme, one channel, one lower third, an empty rundown.
	static Project defaults();
};

} // namespace quickoverlay
