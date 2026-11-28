// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 YearNorth
#include "model/integration.hpp"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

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
	Project p = Project::defaults();
	const QString tpl = p.templates.first().id;
	const QString channel = p.channels.first().id;
	p.rundown.append({QStringLiteral("item-1"), {}, tpl, channel, {}, {}, {{"name", "Luca Verdi"}}, {}});
	p.rundown.append({QStringLiteral("item-2"), QStringLiteral("Sponsor"), tpl, channel, {}, {}, {}, {}});

	{
		const auto root = QJsonDocument::fromJson(integration::stateJson(p, "item-2", "item-1")).object();
		check(root.value("api").toInt() == integration::apiVersion && integration::apiVersion == 1,
		      "state: carries the interface version");
		check(root.value("ready").toString() == "item-2" && root.value("onAir").toString() == "item-1",
		      "state: what is ready and what is on air, by id");
		const auto items = root.value("items").toArray();
		check(items.size() == 2 && items[0].toObject().value("id").toString() == "item-1" &&
			      items[1].toObject().value("id").toString() == "item-2",
		      "state: every rundown item, in rundown order, by its stable id");
		check(items[0].toObject().value("title").toString() == "Luca Verdi" &&
			      items[1].toObject().value("title").toString() == "Sponsor",
		      "state: each item's title as the panel shows it");
		check(items[0].toObject().value("template").toString() == p.templates.first().name,
		      "state: each item's template name");
	}
	{
		const auto root = QJsonDocument::fromJson(integration::stateJson(Project::defaults(), {}, {})).object();
		check(root.value("items").toArray().isEmpty() && root.value("ready").toString().isEmpty() &&
			      root.value("onAir").toString().isEmpty(),
		      "state: an empty rundown, nothing ready, nothing on air");
	}
	return failures ? 1 : 0;
}
