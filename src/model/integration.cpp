// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 YearNorth
#include "model/integration.hpp"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

namespace quickoverlay::integration {

QByteArray stateJson(const Project &project, const QString &readyId, const QString &onAirId)
{
	QJsonArray items;
	for (const auto &item : project.rundown) {
		const auto *tpl = project.findTemplate(item.templateId);
		items.append(QJsonObject{{"id", item.id},
					 {"title", project.titleOf(item)},
					 {"template", tpl ? tpl->name : QString()}});
	}
	const QJsonObject root{{"api", apiVersion}, {"ready", readyId}, {"onAir", onAirId}, {"items", items}};
	return QJsonDocument(root).toJson(QJsonDocument::Compact);
}

} // namespace quickoverlay::integration
