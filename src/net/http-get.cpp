// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 YearNorth
#include "net/http-get.hpp"

#ifdef _WIN32
#include <windows.h>
#include <winhttp.h>
#else
#include <curl/curl.h>
#endif

namespace quickoverlay::net {

namespace {
constexpr qint64 maxBytes = 20 * 1024 * 1024;
constexpr int timeoutMs = 20000;
} // namespace

#ifndef _WIN32

namespace {
size_t collect(char *data, size_t size, size_t count, void *user)
{
	auto *body = static_cast<QByteArray *>(user);
	const size_t bytes = size * count;
	if (body->size() + qint64(bytes) > maxBytes)
		return 0; // Too big: curl stops with a write error.
	body->append(data, qsizetype(bytes));
	return bytes;
}
} // namespace

bool get(const QString &url, QByteArray *body, QString *error)
{
	body->clear();
	CURL *curl = curl_easy_init();
	if (!curl) {
		*error = QStringLiteral("network unavailable");
		return false;
	}
	const QByteArray address = url.toUtf8();
	curl_easy_setopt(curl, CURLOPT_URL, address.constData());
	curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 1L);
	curl_easy_setopt(curl, CURLOPT_MAXREDIRS, 10L);
	curl_easy_setopt(curl, CURLOPT_TIMEOUT_MS, long(timeoutMs));
	curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT_MS, 10000L);
	curl_easy_setopt(curl, CURLOPT_NOSIGNAL, 1L);
	curl_easy_setopt(curl, CURLOPT_USERAGENT, "QuickOverlay (OBS plugin)");
	curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, collect);
	curl_easy_setopt(curl, CURLOPT_WRITEDATA, body);
	const CURLcode result = curl_easy_perform(curl);
	long status = 0;
	curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &status);
	curl_easy_cleanup(curl);
	if (result != CURLE_OK) {
		*error = QString::fromUtf8(curl_easy_strerror(result));
		return false;
	}
	if (status >= 400) {
		*error = QStringLiteral("HTTP %1").arg(status);
		return false;
	}
	return true;
}

#else

namespace {
struct Handle {
	HINTERNET h = nullptr;
	~Handle()
	{
		if (h)
			WinHttpCloseHandle(h);
	}
};

QString lastError()
{
	return QStringLiteral("Windows error %1").arg(GetLastError());
}
} // namespace

bool get(const QString &url, QByteArray *body, QString *error)
{
	body->clear();
	const std::wstring wide = url.toStdWString();
	URL_COMPONENTS parts{};
	parts.dwStructSize = sizeof(parts);
	parts.dwHostNameLength = DWORD(-1);
	parts.dwUrlPathLength = DWORD(-1);
	parts.dwExtraInfoLength = DWORD(-1);
	if (!WinHttpCrackUrl(wide.c_str(), 0, 0, &parts)) {
		*error = QStringLiteral("not a web address");
		return false;
	}
	const std::wstring host(parts.lpszHostName, parts.dwHostNameLength);
	std::wstring path(parts.lpszUrlPath, parts.dwUrlPathLength);
	if (parts.lpszExtraInfo)
		path.append(parts.lpszExtraInfo, parts.dwExtraInfoLength);

	Handle session{WinHttpOpen(L"QuickOverlay (OBS plugin)", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,
				   WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0)};
	if (!session.h) {
		*error = lastError();
		return false;
	}
	WinHttpSetTimeouts(session.h, timeoutMs, 10000, timeoutMs, timeoutMs);
	Handle connection{WinHttpConnect(session.h, host.c_str(), parts.nPort, 0)};
	const DWORD flags = parts.nScheme == INTERNET_SCHEME_HTTPS ? WINHTTP_FLAG_SECURE : 0;
	Handle request{connection.h ? WinHttpOpenRequest(connection.h, L"GET", path.c_str(), nullptr,
							 WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, flags)
				    : nullptr};
	// Redirects are followed by WinHTTP, from https to another https host too.
	if (!request.h ||
	    !WinHttpSendRequest(request.h, WINHTTP_NO_ADDITIONAL_HEADERS, 0, WINHTTP_NO_REQUEST_DATA, 0, 0, 0) ||
	    !WinHttpReceiveResponse(request.h, nullptr)) {
		*error = lastError();
		return false;
	}
	DWORD status = 0;
	DWORD size = sizeof(status);
	WinHttpQueryHeaders(request.h, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
			    WINHTTP_HEADER_NAME_BY_INDEX, &status, &size, WINHTTP_NO_HEADER_INDEX);
	for (;;) {
		DWORD available = 0;
		if (!WinHttpQueryDataAvailable(request.h, &available)) {
			*error = lastError();
			return false;
		}
		if (available == 0)
			break;
		if (body->size() + qint64(available) > maxBytes) {
			*error = QStringLiteral("file too big");
			return false;
		}
		const qsizetype at = body->size();
		body->resize(at + qsizetype(available));
		DWORD read = 0;
		if (!WinHttpReadData(request.h, body->data() + at, available, &read)) {
			*error = lastError();
			return false;
		}
		body->resize(at + qsizetype(read));
	}
	if (status >= 400) {
		*error = QStringLiteral("HTTP %1").arg(status);
		return false;
	}
	return true;
}

#endif

} // namespace quickoverlay::net
