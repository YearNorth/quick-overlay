// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 YearNorth
// The words the user reads, from the locale files built into the plugin (data/locale/*.ini), as
// EasyMatrix: OBS's own lookup reads them from the plugin's data folder, and shows the keys
// ("Dock.Take") when OBS loads the DLL from a place without that folder beside it (only the DLL
// copied into obs-plugins/64bit, a portable OBS). QtCore only, tested on its own.
#pragma once

#include <QByteArray>
#include <QHash>
#include <QString>
#include <QStringList>

namespace quickoverlay::localetext {

using Texts = QHash<QByteArray, QByteArray>;

// The pairs of an OBS locale file: Key="value", comments after ; or #, OBS's escapes \n \t \" \\.
Texts parse(const QByteArray &file);

// The language to use among the available ones for OBS's locale: the same one, else the same
// language of another country (pt-BR for pt-PT), else the fallback.
QString choose(const QString &wanted, const QStringList &available, const QString &fallback);

} // namespace quickoverlay::localetext
