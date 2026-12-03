// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 YearNorth
#include "model/locale-text.hpp"

#include <QList>

namespace quickoverlay::localetext {

namespace {
QByteArray unescape(const QByteArray &value)
{
	QByteArray result;
	result.reserve(value.size());
	for (qsizetype i = 0; i < value.size(); ++i) {
		const char c = value[i];
		if (c != '\\' || i + 1 == value.size()) {
			result += c;
			continue;
		}
		const char next = value[++i];
		result += next == 'n' ? '\n' : next == 't' ? '\t' : next;
	}
	return result;
}
} // namespace

Texts parse(const QByteArray &file)
{
	Texts texts;
	const QList<QByteArray> lines = file.split('\n');
	for (QByteArray line : lines) {
		line = line.trimmed();
		if (line.isEmpty() || line.startsWith(';') || line.startsWith('#'))
			continue;
		const qsizetype equals = line.indexOf('=');
		if (equals <= 0)
			continue;
		const QByteArray key = line.left(equals).trimmed();
		QByteArray value = line.mid(equals + 1).trimmed();
		if (value.size() >= 2 && value.startsWith('"') && value.endsWith('"'))
			value = value.mid(1, value.size() - 2);
		if (!key.isEmpty())
			texts.insert(key, unescape(value));
	}
	return texts;
}

QString choose(const QString &wanted, const QStringList &available, const QString &fallback)
{
	for (const auto &name : available)
		if (name.compare(wanted, Qt::CaseInsensitive) == 0)
			return name;
	const QString prefix = wanted.section(QLatin1Char('-'), 0, 0) + QLatin1Char('-');
	for (const auto &name : available)
		if (name.startsWith(prefix, Qt::CaseInsensitive))
			return name;
	return fallback;
}

} // namespace quickoverlay::localetext
