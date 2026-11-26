// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 YearNorth
#include "model/sources.hpp"

#include <QBuffer>

#include <private/qzipwriter_p.h>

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

// A workbook as Excel writes one, with the parts the reader uses: two sheets (the second through an
// absolute path), shared texts with a rich run and a phonetic guide, an inline text, a number, a
// decimal, a boolean, a formula with its value, an empty cell and a gap between rows.
QByteArray workbook()
{
	QBuffer buffer;
	buffer.open(QIODevice::WriteOnly);
	QZipWriter zip(&buffer);
	zip.addFile(QStringLiteral("xl/workbook.xml"),
		    R"(<?xml version="1.0" encoding="UTF-8"?>
<workbook xmlns="http://schemas.openxmlformats.org/spreadsheetml/2006/main" xmlns:r="http://schemas.openxmlformats.org/officeDocument/2006/relationships">
<sheets><sheet name="Relatori" sheetId="1" r:id="rId1"/><sheet name="Programma" sheetId="2" r:id="rId2"/></sheets></workbook>)");
	zip.addFile(QStringLiteral("xl/_rels/workbook.xml.rels"),
		    R"(<?xml version="1.0" encoding="UTF-8"?>
<Relationships xmlns="http://schemas.openxmlformats.org/package/2006/relationships">
<Relationship Id="rId1" Type="http://schemas.openxmlformats.org/officeDocument/2006/relationships/worksheet" Target="worksheets/sheet1.xml"/>
<Relationship Id="rId2" Type="http://schemas.openxmlformats.org/officeDocument/2006/relationships/worksheet" Target="/xl/worksheets/sheet2.xml"/>
</Relationships>)");
	zip.addFile(QStringLiteral("xl/sharedStrings.xml"),
		    R"(<?xml version="1.0" encoding="UTF-8"?>
<sst xmlns="http://schemas.openxmlformats.org/spreadsheetml/2006/main">
<si><t>Nome</t></si><si><t>Ruolo</t></si><si><t>Anna Rossi</t></si>
<si><r><t>Cardiologa, </t></r><r><rPr><b/></rPr><t>San Luca</t></r><rPh><t>x</t></rPh></si>
<si><t xml:space="preserve">Renée Ünal ★</t></si><si><t>Ora</t></si><si><t>Titolo</t></si>
</sst>)");
	zip.addFile(QStringLiteral("xl/worksheets/sheet1.xml"),
		    R"(<?xml version="1.0" encoding="UTF-8"?>
<worksheet xmlns="http://schemas.openxmlformats.org/spreadsheetml/2006/main"><sheetData>
<row r="1"><c r="A1" t="s"><v>0</v></c><c r="B1" t="s"><v>1</v></c><c r="C1" t="inlineStr"><is><t>Voto</t></is></c><c r="D1" t="inlineStr"><is><t>Presente</t></is></c></row>
<row r="2"><c r="A2" t="s"><v>2</v></c><c r="B2" t="s"><v>3</v></c><c r="C2"><v>8</v></c><c r="D2" t="b"><v>1</v></c></row>
<row r="4"><c r="A4" t="s"><v>4</v></c><c r="C4"><f>C2-0.5</f><v>7.5</v></c><c r="D4" t="b"><v>0</v></c></row>
<row r="6"><c r="A6"/></row>
</sheetData></worksheet>)");
	zip.addFile(QStringLiteral("xl/worksheets/sheet2.xml"),
		    R"(<?xml version="1.0" encoding="UTF-8"?>
<worksheet xmlns="http://schemas.openxmlformats.org/spreadsheetml/2006/main"><sheetData>
<row r="1"><c r="A1" t="s"><v>5</v></c><c r="B1" t="s"><v>6</v></c></row>
<row r="2"><c r="A2" t="str"><f>TEXT(NOW())</f><v>09:30</v></c><c r="B2" t="inlineStr"><is><t>Apertura</t></is></c></row>
</sheetData></worksheet>)");
	zip.close();
	return buffer.data();
}
} // namespace

int main()
{
	const QByteArray book = workbook();
	{
		QString error;
		check(sources::xlsxSheets(book, &error) == QStringList({"Relatori", "Programma"}) && error.isEmpty(),
		      "xlsx: sheet names in order");
		const auto r = sources::readXlsx(book);
		check(r.ok && r.columns == QStringList({"Nome", "Ruolo", "Voto", "Presente"}),
		      "xlsx: first sheet, header");
		check(r.rows.size() == 3, "xlsx: rows, the gap kept as an empty row, empty rows at the end dropped");
		check(r.rows[0] == QStringList({"Anna Rossi", "Cardiologa, San Luca", "8", "TRUE"}),
		      "xlsx: shared texts with rich runs (no phonetic guide), integers, booleans");
		check(r.rows[1].isEmpty() || r.rows[1] == QStringList({"", "", "", ""}),
		      "xlsx: a missing row is empty");
		check(r.rows[2] == QStringList({"Renée Ünal ★", "", "7.5", "FALSE"}),
		      "xlsx: accents, an empty cell, a formula's value");
	}
	{
		const auto r = sources::readXlsx(book, QStringLiteral("Programma"));
		check(r.ok && r.columns == QStringList({"Ora", "Titolo"}) && r.rows.size() == 1 &&
			      r.rows[0] == QStringList({"09:30", "Apertura"}),
		      "xlsx: a sheet by name, through an absolute part path; text formulas");
		check(!sources::readXlsx(book, QStringLiteral("Altro")).ok, "xlsx: an unknown sheet is refused");
		QString error;
		check(sources::xlsxSheets("not a zip", &error).isEmpty() && !error.isEmpty() &&
			      !sources::readXlsx("not a zip").ok,
		      "xlsx: not a workbook");
		check(sources::isXlsx("/a/b/Relatori.XLSX") && !sources::isXlsx("/a/b/relatori.csv"), "isXlsx");
	}
	{
		auto url = [](const char *link) {
			return sources::csvUrl(QString::fromUtf8(link));
		};
		check(url("https://docs.google.com/spreadsheets/d/ABC_123-x/edit#gid=456") ==
			      QStringLiteral(
				      "https://docs.google.com/spreadsheets/d/ABC_123-x/export?format=csv&gid=456"),
		      "csvUrl: a sheet link with its tab");
		check(url("https://docs.google.com/spreadsheets/d/ABC/edit?usp=sharing") ==
			      QStringLiteral("https://docs.google.com/spreadsheets/d/ABC/export?format=csv"),
		      "csvUrl: a shared link, first tab");
		check(url("https://docs.google.com/spreadsheets/d/e/2PACX-1v/pubhtml?gid=7&single=true") ==
			      QStringLiteral("https://docs.google.com/spreadsheets/d/e/2PACX-1v/pub?output=csv&gid=7"),
		      "csvUrl: published to the web");
		check(url("https://docs.google.com/spreadsheets/d/e/2PACX-1v/pub?output=csv") ==
			      QStringLiteral("https://docs.google.com/spreadsheets/d/e/2PACX-1v/pub?output=csv"),
		      "csvUrl: already a CSV link");
		check(url("https://example.com/data/relatori.csv") ==
			      QStringLiteral("https://example.com/data/relatori.csv"),
		      "csvUrl: any other CSV address as it is");
		QString error;
		check(sources::csvUrl("ftp://example.com/a.csv", &error).isEmpty() && !error.isEmpty() &&
			      sources::csvUrl("relatori.csv").isEmpty(),
		      "csvUrl: not a web address");
		check(sources::isLink("HTTPS://x.y") && !sources::isLink("/Users/a.csv"), "isLink");
		check(sources::looksLikeHtml("  <!DOCTYPE html><html>") && sources::looksLikeHtml("<HTML>") &&
			      !sources::looksLikeHtml("Nome,Ruolo\n"),
		      "looksLikeHtml: a sign-in page is not a CSV");
	}

	std::printf("%s: %d failure(s)\n", failures ? "FAILED" : "OK", failures);
	return failures ? 1 : 0;
}
