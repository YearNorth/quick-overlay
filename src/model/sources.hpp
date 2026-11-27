// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 YearNorth
// Where a list comes from, besides CSV: an Excel workbook (.xlsx) or a link (a Google Sheets sheet,
// or any CSV on the web). QtCore only, no network: the plugin downloads, these read. Tested on their
// own (tests/sources-tests.cpp).
#pragma once

#include "model/csv.hpp"

#include <QByteArray>
#include <QString>
#include <QStringList>

namespace quickoverlay::sources {

// ---- Excel -------------------------------------------------------------------------------------
// An .xlsx is a zip of XML parts: the workbook names the sheets, each sheet has rows of cells,
// and the texts are in a shared table. Values are read as Excel stores them: texts, numbers (an
// integer without ".0"), TRUE / FALSE; formulas give their last computed value; dates come as Excel
// serial numbers, as the file has no date in it, only a style.

QStringList xlsxSheets(const QByteArray &workbook, QString *error = nullptr);
// The sheet by name, the first one when empty. The first row is the header, as in a CSV.
csv::ReadResult readXlsx(const QByteArray &workbook, const QString &sheet = QString(), bool header = true);
bool isXlsx(const QString &path);

// ---- Links -------------------------------------------------------------------------------------

bool isLink(const QString &source);
// The address that gives the sheet as CSV, without signing in:
// - a Google Sheets link (…/spreadsheets/d/ID/edit#gid=N) → …/export?format=csv&gid=N; it works
//   when the sheet is shared with "anyone with the link";
// - a "Publish to the web" link (…/spreadsheets/d/e/ID/pubhtml) → …/pub?output=csv;
// - any other http(s) address is taken as a CSV as it is.
// Empty with `error` set when it is not an http(s) address.
QString csvUrl(const QString &link, QString *error = nullptr);
// What Google sends for a sheet that is not shared: its sign-in page, not a CSV.
bool looksLikeHtml(const QByteArray &data);

} // namespace quickoverlay::sources
