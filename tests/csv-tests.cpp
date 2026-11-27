// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 YearNorth
#include "model/csv.hpp"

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
	{
		const auto r = csv::parse("name,role\nAnna,Cardiologa\nMarco,Chirurgo\n");
		check(r.ok && r.separator == QLatin1Char(',') && r.columns == QStringList({"name", "role"}) &&
			      r.rows.size() == 2,
		      "parse: comma, header and two rows");
	}
	{
		// Excel in Italian: semicolons, a BOM, CRLF, decimals with commas.
		const auto r = csv::parse("\xEF\xBB\xBFnome;ruolo;voto\r\nAnna;Cardiologa;7,5\r\n");
		check(r.ok && r.separator == QLatin1Char(';') && r.columns.first() == QStringLiteral("nome") &&
			      r.rows.first().last() == QStringLiteral("7,5"),
		      "parse: semicolon, BOM, CRLF and decimal commas");
	}
	{
		const auto r = csv::parse("name,bio\n\"Rossi, Anna\",\"Dice \"\"ciao\"\"\nsu due righe\"\n");
		check(r.ok && r.rows.size() == 1 && r.rows[0][0] == QStringLiteral("Rossi, Anna") &&
			      r.rows[0][1] == QStringLiteral("Dice \"ciao\"\nsu due righe"),
		      "parse: quotes, doubled quotes and a line break inside a field");
	}
	{
		const auto r = csv::parse("Nome Cognome;Società\nRenée Ünal;Café ★\n");
		check(r.ok && r.rows[0][0] == QStringLiteral("Renée Ünal") && r.rows[0][1] == QStringLiteral("Café ★"),
		      "parse: UTF-8 accents and symbols");
	}
	{
		const auto r = csv::parse("a,b,c\n1\n\n1,2,3,4\n");
		check(r.ok && r.rows.size() == 2 && r.rows[0] == QStringList({"1", "", ""}) && r.rows[1].size() == 3,
		      "parse: short rows padded, extra fields dropped, blank lines skipped");
	}
	{
		const auto r = csv::parse("name,,name\nx,y,z");
		check(r.ok && r.columns == QStringList({"name", "col2", "name 2"}) && r.rows.size() == 1,
		      "parse: unnamed and repeated columns get their own names; no final newline");
	}
	{
		check(!csv::parse("").ok && !csv::parse("  \n ").ok, "parse: empty file refused");
		check(!csv::parse("a,b\n\"open,1\n").ok, "parse: unclosed quote refused");
		check(csv::parse("a\tb\n1\t2\n").separator == QLatin1Char('\t'), "parse: tab separated");
	}
	{
		// Reading the file again keeps the ids, so rundown items still point to the same rows.
		const auto first = csv::toList(csv::parse("name\nAnna\nMarco\nAnna\n"), DataList());
		const auto again = csv::toList(csv::parse("name\nMarco\nLuca\nAnna\nAnna\n"), first);
		check(first.rows.size() == 3 && again.id == first.id, "toList: same list");
		check(again.rows[0].id == first.rows[1].id, "toList: a moved row keeps its id");
		check(again.rows[2].id == first.rows[0].id && again.rows[3].id == first.rows[2].id,
		      "toList: equal values keep their ids in order");
		check(again.rows[1].id != first.rows[0].id && again.rows[1].id != first.rows[1].id &&
			      again.rows[1].id != first.rows[2].id,
		      "toList: a new row gets a new id");
	}
	{
		DataList l;
		l.columns = {"name", "bio"};
		l.rows = {{"1", {"Rossi, Anna", "Dice \"ciao\"\nfine"}}, {"2", {"Marco"}}};
		const auto r = csv::parse(csv::write(l));
		check(r.ok && r.rows.size() == 2 && r.rows[0] == l.rows[0].values &&
			      r.rows[1] == QStringList({"Marco", ""}),
		      "write: read back unchanged");
		check(csv::parse(csv::write(l, QLatin1Char(';'))).separator == QLatin1Char(';'), "write: semicolon");
	}

	{
		// A sheet of names only, as Google gives it: no header.
		const QByteArray names = "Anna Corti\nGiuseppe Guidi";
		const auto withHeader = csv::parse(names);
		check(!csv::looksLikeHeader(withHeader.columns, {"name", "role"}),
		      "looksLikeHeader: names are not a header");
		const auto r = csv::parse(names, false);
		check(r.ok && r.columns == QStringList({"col1"}) && r.rows.size() == 2 &&
			      r.rows[1][0] == QStringLiteral("Giuseppe Guidi"),
		      "parse without header: every row is data");
		check(csv::looksLikeHeader({"Nome", "Ruolo"}, {}) && csv::looksLikeHeader({" TITLE "}, {}) &&
			      csv::looksLikeHeader({"Relatore principale", "Sala"}, {"sala"}),
		      "looksLikeHeader: usual names, any case, and the templates' fields");
		const auto wide = csv::parse("a\nb,c,d\n", false);
		check(wide.columns.size() == 3 && wide.rows.size() == 2 && wide.rows[0] == QStringList({"a", "", ""}),
		      "parse without header: as many columns as the widest row");
	}

	std::printf("%s: %d failure(s)\n", failures ? "FAILED" : "OK", failures);
	return failures ? 1 : 0;
}
