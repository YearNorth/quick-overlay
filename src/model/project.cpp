// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 YearNorth
#include "model/project.hpp"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSet>
#include <QUuid>

#include <algorithm>

namespace quickoverlay {

QString newId()
{
	return QUuid::createUuid().toString(QUuid::WithoutBraces);
}

// ---- Fields ------------------------------------------------------------------------------------

namespace {
// Walks "{name}" placeholders: `onText` gets literal runs, `onField` the names. "{{" and "}}" are
// literal braces; an unclosed "{" is literal text.
template<typename Text, typename Field> void walkFields(const QString &text, Text onText, Field onField)
{
	QString run;
	for (int i = 0; i < text.size(); ++i) {
		const QChar c = text[i];
		if ((c == QLatin1Char('{') || c == QLatin1Char('}')) && i + 1 < text.size() && text[i + 1] == c) {
			run += c;
			++i;
			continue;
		}
		if (c == QLatin1Char('{')) {
			const int end = text.indexOf(QLatin1Char('}'), i + 1);
			if (end > i + 1) {
				onText(run);
				run.clear();
				onField(text.mid(i + 1, end - i - 1).trimmed());
				i = end;
				continue;
			}
		}
		run += c;
	}
	onText(run);
}
} // namespace

QString fillFields(const QString &text, const QHash<QString, QString> &values)
{
	QString result;
	walkFields(
		text, [&](const QString &run) { result += run; },
		[&](const QString &name) { result += values.value(name); });
	return result;
}

QStringList fieldNames(const QString &text)
{
	QStringList names;
	walkFields(
		text, [](const QString &) {},
		[&](const QString &name) {
			if (!name.isEmpty() && !names.contains(name))
				names.append(name);
		});
	return names;
}

QStringList OverlayTemplate::fields() const
{
	QStringList names;
	for (const auto &layer : layers) {
		if (layer.kind != LayerKind::Text && layer.kind != LayerKind::Qr)
			continue;
		for (const auto &name : fieldNames(layer.text))
			if (!names.contains(name))
				names.append(name);
	}
	return names;
}

// ---- Theme -------------------------------------------------------------------------------------

namespace {
struct Preset {
	const char *key;
	const char *primary;
	const char *secondary;
	const char *text;
	const char *background;
	FontSpec titles;
	FontSpec body;
};

// Background with a little transparency where it helps the picture behind; full where legibility
// comes first (high contrast, for LED walls and projectors in light rooms).
const Preset presets[] = {
	{"dark", "#3D7BFF", "#1C2230", "#FFFFFF", "#E6121620", {"Arial", 46, true, false}, {"Arial", 30, false, false}},
	{"light", "#E4002B", "#EEF1F4", "#12161C", "#F2FFFFFF", {"Arial", 46, true, false}, {"Arial", 30, false, false}},
	{"congress",
	 "#00B3A6",
	 "#0F3A63",
	 "#FFFFFF",
	 "#E60A2540",
	 {"Trebuchet MS", 46, true, false},
	 {"Trebuchet MS", 30, false, false}},
	{"corporate",
	 "#FFB400",
	 "#123E8C",
	 "#FFFFFF",
	 "#EB0B2C6B",
	 {"Verdana", 42, true, false},
	 {"Verdana", 28, false, false}},
	{"elegant",
	 "#C9A227",
	 "#262626",
	 "#F4EFE3",
	 "#E6161616",
	 {"Georgia", 46, true, false},
	 {"Georgia", 30, false, true}},
	{"contrast",
	 "#FFD400",
	 "#000000",
	 "#FFFFFF",
	 "#FF000000",
	 {"Arial Black", 46, false, false},
	 {"Arial", 32, true, false}},
};

QHash<QString, QString> &presetNames()
{
	static QHash<QString, QString> names;
	return names;
}
} // namespace

QStringList presetThemeKeys()
{
	QStringList keys;
	for (const auto &p : presets)
		keys.append(QString::fromLatin1(p.key));
	return keys;
}

void setPresetThemeNames(const QHash<QString, QString> &names)
{
	presetNames() = names;
}

Theme presetTheme(const QString &key)
{
	const Preset *preset = &presets[0];
	for (const auto &p : presets)
		if (key == QLatin1String(p.key))
			preset = &p;
	Theme theme;
	theme.id = newId();
	theme.name = presetNames().value(QString::fromLatin1(preset->key), QString::fromLatin1(preset->key));
	theme.colors.insert(themeKey::primary, QString::fromLatin1(preset->primary));
	theme.colors.insert(themeKey::secondary, QString::fromLatin1(preset->secondary));
	theme.colors.insert(themeKey::text, QString::fromLatin1(preset->text));
	theme.colors.insert(themeKey::background, QString::fromLatin1(preset->background));
	theme.fonts.insert(themeKey::titles, preset->titles);
	theme.fonts.insert(themeKey::body, preset->body);
	return theme;
}

Theme defaultTheme(const QString &name)
{
	Theme theme = presetTheme(QStringLiteral("dark"));
	theme.name = name;
	return theme;
}

// ---- Lists -------------------------------------------------------------------------------------

const DataRow *DataList::row(const QString &rowId) const
{
	for (const auto &r : rows)
		if (r.id == rowId)
			return &r;
	return nullptr;
}

QHash<QString, QString> DataList::valuesOf(const DataRow &r) const
{
	QHash<QString, QString> values;
	for (int i = 0; i < columns.size(); ++i)
		values.insert(columns[i], i < r.values.size() ? r.values[i] : QString());
	return values;
}

// ---- Project -----------------------------------------------------------------------------------

namespace {
template<typename T> const T *byId(const QVector<T> &list, const QString &id)
{
	if (id.isEmpty())
		return nullptr;
	for (const auto &x : list)
		if (x.id == id)
			return &x;
	return nullptr;
}
} // namespace

const Theme *Project::theme(const QString &id) const
{
	return byId(themes, id);
}

const Theme *Project::activeTheme() const
{
	if (const auto *t = theme(activeThemeId))
		return t;
	return themes.isEmpty() ? nullptr : &themes.first();
}

const OverlayTemplate *Project::findTemplate(const QString &id) const
{
	return byId(templates, id);
}

const DataList *Project::list(const QString &id) const
{
	return byId(lists, id);
}

const RundownItem *Project::item(const QString &id) const
{
	return byId(rundown, id);
}

QHash<QString, QString> Project::valuesFor(const RundownItem &it) const
{
	QHash<QString, QString> values;
	if (const auto *l = list(it.listId))
		if (const auto *r = l->row(it.rowId)) {
			values = l->valuesOf(*r);
			// A field the list has no column for takes the column in its position: a file with
			// "Nome;Ruolo" fills a template with {name} and {role}.
			if (const auto *t = findTemplate(it.templateId)) {
				const auto fields = t->fields();
				for (int i = 0; i < fields.size(); ++i)
					if (!l->columns.contains(fields[i]) && i < r->values.size())
						values.insert(fields[i], r->values[i]);
			}
		}
	for (auto i = it.values.cbegin(); i != it.values.cend(); ++i)
		values.insert(i.key(), i.value());
	return values;
}

QString Project::titleOf(const RundownItem &it) const
{
	if (!it.label.trimmed().isEmpty())
		return it.label.trimmed();
	const auto *t = findTemplate(it.templateId);
	const auto values = valuesFor(it);
	// The template's fields in order, so "name" comes before "role" as on screen.
	if (t)
		for (const auto &f : t->fields())
			if (!values.value(f).trimmed().isEmpty())
				return values.value(f).trimmed();
	for (const auto &v : values)
		if (!v.trimmed().isEmpty())
			return v.trimmed();
	return t ? t->name : QString();
}

QHash<QString, QString> Project::sourceValuesFor(const RundownItem &it) const
{
	RundownItem plain = it;
	plain.values.clear();
	return valuesFor(plain);
}

const Theme *Project::themeFor(const RundownItem &it) const
{
	if (const auto *t = theme(it.themeId))
		return t;
	return activeTheme();
}

QString Project::resolveColor(const QString &color, const Theme *theme) const
{
	if (!color.startsWith(QLatin1String(themeRefPrefix)))
		return color;
	const auto *t = theme ? theme : activeTheme();
	return t ? t->colors.value(color.mid(int(qstrlen(themeRefPrefix)))) : QString();
}

FontSpec Project::resolveFont(const Layer &layer, const Theme *theme) const
{
	if (!layer.fontRef.startsWith(QLatin1String(themeRefPrefix)))
		return layer.font;
	const auto *t = theme ? theme : activeTheme();
	FontSpec font = t ? t->fonts.value(layer.fontRef.mid(int(qstrlen(themeRefPrefix))), layer.font) : layer.font;
	// The theme's font at a size of the layer's own: a full screen title, a small caption.
	if (layer.font.size > 0)
		font.size = layer.font.size;
	return font;
}

QByteArray Project::renderSignature(const RundownItem &it) const
{
	QByteArray s = it.templateId.toUtf8();
	auto add = [&s](const QString &v) {
		s += '\x1f' + v.toUtf8();
	};
	if (const auto *t = findTemplate(it.templateId)) {
		add(QString::number(t->width) + 'x' + QString::number(t->height) + '/' + QString::number(t->steps) +
		    '/' + QString::number(t->autoOutMs));
		for (const auto &l : t->layers) {
			add(l.id);
			add(QString::number(int(l.kind)));
			add(QStringLiteral("%1,%2,%3,%4")
				    .arg(l.rect.x())
				    .arg(l.rect.y())
				    .arg(l.rect.width())
				    .arg(l.rect.height()));
			add(l.text);
			add(l.color);
			add(l.fontRef);
			add(l.font.family + QString::number(l.font.size) + QString::number(l.font.bold) +
			    QString::number(l.font.italic));
			add(l.imagePath);
			add(QStringLiteral("%1/%2/%3/%4").arg(l.radius).arg(l.opacity).arg(l.fromStep).arg(l.untilStep));
		}
	}
	if (const auto *theme = themeFor(it)) {
		add(theme->id);
		QStringList keys = theme->colors.keys();
		keys.sort();
		for (const auto &k : keys)
			add(k + '=' + theme->colors.value(k));
		keys = theme->fonts.keys();
		keys.sort();
		for (const auto &k : keys) {
			const auto f = theme->fonts.value(k);
			add(k + '=' + f.family + QString::number(f.size) + QString::number(f.bold) +
			    QString::number(f.italic));
		}
		add(theme->logoPath);
	}
	const auto values = valuesFor(it);
	QStringList keys = values.keys();
	keys.sort();
	for (const auto &k : keys)
		add(k + '=' + values.value(k));
	return s;
}

int Project::autoOutFor(const RundownItem &it) const
{
	const auto *t = findTemplate(it.templateId);
	return t ? t->autoOutMs : 0;
}

// ---- The rundown as a table --------------------------------------------------------------------

QStringList Project::rundownFields() const
{
	QStringList fields;
	auto add = [&](const QString &f) {
		if (!f.isEmpty() && !fields.contains(f))
			fields.append(f);
	};
	for (const auto &t : templates) {
		bool used = false;
		for (const auto &it : rundown)
			used = used || it.templateId == t.id;
		if (used)
			for (const auto &f : t.fields())
				add(f);
	}
	for (const auto &f : extraColumns)
		add(f);
	for (const auto &it : rundown) {
		QStringList own = it.values.keys();
		own.sort();
		for (const auto &f : own)
			add(f);
	}
	return fields;
}

bool Project::fieldInUse(const QString &field) const
{
	for (const auto &t : templates)
		if (t.fields().contains(field))
			return true;
	return false;
}

bool Project::setItemValue(const QString &itemId, const QString &field, const QString &value)
{
	for (auto &it : rundown)
		if (it.id == itemId) {
			const bool linked = list(it.listId) && list(it.listId)->row(it.rowId);
			// The source's own value back, or an empty cell on an item without a source: no
			// correction to keep.
			if ((linked && sourceValuesFor(it).value(field) == value) || (!linked && value.isEmpty()))
				it.values.remove(field);
			else
				it.values.insert(field, value);
			return true;
		}
	return false;
}

bool Project::renameField(const QString &from, const QString &to)
{
	const QString name = to.trimmed();
	if (from.isEmpty() || name.isEmpty() || name == from || rundownFields().contains(name) ||
	    name.contains(QLatin1Char('{')) || name.contains(QLatin1Char('}')))
		return false;
	for (auto &t : templates)
		for (auto &l : t.layers) {
			// {from} and { from } as fillFields reads them.
			l.text.replace(QStringLiteral("{%1}").arg(from), QStringLiteral("{%1}").arg(name));
			l.text.replace(QStringLiteral("{ %1 }").arg(from), QStringLiteral("{%1}").arg(name));
		}
	for (auto &it : rundown)
		if (it.values.contains(from))
			it.values.insert(name, it.values.take(from));
	for (auto &l : lists)
		for (auto &c : l.columns)
			if (c == from)
				c = name;
	for (auto &c : extraColumns)
		if (c == from)
			c = name;
	return true;
}

bool Project::removeField(const QString &field)
{
	if (fieldInUse(field))
		return false;
	extraColumns.removeAll(field);
	for (auto &it : rundown)
		it.values.remove(field);
	return true;
}

// ---- Rundown and lists ------------------------------------------------------------------------

bool Project::moveRundownItem(int from, int to)
{
	if (from < 0 || from >= rundown.size() || to < 0 || to >= rundown.size() || from == to)
		return false;
	rundown.move(from, to);
	return true;
}

void Project::removeRundownItems(const QStringList &ids)
{
	rundown.erase(std::remove_if(rundown.begin(), rundown.end(),
				     [&](const RundownItem &it) { return ids.contains(it.id); }),
		      rundown.end());
}

void Project::removeRows(const QString &listId, const QStringList &rowIds)
{
	for (auto &l : lists)
		if (l.id == listId)
			l.rows.erase(std::remove_if(l.rows.begin(), l.rows.end(),
						    [&](const DataRow &r) { return rowIds.contains(r.id); }),
				     l.rows.end());
	rundown.erase(
		std::remove_if(rundown.begin(), rundown.end(),
			       [&](const RundownItem &it) { return it.listId == listId && rowIds.contains(it.rowId); }),
		rundown.end());
}

void Project::removeList(const QString &listId)
{
	lists.erase(std::remove_if(lists.begin(), lists.end(), [&](const DataList &l) { return l.id == listId; }),
		    lists.end());
	rundown.erase(std::remove_if(rundown.begin(), rundown.end(),
				     [&](const RundownItem &it) { return it.listId == listId; }),
		      rundown.end());
}

QVector<RundownItem> Project::itemsForRows(const QString &listId, const QStringList &rowIds,
					   const QString &templateId) const
{
	QVector<RundownItem> items;
	const auto *l = list(listId);
	if (!l)
		return items;
	const QString tpl = findTemplate(templateId) ? templateId
			    : templates.isEmpty()    ? QString()
						     : templates.first().id;
	const QString channel = channels.isEmpty() ? QString() : channels.first().id;
	const QString theme = activeTheme() ? activeTheme()->id : QString();
	// In the list's order, whatever the order of the ids.
	for (const auto &r : l->rows)
		if (rowIds.contains(r.id)) {
			RundownItem it;
			it.id = newId();
			it.templateId = tpl;
			it.channelId = channel;
			it.listId = listId;
			it.rowId = r.id;
			it.themeId = theme;
			items.append(it);
		}
	return items;
}

// ---- JSON --------------------------------------------------------------------------------------

namespace {
const char *kindName(LayerKind kind)
{
	switch (kind) {
	case LayerKind::Image:
		return "image";
	case LayerKind::Color:
		return "color";
	case LayerKind::Qr:
		return "qr";
	case LayerKind::Text:
		break;
	}
	return "text";
}

bool kindFrom(const QString &name, LayerKind &kind)
{
	static const QHash<QString, LayerKind> kinds{{QStringLiteral("text"), LayerKind::Text},
						     {QStringLiteral("image"), LayerKind::Image},
						     {QStringLiteral("color"), LayerKind::Color},
						     {QStringLiteral("qr"), LayerKind::Qr}};
	if (!kinds.contains(name))
		return false;
	kind = kinds.value(name);
	return true;
}

QJsonObject fontJson(const FontSpec &f)
{
	QJsonObject o{{"family", f.family}, {"size", f.size}};
	if (f.bold)
		o.insert("bold", true);
	if (f.italic)
		o.insert("italic", true);
	return o;
}

FontSpec fontFrom(const QJsonObject &o)
{
	return {o.value("family").toString(), o.value("size").toDouble(), o.value("bold").toBool(),
		o.value("italic").toBool()};
}

QJsonObject stringsJson(const QHash<QString, QString> &map)
{
	QJsonObject o;
	for (auto i = map.cbegin(); i != map.cend(); ++i)
		o.insert(i.key(), i.value());
	return o;
}

QHash<QString, QString> stringsFrom(const QJsonObject &o)
{
	QHash<QString, QString> map;
	for (auto i = o.begin(); i != o.end(); ++i)
		if (i.value().isString())
			map.insert(i.key(), i.value().toString());
	return map;
}

QJsonArray stringArray(const QStringList &list)
{
	QJsonArray a;
	for (const auto &s : list)
		a.append(s);
	return a;
}

QStringList stringsOf(const QJsonArray &a)
{
	QStringList list;
	for (const auto &v : a)
		list.append(v.toString());
	return list;
}

// Reads an array of objects with an "id": skips what is not an object, has no id or repeats one.
template<typename T, typename Read> QVector<T> readList(const QJsonValue &value, Read read)
{
	QVector<T> list;
	QSet<QString> seen;
	for (const auto &v : value.toArray()) {
		if (!v.isObject())
			continue;
		const auto o = v.toObject();
		const QString id = o.value("id").toString();
		if (id.isEmpty() || seen.contains(id))
			continue;
		T item;
		item.id = id;
		if (!read(o, item))
			continue;
		seen.insert(id);
		list.append(item);
	}
	return list;
}
} // namespace

QByteArray Project::toJson() const
{
	QJsonObject root{{"version", schemaVersion}, {"activeTheme", activeThemeId}};

	QJsonArray themesJson;
	for (const auto &t : themes) {
		QJsonObject fonts;
		for (auto i = t.fonts.cbegin(); i != t.fonts.cend(); ++i)
			fonts.insert(i.key(), fontJson(i.value()));
		QJsonObject o{{"id", t.id}, {"name", t.name}, {"colors", stringsJson(t.colors)}, {"fonts", fonts}};
		if (!t.logoPath.isEmpty())
			o.insert("logo", t.logoPath);
		themesJson.append(o);
	}
	root.insert("themes", themesJson);

	QJsonArray templatesJson;
	for (const auto &t : templates) {
		QJsonArray layers;
		for (const auto &l : t.layers) {
			QJsonObject o{{"id", l.id},
				      {"kind", kindName(l.kind)},
				      {"name", l.name},
				      {"rect", QJsonArray{l.rect.x(), l.rect.y(), l.rect.width(), l.rect.height()}}};
			if (!l.text.isEmpty())
				o.insert("text", l.text);
			if (!l.color.isEmpty())
				o.insert("color", l.color);
			if (!l.fontRef.isEmpty())
				o.insert("fontRef", l.fontRef);
			if (!l.font.family.isEmpty() || l.font.size > 0)
				o.insert("font", fontJson(l.font));
			if (!l.imagePath.isEmpty())
				o.insert("image", l.imagePath);
			if (l.radius > 0)
				o.insert("radius", l.radius);
			if (l.opacity != 100)
				o.insert("opacity", l.opacity);
			if (l.fromStep != 0)
				o.insert("fromStep", l.fromStep);
			if (l.untilStep >= 0)
				o.insert("untilStep", l.untilStep);
			layers.append(o);
		}
		templatesJson.append(QJsonObject{{"id", t.id},
						 {"name", t.name},
						 {"width", t.width},
						 {"height", t.height},
						 {"steps", t.steps},
						 {"autoOutMs", t.autoOutMs},
						 {"layers", layers}});
	}
	root.insert("templates", templatesJson);

	QJsonArray listsJson;
	for (const auto &l : lists) {
		QJsonArray rows;
		for (const auto &r : l.rows)
			rows.append(QJsonObject{{"id", r.id}, {"values", stringArray(r.values)}});
		QJsonObject o{{"id", l.id}, {"name", l.name}, {"columns", stringArray(l.columns)}, {"rows", rows}};
		if (!l.sourcePath.isEmpty())
			o.insert("source", l.sourcePath);
		if (!l.sheet.isEmpty())
			o.insert("sheet", l.sheet);
		if (!l.header)
			o.insert("header", false);
		listsJson.append(o);
	}
	root.insert("lists", listsJson);

	QJsonArray rundownJson;
	for (const auto &it : rundown) {
		QJsonObject o{{"id", it.id}, {"template", it.templateId}, {"channel", it.channelId}};
		if (!it.label.isEmpty())
			o.insert("label", it.label);
		if (!it.listId.isEmpty()) {
			o.insert("list", it.listId);
			o.insert("row", it.rowId);
		}
		if (!it.values.isEmpty())
			o.insert("values", stringsJson(it.values));
		if (!it.themeId.isEmpty())
			o.insert("theme", it.themeId);
		rundownJson.append(o);
	}
	root.insert("rundown", rundownJson);

	QJsonArray channelsJson;
	for (const auto &c : channels) {
		QJsonObject o{{"id", c.id}, {"name", c.name}};
		if (!c.transition.isEmpty())
			o.insert("transition", c.transition);
		channelsJson.append(o);
	}
	root.insert("channels", channelsJson);
	if (!extraColumns.isEmpty())
		root.insert("columns", stringArray(extraColumns));

	return QJsonDocument(root).toJson(QJsonDocument::Compact);
}

Project Project::fromJson(const QByteArray &json)
{
	const auto doc = QJsonDocument::fromJson(json);
	if (!doc.isObject() || doc.object().value("version").toInt() < 1)
		return defaults();
	const auto root = doc.object();
	Project p;

	p.themes = readList<Theme>(root.value("themes"), [](const QJsonObject &o, Theme &t) {
		t.name = o.value("name").toString();
		t.colors = stringsFrom(o.value("colors").toObject());
		const auto fonts = o.value("fonts").toObject();
		for (auto i = fonts.begin(); i != fonts.end(); ++i)
			if (i.value().isObject())
				t.fonts.insert(i.key(), fontFrom(i.value().toObject()));
		t.logoPath = o.value("logo").toString();
		return true;
	});
	p.activeThemeId = root.value("activeTheme").toString();

	p.templates = readList<OverlayTemplate>(root.value("templates"), [](const QJsonObject &o, OverlayTemplate &t) {
		t.name = o.value("name").toString();
		t.width = qBound(16, o.value("width").toInt(1920), 16384);
		t.height = qBound(16, o.value("height").toInt(1080), 16384);
		t.steps = qBound(1, o.value("steps").toInt(1), 64);
		t.autoOutMs = qMax(0, o.value("autoOutMs").toInt(0));
		t.layers = readList<Layer>(o.value("layers"), [&t](const QJsonObject &lo, Layer &l) {
			if (!kindFrom(lo.value("kind").toString(), l.kind))
				return false; // A layer kind from a newer version: skipped, not misread.
			const auto r = lo.value("rect").toArray();
			if (r.size() != 4)
				return false;
			l.rect = QRectF(r[0].toDouble(), r[1].toDouble(), r[2].toDouble(), r[3].toDouble());
			l.name = lo.value("name").toString();
			l.text = lo.value("text").toString();
			l.color = lo.value("color").toString();
			l.fontRef = lo.value("fontRef").toString();
			l.font = fontFrom(lo.value("font").toObject());
			l.imagePath = lo.value("image").toString();
			l.radius = qBound(0, lo.value("radius").toInt(0), 4096);
			l.opacity = qBound(0, lo.value("opacity").toInt(100), 100);
			l.fromStep = qBound(0, lo.value("fromStep").toInt(0), t.steps - 1);
			l.untilStep = lo.contains("untilStep")
					      ? qBound(l.fromStep, lo.value("untilStep").toInt(), t.steps - 1)
					      : -1;
			return true;
		});
		return true;
	});

	p.lists = readList<DataList>(root.value("lists"), [](const QJsonObject &o, DataList &l) {
		l.name = o.value("name").toString();
		l.columns = stringsOf(o.value("columns").toArray());
		l.sourcePath = o.value("source").toString();
		l.sheet = o.value("sheet").toString();
		l.header = o.value("header").toBool(true);
		l.rows = readList<DataRow>(o.value("rows"), [](const QJsonObject &ro, DataRow &r) {
			r.values = stringsOf(ro.value("values").toArray());
			return true;
		});
		return true;
	});

	p.channels = readList<Channel>(root.value("channels"), [](const QJsonObject &o, Channel &c) {
		c.name = o.value("name").toString();
		c.transition = o.value("transition").toString();
		return true;
	});

	p.rundown = readList<RundownItem>(root.value("rundown"), [](const QJsonObject &o, RundownItem &it) {
		it.label = o.value("label").toString();
		it.templateId = o.value("template").toString();
		it.channelId = o.value("channel").toString();
		it.listId = o.value("list").toString();
		it.rowId = o.value("row").toString();
		it.values = stringsFrom(o.value("values").toObject());
		it.themeId = o.value("theme").toString();
		return true;
	});

	p.extraColumns = stringsOf(root.value("columns").toArray());

	// Every project has a channel to play on; the defaults only fill what is missing.
	if (p.channels.isEmpty())
		p.channels.append({newId(), QStringLiteral("1"), {}});
	if (p.themes.isEmpty())
		p.themes.append(defaultTheme(QStringLiteral("Default")));
	if (!p.theme(p.activeThemeId))
		p.activeThemeId = p.themes.first().id;
	return p;
}

Project Project::defaults()
{
	Project p;
	for (const auto &key : presetThemeKeys())
		p.themes.append(presetTheme(key));
	p.activeThemeId = p.themes.first().id;
	p.channels.append({newId(), QStringLiteral("1"), {}});
	for (const auto &key : presetTemplateKeys())
		p.templates.append(presetTemplate(key));
	return p;
}

// ---- Preset templates --------------------------------------------------------------------------

namespace {
QHash<QString, QString> &presetTexts()
{
	static QHash<QString, QString> texts;
	return texts;
}

QString presetText(const char *key, const char *fallback)
{
	return presetTexts().value(QString::fromLatin1(key), QString::fromUtf8(fallback));
}

struct LayerSpec {
	LayerKind kind;
	const char *name;
	QRectF rect;
	const char *color;
	const char *text = "";
	const char *fontRef = "";
	double size = 0; // The theme's font at this size; 0: the theme's size.
	int radius = 0;
	int opacity = 100;
	int fromStep = 0;
	const char *image = "";
};

OverlayTemplate make(const char *key, const char *fallbackName, int steps, int autoOutMs,
		     std::initializer_list<LayerSpec> specs)
{
	OverlayTemplate t;
	t.id = newId();
	t.name = presetText((QByteArray("template.") + key).constData(), fallbackName);
	t.steps = steps;
	t.autoOutMs = autoOutMs;
	for (const auto &s : specs) {
		Layer l;
		l.id = newId();
		l.kind = s.kind;
		l.name = QString::fromUtf8(s.name);
		l.rect = s.rect;
		l.color = QString::fromUtf8(s.color);
		// A text starting with "label." is a fixed caption, in the plugin's language.
		const QString text = QString::fromUtf8(s.text);
		l.text = text.startsWith(QLatin1String("label.")) ? presetText(s.text, s.text) : text;
		l.fontRef = QString::fromUtf8(s.fontRef);
		l.font.size = s.size;
		l.radius = s.radius;
		l.opacity = s.opacity;
		l.fromStep = s.fromStep;
		l.imagePath = QString::fromUtf8(s.image);
		t.layers.append(l);
	}
	return t;
}

constexpr auto Text = LayerKind::Text;
constexpr auto Color = LayerKind::Color;
constexpr auto Image = LayerKind::Image;
const char *bg = "theme:background";
const char *primary = "theme:primary";
const char *ink = "theme:text";
const char *titles = "theme:titles";
const char *body = "theme:body";
} // namespace

QStringList presetTemplateKeys()
{
	return {QStringLiteral("lowerThird"), QStringLiteral("lowerThirdPill"), QStringLiteral("nextUp"),
		QStringLiteral("question"),   QStringLiteral("banner"),         QStringLiteral("slate"),
		QStringLiteral("logo")};
}

void setPresetTemplateTexts(const QHash<QString, QString> &texts)
{
	presetTexts() = texts;
}

// All in 1920 x 1080, inside the title-safe area (5 % from the edges), with the theme's colours and
// fonts: a template looks right in every theme.
OverlayTemplate presetTemplate(const QString &key)
{
	if (key == QLatin1String("lowerThirdPill"))
		// One line of a rounded pill: the name, the role under it, a dot in the accent colour.
		return make("lowerThirdPill", "Lower third (compact)", 1, 8000,
			    {{Color, "Pill", QRectF(96, 904, 820, 96), bg, "", "", 0, 48},
			     {Color, "Dot", QRectF(124, 932, 40, 40), primary, "", "", 0, 20},
			     {Text, "Name", QRectF(188, 912, 700, 44), ink, "{name}", titles, 36},
			     {Text, "Role", QRectF(188, 956, 700, 34), ink, "{role}", body, 26, 0, 80}});
	if (key == QLatin1String("nextUp"))
		// The next talk: its time in an accent tab, a caption and the title.
		return make("nextUp", "Next up", 1, 10000,
			    {{Color, "Card", QRectF(96, 860, 960, 140), bg, "", "", 0, 18},
			     {Color, "Tab", QRectF(96, 860, 220, 140), primary, "", "", 0, 18},
			     {Color, "Tab edge", QRectF(296, 860, 20, 140), primary},
			     {Text, "Time", QRectF(120, 898, 176, 64), bg, "{time}", titles, 48},
			     {Text, "Caption", QRectF(346, 878, 680, 34), primary, "label.next", body, 26},
			     {Text, "Title", QRectF(346, 914, 680, 64), ink, "{title}", titles, 44}});
	if (key == QLatin1String("question"))
		// A question from the audience; Continue shows who asked it.
		return make("question", "Audience question", 2, 0,
			    {{Color, "Card", QRectF(240, 700, 1440, 300), bg, "", "", 0, 28},
			     {Color, "Rule", QRectF(288, 744, 120, 8), primary, "", "", 0, 4},
			     {Text, "Caption", QRectF(288, 764, 1344, 40), primary, "label.question", body, 28},
			     {Text, "Question", QRectF(288, 816, 1344, 112), ink, "{question}", titles, 44},
			     {Text, "Author", QRectF(288, 940, 1344, 40), ink, "{author}", body, 28, 0, 75, 1}});
	if (key == QLatin1String("banner"))
		// A bar across the top for announcements and sponsors.
		return make("banner", "Banner", 1, 0,
			    {{Color, "Bar", QRectF(0, 54, 1920, 84), bg},
			     {Color, "Accent", QRectF(0, 54, 16, 84), primary},
			     {Text, "Message", QRectF(96, 72, 1728, 48), ink, "{message}", body, 34}});
	if (key == QLatin1String("slate"))
		// A full screen card for breaks and sessions; Continue adds the subtitle.
		return make("slate", "Full screen title", 2, 0,
			    {{Color, "Background", QRectF(0, 0, 1920, 1080), bg},
			     {Text, "Title", QRectF(160, 440, 1600, 150), ink, "{title}", titles, 96},
			     {Color, "Rule", QRectF(160, 612, 240, 8), primary, "", "", 0, 4},
			     {Text, "Subtitle", QRectF(160, 648, 1600, 72), ink, "{subtitle}", body, 44, 0, 85, 1},
			     {Image, "Logo", QRectF(1600, 900, 200, 120), "", "", "", 0, 0, 100, 0, "theme:logo"}});
	if (key == QLatin1String("logo"))
		// The theme's logo in the top right corner, to keep on air.
		return make("logo", "Corner logo", 1, 0,
			    {{Image, "Logo", QRectF(1660, 56, 200, 110), "", "", "", 0, 0, 100, 0, "theme:logo"}});
	// The classic lower third: a band, an accent, the name, and the role at the second step.
	return make("lowerThird", "Lower third", 2, 8000,
		    {{Color, "Band", QRectF(120, 820, 1000, 150), bg},
		     {Color, "Accent", QRectF(120, 820, 10, 150), primary},
		     {Text, "Name", QRectF(160, 838, 940, 60), ink, "{name}", titles},
		     {Text, "Role", QRectF(160, 905, 940, 44), ink, "{role}", body, 0, 0, 100, 1}});
}

} // namespace quickoverlay
