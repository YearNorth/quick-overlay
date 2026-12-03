// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 YearNorth
// The locale files built into the plugin: read as OBS reads them, every key in both languages,
// and the choice of the language for OBS's locale.
#include "model/locale-text.hpp"

#include <QFile>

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

localetext::Texts read(const char *language)
{
	QFile file(QStringLiteral(QUICKOVERLAY_SOURCE_DIR "/data/locale/%1.ini").arg(QString::fromLatin1(language)));
	return file.open(QIODevice::ReadOnly) ? localetext::parse(file.readAll()) : localetext::Texts();
}
} // namespace

int main()
{
	const auto parsed = localetext::parse("; comment\n# also\nA=\"One\"\r\nB = \"Two \\\"quoted\\\"\\nline\"\nnot a pair\nC=bare\n");
	check(parsed.size() == 3 && parsed.value("A") == "One" && parsed.value("B") == "Two \"quoted\"\nline" &&
		      parsed.value("C") == "bare",
	      "parse: pairs, quotes, CRLF, comments and OBS's escapes");

	const auto en = read("en-US");
	const auto it = read("it-IT");
	check(en.size() > 100 && it.size() > 100, "files: both languages read");
	check(en.value("QuickOverlay.DockTitle") == "QuickOverlay" && en.value("Dock.Take") == "TAKE",
	      "files: the dock's title and TAKE");
	QByteArrayList missingIt, missingEn;
	for (auto i = en.cbegin(); i != en.cend(); ++i)
		if (!it.contains(i.key()))
			missingIt.append(i.key());
	for (auto i = it.cbegin(); i != it.cend(); ++i)
		if (!en.contains(i.key()))
			missingEn.append(i.key());
	for (const auto &k : missingIt)
		std::printf("  missing in it-IT: %s\n", k.constData());
	for (const auto &k : missingEn)
		std::printf("  missing in en-US: %s\n", k.constData());
	check(missingIt.isEmpty() && missingEn.isEmpty(), "files: every key in both languages");

	const QStringList available{QStringLiteral("en-US"), QStringLiteral("it-IT")};
	check(localetext::choose(QStringLiteral("it-IT"), available, QStringLiteral("en-US")) == "it-IT" &&
		      localetext::choose(QStringLiteral("it-CH"), available, QStringLiteral("en-US")) == "it-IT" &&
		      localetext::choose(QStringLiteral("de-DE"), available, QStringLiteral("en-US")) == "en-US",
	      "choose: the language, the same language of another country, else English");

	std::printf("%s: %d failure(s)\n", failures ? "FAILED" : "OK", failures);
	return failures ? 1 : 0;
}
