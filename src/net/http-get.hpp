// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 YearNorth
// Downloads one address over HTTP(S) with the system's own library: libcurl on macOS, WinHTTP on
// Windows. Not Qt Network: OBS ships it without its TLS plugins, so it cannot open https.
// Blocking: call it from a worker thread. Follows redirects (Google sends the CSV from another
// host), gives up after 20 seconds and over 20 MB.
#pragma once

#include <QByteArray>
#include <QString>

namespace quickoverlay::net {

bool get(const QString &url, QByteArray *body, QString *error);

} // namespace quickoverlay::net
