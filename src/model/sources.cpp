// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 YearNorth
#include "model/sources.hpp"

#include <QBuffer>
#include <QFileInfo>
#include <QHash>
#include <QRegularExpression>
#include <QUrl>
#include <QUrlQuery>
#include <QXmlStreamReader>

#include <private/qzipreader_p.h>

#include <cmath>

namespace quickoverlay::sources {

// ---- Excel -------------------------------------------------------------------------------------

namespace {
struct SheetRef {
	QString name;
	QString part; // Path of its XML in the zip.
};

// "BC12" → column 54 (0-based) and row 11 (0-based); -1 when absent.
void cellIndex(const QStringView ref, int &column, int &row)
{
	column = -1;
	row = -1;
	int i = 0;
	int c = 0;
	while (i < ref.size() && ref[i].isLetter()) {
		c = c * 26 + (ref[i].toUpper().unicode() - 'A' + 1);
		++i;
	}
	if (i > 0)
		column = c - 1;
	bool ok = false;
	const int r = ref.mid(i).toInt(&ok);
	if (ok && r > 0)
		row = r - 1;
}

QVector<SheetRef> sheetsOf(QZipReader &zip, QString *error)
{
	QVector<SheetRef> sheets;
	if (!zip.isReadable() || zip.status() != QZipReader::NoError) {
		if (error)
			*error = QStringLiteral("not an Excel file (.xlsx)");
		return sheets;
	}
	// The relationships say which part each sheet's id points to.
	QHash<QString, QString> targets;
	QXmlStreamReader rels(zip.fileData(QStringLiteral("xl/_rels/workbook.xml.rels")));
	while (!rels.atEnd())
		if (rels.readNext() == QXmlStreamReader::StartElement && rels.name() == QLatin1String("Relationship")) {
			QString target = rels.attributes().value(QLatin1String("Target")).toString();
			target = target.startsWith(QLatin1Char('/')) ? target.mid(1) : QStringLiteral("xl/") + target;
			targets.insert(rels.attributes().value(QLatin1String("Id")).toString(), target);
		}
	QXmlStreamReader workbook(zip.fileData(QStringLiteral("xl/workbook.xml")));
	while (!workbook.atEnd())
		if (workbook.readNext() == QXmlStreamReader::StartElement &&
		    workbook.name() == QLatin1String("sheet")) {
			QString id;
			for (const auto &a : workbook.attributes())
				if (a.name() == QLatin1String("id"))
					id = a.value().toString();
			const QString name = workbook.attributes().value(QLatin1String("name")).toString();
			if (targets.contains(id))
				sheets.append({name, targets.value(id)});
		}
	if (sheets.isEmpty() && error)
		*error = QStringLiteral("no sheets in the workbook");
	return sheets;
}

QStringList sharedStrings(QZipReader &zip)
{
	QStringList strings;
	QXmlStreamReader xml(zip.fileData(QStringLiteral("xl/sharedStrings.xml")));
	QString current;
	int phonetic = 0; // Text inside <rPh> is a reading guide, not the cell's text.
	bool inItem = false;
	while (!xml.atEnd()) {
		const auto token = xml.readNext();
		if (token == QXmlStreamReader::StartElement) {
			if (xml.name() == QLatin1String("si")) {
				inItem = true;
				current.clear();
			} else if (xml.name() == QLatin1String("rPh")) {
				++phonetic;
			} else if (xml.name() == QLatin1String("t") && inItem && !phonetic) {
				current += xml.readElementText(QXmlStreamReader::IncludeChildElements);
			}
		} else if (token == QXmlStreamReader::EndElement) {
			if (xml.name() == QLatin1String("si")) {
				strings.append(current);
				inItem = false;
			} else if (xml.name() == QLatin1String("rPh")) {
				--phonetic;
			}
		}
	}
	return strings;
}

QString number(const QString &v)
{
	bool ok = false;
	const double d = v.toDouble(&ok);
	if (ok && std::isfinite(d) && d == std::floor(d) && std::abs(d) < 1e15)
		return QString::number(qint64(d));
	return v;
}
} // namespace

QStringList xlsxSheets(const QByteArray &workbook, QString *error)
{
	QBuffer buffer;
	buffer.setData(workbook);
	buffer.open(QIODevice::ReadOnly);
	QZipReader zip(&buffer);
	QStringList names;
	for (const auto &s : sheetsOf(zip, error))
		names.append(s.name);
	return names;
}

csv::ReadResult readXlsx(const QByteArray &workbook, const QString &sheet, bool header)
{
	csv::ReadResult result;
	QBuffer buffer;
	buffer.setData(workbook);
	buffer.open(QIODevice::ReadOnly);
	QZipReader zip(&buffer);
	const auto sheets = sheetsOf(zip, &result.error);
	if (sheets.isEmpty())
		return result;
	const SheetRef *chosen = &sheets.first();
	if (!sheet.isEmpty()) {
		chosen = nullptr;
		for (const auto &s : sheets)
			if (s.name == sheet)
				chosen = &s;
		if (!chosen) {
			result.error = QStringLiteral("no sheet named %1").arg(sheet);
			return result;
		}
	}
	const QStringList strings = sharedStrings(zip);

	QVector<QStringList> records;
	auto put = [&](int row, int column, const QString &value) {
		if (row < 0 || column < 0 || column > 1000 || row > 100000)
			return;
		while (records.size() <= row)
			records.append(QStringList());
		auto &r = records[row];
		while (r.size() <= column)
			r.append(QString());
		r[column] = value;
	};

	QXmlStreamReader xml(zip.fileData(chosen->part));
	int row = -1;
	int nextColumn = 0;
	while (!xml.atEnd()) {
		if (xml.readNext() != QXmlStreamReader::StartElement)
			continue;
		if (xml.name() == QLatin1String("row")) {
			int unused = 0;
			int r = -1;
			cellIndex(QString(QLatin1Char('A') + xml.attributes().value(QLatin1String("r")).toString()),
				  unused, r);
			row = r >= 0 ? r : row + 1;
			nextColumn = 0;
		} else if (xml.name() == QLatin1String("c")) {
			int column = -1;
			int r = -1;
			cellIndex(xml.attributes().value(QLatin1String("r")), column, r);
			if (column < 0)
				column = nextColumn;
			nextColumn = column + 1;
			const QString type = xml.attributes().value(QLatin1String("t")).toString();
			QString value;
			bool hasValue = false;
			// Reads the cell's children: <v> (value), <is><t> (inline text), <f> (formula: skipped).
			while (!(xml.isEndElement() && xml.name() == QLatin1String("c")) && !xml.atEnd()) {
				xml.readNext();
				if (!xml.isStartElement())
					continue;
				if (xml.name() == QLatin1String("v")) {
					value = xml.readElementText();
					hasValue = true;
				} else if (xml.name() == QLatin1String("t") && type == QLatin1String("inlineStr")) {
					value += xml.readElementText(QXmlStreamReader::IncludeChildElements);
					hasValue = true;
				}
			}
			if (!hasValue)
				continue;
			if (type == QLatin1String("s"))
				value = strings.value(value.toInt());
			else if (type == QLatin1String("b"))
				value = value == QLatin1String("1") ? QStringLiteral("TRUE") : QStringLiteral("FALSE");
			else if (type.isEmpty() || type == QLatin1String("n"))
				value = number(value);
			put(row, column, value);
		}
	}
	if (xml.hasError()) {
		result.error = QStringLiteral("unreadable sheet: %1").arg(xml.errorString());
		return result;
	}
	result = csv::fromRecords(records, header);
	return result;
}

bool isXlsx(const QString &path)
{
	return QFileInfo(path).suffix().compare(QLatin1String("xlsx"), Qt::CaseInsensitive) == 0;
}

// ---- Links -------------------------------------------------------------------------------------

bool isLink(const QString &source)
{
	return source.startsWith(QLatin1String("http://"), Qt::CaseInsensitive) ||
	       source.startsWith(QLatin1String("https://"), Qt::CaseInsensitive);
}

QString csvUrl(const QString &link, QString *error)
{
	const QUrl url(link.trimmed());
	if (!url.isValid() || (url.scheme() != QLatin1String("https") && url.scheme() != QLatin1String("http")) ||
	    url.host().isEmpty()) {
		if (error)
			*error = QStringLiteral("not a web address");
		return {};
	}
	if (url.host() != QLatin1String("docs.google.com") || !url.path().startsWith(QLatin1String("/spreadsheets/d/")))
		return url.toString();

	// The sheet (gid) is in the query or in the fragment, as Google writes it.
	QString gid = QUrlQuery(url).queryItemValue(QStringLiteral("gid"));
	if (gid.isEmpty())
		gid = QUrlQuery(url.fragment()).queryItemValue(QStringLiteral("gid"));
	const QStringList parts = url.path().split(QLatin1Char('/'), Qt::SkipEmptyParts); // spreadsheets, d, …
	QUrl out;
	out.setScheme(QStringLiteral("https"));
	out.setHost(url.host());
	QUrlQuery query;
	if (parts.size() >= 4 && parts[2] == QLatin1String("e")) {
		// Published to the web: …/d/e/ID/pub?output=csv.
		out.setPath(QStringLiteral("/spreadsheets/d/e/%1/pub").arg(parts[3]));
		query.addQueryItem(QStringLiteral("output"), QStringLiteral("csv"));
	} else if (parts.size() >= 3) {
		out.setPath(QStringLiteral("/spreadsheets/d/%1/export").arg(parts[2]));
		query.addQueryItem(QStringLiteral("format"), QStringLiteral("csv"));
	} else {
		if (error)
			*error = QStringLiteral("not a Google Sheets address");
		return {};
	}
	if (!gid.isEmpty())
		query.addQueryItem(QStringLiteral("gid"), gid);
	out.setQuery(query);
	return out.toString();
}

bool looksLikeHtml(const QByteArray &data)
{
	const QByteArray start = data.left(512).trimmed().toLower();
	return start.startsWith("<!doctype html") || start.startsWith("<html");
}

} // namespace quickoverlay::sources
