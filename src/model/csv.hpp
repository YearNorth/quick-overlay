// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 YearNorth
// Lists from CSV files, as spreadsheets export them: comma or semicolon (Excel in Italian and most
// of Europe writes ";"), quoted fields with "" for a quote and line breaks inside, UTF-8 with or
// without BOM. The first row is the header. QtCore only, tested on its own.
#pragma once

#include "model/project.hpp"

#include <QByteArray>
#include <QString>

namespace quickoverlay::csv {

struct ReadResult {
	bool ok = false;
	QString error; // Why not, for the log and the panel (not translated: the panel words it).
	QChar separator;
	QStringList columns;
	QVector<QStringList> rows;
};

// The separator is the one of ',' ';' '\t' that appears most in the header, outside quotes.
ReadResult parse(const QByteArray &data);

// A table from any reader (CSV, Excel): the first record is the header. Empty rows and unnamed,
// empty columns at the end are dropped; unnamed or repeated columns get names of their own.
ReadResult fromRecords(const QVector<QStringList> &records);

// Keeps the ids of rows already in `list`: a row keeps its id when the value in its first column
// is unchanged (and, among equal values, by order), so rundown items still point to the same row
// after the file is read again. New rows get new ids.
DataList toList(const ReadResult &read, const DataList &previous);

QByteArray write(const DataList &list, QChar separator = QLatin1Char(','));

} // namespace quickoverlay::csv
