// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 YearNorth
// OBS's locale functions for this module, in place of OBS_MODULE_USE_DEFAULT_LOCALE: the same
// four functions, with the words read from the locale files built into the plugin (resource
// :/quick-overlay/locale) instead of the plugin's data folder. They always match the plugin's
// version, and the panel reads right whatever folder OBS loads the DLL from. English is the base;
// a key missing in the chosen language falls back to English, then to the key itself.
#include "model/locale-text.hpp"

#include <obs-module.h>

#include <QDir>
#include <QFile>
#include <QString>

namespace {

const QString kFallback = QStringLiteral("en-US");
const QString kFolder = QStringLiteral(":/quick-overlay/locale");

quickoverlay::localetext::Texts base;   // English
quickoverlay::localetext::Texts chosen; // OBS's language, when it is another one

quickoverlay::localetext::Texts load(const QString &language)
{
	QFile file(kFolder + QLatin1Char('/') + language + QStringLiteral(".ini"));
	if (!file.open(QIODevice::ReadOnly))
		return {};
	return quickoverlay::localetext::parse(file.readAll());
}

} // namespace

// The returned pointers stay valid until the next obs_module_set_locale or obs_module_free_locale:
// the texts are not changed in between.
bool obs_module_get_string(const char *val, const char **out)
{
	const QByteArray key(val);
	if (auto found = chosen.constFind(key); found != chosen.constEnd()) {
		*out = found->constData();
		return true;
	}
	if (auto found = base.constFind(key); found != base.constEnd()) {
		*out = found->constData();
		return true;
	}
	return false;
}

const char *obs_module_text(const char *val)
{
	const char *out = val;
	obs_module_get_string(val, &out);
	return out;
}

void obs_module_set_locale(const char *locale)
{
	QStringList available;
	for (const auto &entry : QDir(kFolder).entryList({QStringLiteral("*.ini")}))
		available.append(entry.chopped(4));
	const QString language = quickoverlay::localetext::choose(QString::fromUtf8(locale), available, kFallback);
	base = load(kFallback);
	chosen = language == kFallback ? quickoverlay::localetext::Texts() : load(language);
	if (base.isEmpty())
		blog(LOG_WARNING, "[quick-overlay] the built-in locale files are missing: the panel shows keys");
}

void obs_module_free_locale(void)
{
	base.clear();
	chosen.clear();
}
