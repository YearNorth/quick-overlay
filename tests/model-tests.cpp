// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 YearNorth
#include "model/project.hpp"

#include <QJsonArray>
#include <QJsonDocument>
#include <QColor>
#include <QJsonObject>
#include <QSet>

#include <algorithm>
#include <cmath>

#include <cstdio>

using namespace quickoverlay;

namespace {
int failures = 0;
void check(bool ok, const char *what)
{
	std::printf("%s %s\n", ok ? "PASS" : "FAIL", what);
	if (!ok)
		++failures;
}
} // namespace

int main()
{
	// ---- Fields
	{
		const QHash<QString, QString> v{{"name", "Anna Rossi"}, {"role", "Cardiologa"}};
		check(fillFields("{name} – {role}", v) == QStringLiteral("Anna Rossi – Cardiologa"),
		      "fillFields: two fields");
		check(fillFields("{ name }", v) == QStringLiteral("Anna Rossi"), "fillFields: spaces inside braces");
		check(fillFields("{missing}!", v) == QStringLiteral("!"), "fillFields: unknown field is empty");
		check(fillFields("{{name}}", v) == QStringLiteral("{name}"), "fillFields: doubled braces are literal");
		check(fillFields("a {b", v) == QStringLiteral("a {b") && fillFields("{}", v) == QStringLiteral("{}"),
		      "fillFields: unclosed or empty braces are literal");
		check(fieldNames("{a} {b} {a} {{c}}") == QStringList({"a", "b"}),
		      "fieldNames: unique, in order, no escapes");
	}

	// ---- Defaults
	const Project d = Project::defaults();
	{
		check(d.themes.size() == presetThemeKeys().size() && d.activeTheme() == &d.themes.first(),
		      "defaults: the preset themes, the first active");
		check(d.channels.size() == 1, "defaults: one channel");
		check(d.channels.first().transition.isEmpty(), "defaults: the channel follows OBS's transition");
		Project own = d;
		own.channels.first().transition = QStringLiteral("Stinger");
		check(Project::fromJson(own.toJson()).channels.first().transition == QStringLiteral("Stinger") &&
			      Project::fromJson(d.toJson()).channels.first().transition.isEmpty(),
		      "channel transition: its own kind is saved, following OBS stays empty");
		check(d.templates.size() == presetTemplateKeys().size() && d.templates.first().steps == 2 &&
			      d.templates.first().autoOutMs == 8000,
		      "defaults: a two-step lower third that goes out by itself");
		check(d.templates.first().fields() == QStringList({"name", "role"}), "defaults: template fields");
		check(d.resolveColor("theme:primary") == QStringLiteral("#3D7BFF"), "resolveColor: theme reference");
		check(d.resolveColor("#112233") == QStringLiteral("#112233"), "resolveColor: literal colour");
		check(d.resolveColor("theme:nothing").isEmpty(), "resolveColor: unknown key is empty");
		const auto &name = d.templates.first().layers[2];
		check(d.resolveFont(name).bold && d.resolveFont(name).size == 46, "resolveFont: theme font");
		const auto &role = d.templates.first().layers[3];
		check(!role.visibleInStep(0) && role.visibleInStep(1), "steps: the role appears at the second step");
	}

	// ---- Preset themes: complete, distinct, legible
	{
		const auto keys = presetThemeKeys();
		QSet<QString> backgrounds;
		bool complete = true;
		bool legible = true;
		for (const auto &key : keys) {
			const Theme t = presetTheme(key);
			for (const char *k :
			     {themeKey::primary, themeKey::secondary, themeKey::text, themeKey::background})
				complete = complete && QColor(t.colors.value(k)).isValid();
			for (const char *k : {themeKey::titles, themeKey::body})
				complete = complete && !t.fonts.value(k).family.isEmpty() &&
					   t.fonts.value(k).size >= 24;
			// Text on its band: WCAG contrast of at least 7:1 (AAA), as titles are read at a distance.
			auto luminance = [](const QColor &c) {
				auto channel = [](double v) {
					return v <= 0.03928 ? v / 12.92 : std::pow((v + 0.055) / 1.055, 2.4);
				};
				return 0.2126 * channel(c.redF()) + 0.7152 * channel(c.greenF()) +
				       0.0722 * channel(c.blueF());
			};
			const double a = luminance(QColor(t.colors.value(themeKey::text)));
			const double b = luminance(QColor(t.colors.value(themeKey::background)));
			legible = legible && (std::max(a, b) + 0.05) / (std::min(a, b) + 0.05) >= 7.0;
			backgrounds.insert(t.colors.value(themeKey::background));
		}
		check(keys.size() >= 6 && complete, "presets: every colour and font set");
		check(legible, "presets: text on band contrast at least 7:1");
		check(backgrounds.size() == keys.size(), "presets: each looks different");
		setPresetThemeNames({{"dark", "Scuro"}});
		check(presetTheme("dark").name == QStringLiteral("Scuro") &&
			      presetTheme("light").name == QStringLiteral("light"),
		      "presets: names from the plugin's language, else the key");
		check(presetTheme("dark").id != presetTheme("dark").id, "presets: a new id each time");
		setPresetThemeNames({});
	}

	// ---- Preset templates: inside the picture, themed, with sensible steps
	{
		bool inside = true;
		bool themed = true;
		bool steps = true;
		QSet<QString> names;
		for (const auto &key : presetTemplateKeys()) {
			const OverlayTemplate t = presetTemplate(key);
			names.insert(t.name);
			for (const auto &l : t.layers) {
				inside = inside && QRectF(0, 0, t.width, t.height).contains(l.rect) &&
					 !l.rect.isEmpty();
				steps = steps && l.fromStep < t.steps;
				// Every colour and font comes from the theme, and resolves in every preset theme.
				for (const auto &themeKey : presetThemeKeys()) {
					Project q;
					q.themes = {presetTheme(themeKey)};
					q.activeThemeId = q.themes.first().id;
					if (l.kind != LayerKind::Image)
						themed = themed && QColor(q.resolveColor(l.color)).isValid();
					if (l.kind == LayerKind::Text)
						themed = themed && l.fontRef.startsWith(QLatin1String("theme:")) &&
							 !q.resolveFont(l).family.isEmpty();
				}
			}
		}
		check(presetTemplateKeys().size() >= 7 && names.size() == presetTemplateKeys().size(),
		      "preset templates: each with a name of its own");
		check(inside, "preset templates: every layer inside 1920 x 1080");
		check(themed, "preset templates: colours and fonts from the theme, in every preset theme");
		check(steps, "preset templates: layers appear at a step the template has");
		check(presetTemplate("nextUp").fields() == QStringList({"time", "title"}) &&
			      presetTemplate("question").fields() == QStringList({"question", "author"}) &&
			      presetTemplate("logo").fields().isEmpty(),
		      "preset templates: their fields");
		setPresetTemplateTexts({{"template.nextUp", "A seguire"}, {"label.next", "A seguire"}});
		const auto next = presetTemplate("nextUp");
		check(next.name == QStringLiteral("A seguire") && next.layers[4].text == QStringLiteral("A seguire"),
		      "preset templates: names and captions in the plugin's language");
		setPresetTemplateTexts({});
		check(presetTemplate("nextUp").layers[4].text == QStringLiteral("label.next") ||
			      presetTemplate("nextUp").layers[4].text == QStringLiteral("Next up"),
		      "preset templates: a caption without translation stays readable");
		// A theme font at a size of the layer's own.
		Project q = Project::defaults();
		const auto slate = presetTemplate("slate");
		check(q.resolveFont(slate.layers[1]).size == 96 && q.resolveFont(slate.layers[1]).bold,
		      "resolveFont: the theme's font at the layer's size");
	}

	// ---- Changing theme changes every template
	{
		Project p = d;
		Theme t = defaultTheme("Cliente");
		t.colors.insert("primary", "#FF0000");
		p.themes.append(t);
		p.activeThemeId = t.id;
		check(p.resolveColor("theme:primary") == QStringLiteral("#FF0000"),
		      "theme: switching the active theme");
		p.activeThemeId = "gone";
		check(p.activeTheme() == &p.themes.first(), "theme: an unknown active theme falls back to the first");
	}

	// ---- Rundown values and titles
	Project p = d;
	DataList speakers;
	speakers.id = newId();
	speakers.name = "Relatori";
	speakers.columns = {"name", "role"};
	speakers.rows = {{newId(), {"Anna Rossi", "Cardiologa"}}, {newId(), {"Marco Bianchi"}}};
	p.lists.append(speakers);
	const QString tpl = p.templates.first().id;
	const QString channel = p.channels.first().id;
	RundownItem fromRow{newId(), {}, tpl, channel, speakers.id, speakers.rows[0].id, {}, {}};
	RundownItem overridden{
		newId(), {}, tpl, channel, speakers.id, speakers.rows[1].id, {{"role", "Chirurgo"}}, p.themes[1].id};
	RundownItem own{newId(), "Sponsor", tpl, channel, {}, {}, {{"name", "ACME"}}, {}};
	p.rundown = {fromRow, overridden, own};
	{
		check(p.valuesFor(fromRow).value("role") == QStringLiteral("Cardiologa"), "valuesFor: from the row");
		check(p.valuesFor(overridden).value("role") == QStringLiteral("Chirurgo") &&
			      p.valuesFor(overridden).value("name") == QStringLiteral("Marco Bianchi"),
		      "valuesFor: own values over the row's");
		check(p.titleOf(fromRow) == QStringLiteral("Anna Rossi"), "titleOf: first template field");
		check(p.titleOf(own) == QStringLiteral("Sponsor"), "titleOf: label first");
		check(p.autoOutFor(fromRow) == 8000 && p.autoOutFor(own) == 8000, "autoOutFor: the template's");
		check(p.themeFor(fromRow) == p.activeTheme() && p.themeFor(overridden) == &p.themes[1],
		      "themeFor: the event's theme, or the item's own");
		check(p.resolveColor("theme:text", p.themeFor(overridden)) == QStringLiteral("#12161C") &&
			      p.resolveColor("theme:text") == QStringLiteral("#FFFFFF"),
		      "resolveColor: with the item's theme");

		// A list with its own column names fills the template's fields by position.
		Project italian = p;
		DataList it;
		it.id = newId();
		it.columns = {"Nome", "Ruolo"};
		it.rows = {{newId(), {"Luca Verdi", "Moderatore"}}};
		italian.lists.append(it);
		RundownItem byPosition{newId(), {}, tpl, channel, it.id, it.rows[0].id, {}, {}};
		const auto v = italian.valuesFor(byPosition);
		check(v.value("name") == QStringLiteral("Luca Verdi") &&
			      v.value("role") == QStringLiteral("Moderatore") &&
			      v.value("Nome") == QStringLiteral("Luca Verdi"),
		      "valuesFor: fields by position when the columns have other names");

		// A correction in the list is on air too: the item points to the row.
		Project q = p;
		q.lists.first().rows.first().values[0] = "Anna Rossi Verdi";
		check(q.titleOf(fromRow) == QStringLiteral("Anna Rossi Verdi"), "rundown: follows a corrected row");
		q.lists.first().rows.removeFirst();
		check(q.valuesFor(fromRow).isEmpty() && q.titleOf(fromRow) == QStringLiteral("Lower third"),
		      "rundown: a removed row leaves the item empty, not broken");
	}

	// ---- Rundown and lists stay consistent
	{
		Project q = p;
		check(q.moveRundownItem(2, 0) && q.rundown[0].id == own.id && q.rundown[1].id == fromRow.id,
		      "moveRundownItem: to the top");
		check(!q.moveRundownItem(0, 3) && !q.moveRundownItem(-1, 0) && !q.moveRundownItem(1, 1),
		      "moveRundownItem: out of range or in place refused");
		q.removeRows(speakers.id, {speakers.rows[0].id});
		check(q.lists.first().rows.size() == 1 && q.rundown.size() == 2 && !q.item(fromRow.id),
		      "removeRows: the row and its rundown item go");
		q.removeList(speakers.id);
		check(q.lists.isEmpty() && q.rundown.size() == 1 && q.rundown.first().id == own.id,
		      "removeList: its items go, items without a list stay");
		q.removeRundownItems({own.id});
		check(q.rundown.isEmpty(), "removeRundownItems");
		const auto added = p.itemsForRows(speakers.id, {speakers.rows[1].id, speakers.rows[0].id});
		check(added.size() == 2 && added[0].rowId == speakers.rows[0].id && added[0].templateId == tpl &&
			      added[0].channelId == channel && added[0].id != added[1].id,
		      "itemsForRows: in the list's order, with the first template and channel");
		check(p.itemsForRows("missing", {"x"}).isEmpty(), "itemsForRows: unknown list");
		check(added[0].themeId == p.activeTheme()->id, "itemsForRows: every new row has a theme of its own");
	}

	// ---- The rundown as a table
	{
		Project q = p;
		check(q.rundownFields() == QStringList({"name", "role"}), "rundownFields: the used template's fields");
		q.extraColumns = {"sala"};
		check(q.rundownFields() == QStringList({"name", "role", "sala"}),
		      "rundownFields: then the added columns");
		// A correction on a row from a list: kept, and gone when the source's value is written back.
		check(q.setItemValue(fromRow.id, "role", "Primario"), "setItemValue: known item");
		check(q.item(fromRow.id)->values.value("role") == QStringLiteral("Primario") &&
			      q.valuesFor(*q.item(fromRow.id)).value("role") == QStringLiteral("Primario") &&
			      q.sourceValuesFor(*q.item(fromRow.id)).value("role") == QStringLiteral("Cardiologa"),
		      "setItemValue: a correction over the source");
		q.setItemValue(fromRow.id, "role", "Cardiologa");
		check(!q.item(fromRow.id)->values.contains("role"),
		      "setItemValue: the source's value removes the correction");
		q.setItemValue(own.id, "name", "");
		check(!q.item(own.id)->values.contains("name"), "setItemValue: emptied on an item without a source");
		check(!q.setItemValue("missing", "name", "x"), "setItemValue: unknown item");
		// Renaming a column renames the field everywhere.
		check(!q.renameField("name", "role") && !q.renameField("name", " ") && !q.renameField("name", "a{b"),
		      "renameField: refused onto an existing, empty or braced name");
		q.setItemValue(fromRow.id, "role", "Primario");
		check(q.renameField("role", "qualifica"), "renameField: done");
		check(q.templates.first().fields() == QStringList({"name", "qualifica"}) &&
			      q.item(fromRow.id)->values.value("qualifica") == QStringLiteral("Primario") &&
			      q.lists.first().columns == QStringList({"name", "qualifica"}) &&
			      q.valuesFor(*q.item(overridden.id)).value("qualifica") == QStringLiteral("Chirurgo"),
		      "renameField: templates, corrections, lists' columns");
		check(!q.removeField("name") && q.removeField("sala") && !q.extraColumns.contains("sala"),
		      "removeField: only a column no template uses");
	}

	// ---- What is on air changed?
	{
		Project q = p;
		const auto *item = q.item(fromRow.id);
		const QByteArray before = q.renderSignature(*item);
		check(q.renderSignature(*item) == before, "renderSignature: stable");
		q.setItemValue(own.id, "name", "Altro");
		check(q.renderSignature(*q.item(fromRow.id)) == before,
		      "renderSignature: another item's edit changes nothing");
		q.setItemValue(fromRow.id, "role", "Primario");
		check(q.renderSignature(*q.item(fromRow.id)) != before, "renderSignature: a value");
		q.setItemValue(fromRow.id, "role", "Cardiologa");
		q.themes.first().colors.insert("primary", "#123456");
		check(q.renderSignature(*q.item(fromRow.id)) != before, "renderSignature: the theme");
		Project r = p;
		r.templates.first().autoOutMs = 1234;
		check(r.renderSignature(*r.item(fromRow.id)) != before, "renderSignature: the template's time");
	}

	// ---- JSON round trip
	{
		const QByteArray json = p.toJson();
		const Project r = Project::fromJson(json);
		check(r.toJson() == json, "json: round trip is stable");
		check(r.rundown.size() == 3 && r.rundown[1].themeId == p.themes[1].id && r.rundown[0].themeId.isEmpty(),
		      "json: rundown items and their theme");
		check(r.templates.first().layers[3].fromStep == 1 && r.templates.first().layers[3].untilStep == -1,
		      "json: layer steps");
		check(r.lists.first().rows[1].values == QStringList({"Marco Bianchi"}), "json: list rows");
		Project rounded = p;
		rounded.templates.first().layers[0].radius = 24;
		rounded.templates.first().layers[0].opacity = 60;
		const Project back = Project::fromJson(rounded.toJson());
		check(back.templates.first().layers[0].radius == 24 && back.templates.first().layers[0].opacity == 60 &&
			      back.templates.first().layers[1].radius == 0 &&
			      back.templates.first().layers[1].opacity == 100,
		      "json: corners and opacity, defaults left out");
		check(r.activeThemeId == p.activeThemeId, "json: active theme");
	}

	// ---- Robust reading
	{
		check(Project::fromJson("").templates.size() == presetTemplateKeys().size(),
		      "fromJson: empty document gives the defaults");
		check(Project::fromJson("{\"version\":0}").templates.size() == presetTemplateKeys().size(),
		      "fromJson: no version gives the defaults");

		auto root = QJsonDocument::fromJson(p.toJson()).object();
		auto templates = root.value("templates").toArray();
		auto t = templates[0].toObject();
		auto layers = t.value("layers").toArray();
		layers.append(QJsonObject{{"id", "future"}, {"kind", "video3d"}, {"rect", QJsonArray{0, 0, 1, 1}}});
		layers.append(QJsonObject{{"id", layers[0].toObject().value("id")},
					  {"kind", "text"},
					  {"rect", QJsonArray{0, 0, 1, 1}}});
		layers.append(QJsonObject{{"kind", "text"}, {"rect", QJsonArray{0, 0, 1, 1}}});
		layers.append(QJsonObject{{"id", "badrect"}, {"kind", "text"}, {"rect", QJsonArray{0, 0}}});
		layers.append(QJsonObject{{"id", "odd"},
					  {"kind", "color"},
					  {"rect", QJsonArray{0, 0, 1, 1}},
					  {"radius", -5},
					  {"opacity", 250}});
		layers.append(QJsonObject{{"id", "steps"},
					  {"kind", "text"},
					  {"rect", QJsonArray{0, 0, 1, 1}},
					  {"fromStep", 9},
					  {"untilStep", -4}});
		layers.append(QJsonValue("not an object"));
		t.insert("layers", layers);
		templates[0] = t;
		root.insert("templates", templates);
		root.insert("channels", QJsonArray{});
		root.insert("activeTheme", "missing");
		root.insert("version", 99);
		const Project r = Project::fromJson(QJsonDocument(root).toJson());
		const auto &rl = r.templates.first().layers;
		check(rl.size() == 6, "fromJson: unknown kinds, repeated or missing ids and bad rects are skipped");
		check(rl[4].radius == 0 && rl[4].opacity == 100, "fromJson: corners and opacity clamped");
		check(rl.last().fromStep == 1 && rl.last().untilStep == 1, "fromJson: steps clamped to the template");
		check(r.channels.size() == 1, "fromJson: a project always has a channel");
		check(r.activeTheme() && r.activeThemeId == r.themes.first().id,
		      "fromJson: a missing active theme is fixed");
		check(r.rundown.size() == 3, "fromJson: a newer schema is read as far as it can be");
	}

	std::printf("%s: %d failure(s)\n", failures ? "FAILED" : "OK", failures);
	return failures ? 1 : 0;
}
