// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 YearNorth
#include "model/csv.hpp"

#include <QHash>

namespace quickoverlay::csv {

namespace {
QChar guessSeparator(const QString &text)
{
	int counts[3] = {0, 0, 0};
	const QChar candidates[3] = {QLatin1Char(','), QLatin1Char(';'), QLatin1Char('\t')};
	bool quoted = false;
	for (const QChar c : text) {
		if (c == QLatin1Char('"'))
			quoted = !quoted;
		else if (!quoted && (c == QLatin1Char('\n') || c == QLatin1Char('\r')))
			break;
		else if (!quoted)
			for (int i = 0; i < 3; ++i)
				if (c == candidates[i])
					++counts[i];
	}
	int best = 0;
	for (int i = 1; i < 3; ++i)
		if (counts[i] > counts[best])
			best = i;
	return candidates[best];
}
} // namespace

ReadResult parse(const QByteArray &data, bool header)
{
	ReadResult result;
	QString text = QString::fromUtf8(data);
	if (text.startsWith(QChar(0xFEFF)))
		text.remove(0, 1);
	if (text.trimmed().isEmpty()) {
		result.error = QStringLiteral("empty file");
		return result;
	}
	result.separator = guessSeparator(text);

	QVector<QStringList> records;
	QStringList record;
	QString field;
	bool quoted = false;
	bool fieldStarted = false;
	auto endField = [&] {
		record.append(field);
		field.clear();
		fieldStarted = false;
	};
	auto endRecord = [&] {
		endField();
		// A blank line is not a row.
		if (!(record.size() == 1 && record.first().isEmpty()))
			records.append(record);
		record.clear();
	};
	for (int i = 0; i < text.size(); ++i) {
		const QChar c = text[i];
		if (quoted) {
			if (c == QLatin1Char('"')) {
				if (i + 1 < text.size() && text[i + 1] == QLatin1Char('"')) {
					field += c;
					++i;
				} else {
					quoted = false;
				}
			} else {
				field += c;
			}
			continue;
		}
		if (c == QLatin1Char('"') && !fieldStarted) {
			quoted = true;
			fieldStarted = true;
		} else if (c == result.separator) {
			endField();
		} else if (c == QLatin1Char('\r')) {
			if (i + 1 < text.size() && text[i + 1] == QLatin1Char('\n'))
				++i;
			endRecord();
		} else if (c == QLatin1Char('\n')) {
			endRecord();
		} else {
			field += c;
			fieldStarted = true;
		}
	}
	if (quoted) {
		result.error = QStringLiteral("unclosed quote");
		return result;
	}
	if (fieldStarted || !field.isEmpty() || !record.isEmpty())
		endRecord();
	const QChar separator = result.separator;
	result = fromRecords(records, header);
	result.separator = separator;
	return result;
}

ReadResult fromRecords(const QVector<QStringList> &records, bool header)
{
	ReadResult result;
	// Rows left empty at the end, as spreadsheets save them, are not rows.
	QVector<QStringList> kept = records;
	if (!header) {
		// No names in the file: every row is data, the columns are col1, col2…
		qsizetype width = 0;
		for (const auto &r : kept)
			width = qMax(width, r.size());
		kept.prepend(QStringList(QList<QString>(width)));
	}
	auto blank = [](const QStringList &r) {
		for (const auto &v : r)
			if (!v.trimmed().isEmpty())
				return false;
		return true;
	};
	while (!kept.isEmpty() && blank(kept.last()))
		kept.removeLast();
	if (kept.isEmpty()) {
		result.error = QStringLiteral("no header");
		return result;
	}

	for (const auto &name : kept.first())
		result.columns.append(name.trimmed());
	// Columns without a name at the end of the header, and without values, are not columns.
	while (!result.columns.isEmpty() && result.columns.last().isEmpty()) {
		const int c = int(result.columns.size()) - 1;
		bool used = false;
		for (int r = 1; r < kept.size() && !used; ++r)
			used = c < kept[r].size() && !kept[r][c].trimmed().isEmpty();
		if (used)
			break;
		result.columns.removeLast();
	}
	// Unnamed or repeated columns get a name of their own, so every field can be addressed.
	for (int i = 0; i < result.columns.size(); ++i) {
		QString name = result.columns[i].isEmpty() ? QStringLiteral("col%1").arg(i + 1) : result.columns[i];
		const QString base = name;
		for (int n = 2; result.columns.mid(0, i).contains(name); ++n)
			name = QStringLiteral("%1 %2").arg(base).arg(n);
		result.columns[i] = name;
	}
	for (int r = 1; r < kept.size(); ++r) {
		QStringList row = kept[r];
		while (row.size() < result.columns.size())
			row.append(QString());
		row = row.mid(0, result.columns.size()); // Extra fields have no column to go to.
		result.rows.append(row);
	}
	result.ok = true;
	return result;
}

bool looksLikeHeader(const QStringList &columns, const QStringList &fields)
{
	// The names lists usually have, in Italian and English, and the templates' own fields.
	static const QStringList known = {
		QStringLiteral("nome"),      QStringLiteral("cognome"),     QStringLiteral("name"),
		QStringLiteral("surname"),   QStringLiteral("ruolo"),       QStringLiteral("role"),
		QStringLiteral("titolo"),    QStringLiteral("title"),       QStringLiteral("qualifica"),
		QStringLiteral("azienda"),   QStringLiteral("company"),     QStringLiteral("ente"),
		QStringLiteral("ora"),       QStringLiteral("orario"),      QStringLiteral("time"),
		QStringLiteral("sessione"),  QStringLiteral("session"),     QStringLiteral("domanda"),
		QStringLiteral("question"),  QStringLiteral("autore"),      QStringLiteral("author"),
		QStringLiteral("messaggio"), QStringLiteral("message"),     QStringLiteral("relatore"),
		QStringLiteral("speaker"),   QStringLiteral("sottotitolo"), QStringLiteral("subtitle"),
		QStringLiteral("email"),
	};
	for (const auto &c : columns) {
		const QString name = c.trimmed().toLower();
		if (known.contains(name) || fields.contains(c.trimmed(), Qt::CaseInsensitive))
			return true;
	}
	return false;
}

DataList toList(const ReadResult &read, const DataList &previous)
{
	DataList list = previous;
	list.columns = read.columns;
	list.rows.clear();
	if (list.id.isEmpty())
		list.id = newId();

	// The previous ids, by the value of the first column, in order.
	QHash<QString, QStringList> available;
	for (const auto &r : previous.rows)
		available[r.values.value(0)].append(r.id);
	for (const auto &values : read.rows) {
		auto &ids = available[values.value(0)];
		list.rows.append({ids.isEmpty() ? newId() : ids.takeFirst(), values});
	}
	return list;
}

QByteArray write(const DataList &list, QChar separator)
{
	auto quote = [separator](const QString &value) {
		if (!value.contains(separator) && !value.contains(QLatin1Char('"')) &&
		    !value.contains(QLatin1Char('\n')) && !value.contains(QLatin1Char('\r')))
			return value;
		QString q = value;
		q.replace(QLatin1String("\""), QLatin1String("\"\""));
		return QStringLiteral("\"%1\"").arg(q);
	};
	auto line = [&](const QStringList &values) {
		QStringList out;
		for (const auto &v : values)
			out.append(quote(v));
		return out.join(separator) + QStringLiteral("\r\n");
	};
	QString text = line(list.columns);
	for (const auto &r : list.rows) {
		QStringList values = r.values;
		while (values.size() < list.columns.size())
			values.append(QString());
		text += line(values.mid(0, list.columns.size()));
	}
	return text.toUtf8();
}

} // namespace quickoverlay::csv
