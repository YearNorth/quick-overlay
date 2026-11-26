// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 YearNorth
#include "ui/item-dialog.hpp"
#include "ui/look.hpp"

#include <obs-module.h>

#include <QComboBox>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QLocale>
#include <QTableWidget>
#include <QVBoxLayout>

namespace quickoverlay {

namespace {
QString text(const char *key)
{
	return QString::fromUtf8(obs_module_text(key));
}

// A row as the operator recognises it: its first values.
QString rowTitle(const DataRow &row)
{
	QStringList parts;
	for (const auto &v : row.values)
		if (!v.trimmed().isEmpty() && parts.size() < 2)
			parts.append(v.trimmed());
	return parts.isEmpty() ? QStringLiteral("—") : parts.join(QStringLiteral(" · "));
}

QString seconds(int ms)
{
	return QLocale().toString(ms / 1000.0, 'f', 1) + QStringLiteral(" s");
}

enum AutoOutMode { FromTemplate, ByHand, OwnTime };
} // namespace

ItemDialog::ItemDialog(const Project &project, const RundownItem &item, QWidget *parent)
	: QDialog(parent),
	  project_(project),
	  item_(item)
{
	setWindowTitle(text("Item.Title"));
	setStyleSheet(look::styleSheet());
	setWindowFlag(Qt::WindowContextHelpButtonHint, false);
	resize(520, 480);

	label_ = new QLineEdit(item.label);
	label_->setPlaceholderText(text("Item.Label.Placeholder"));
	template_ = new QComboBox;
	for (const auto &t : project.templates)
		template_->addItem(t.name, t.id);
	template_->setCurrentIndex(qMax(0, template_->findData(item.templateId)));
	list_ = new QComboBox;
	list_->addItem(text("Item.List.None"), QString());
	for (const auto &l : project.lists)
		list_->addItem(l.name, l.id);
	list_->setCurrentIndex(qMax(0, list_->findData(item.listId)));
	row_ = new QComboBox;
	fields_ = new QTableWidget(0, 3);
	fields_->setHorizontalHeaderLabels({text("Item.Field"), text("Item.FromList"), text("Item.OwnValue")});
	fields_->horizontalHeader()->setStretchLastSection(true);
	fields_->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Stretch);
	fields_->verticalHeader()->setVisible(false);
	fields_->setToolTip(text("Item.Fields.Tip"));
	autoOutMode_ = new QComboBox;
	autoOutMode_->addItem(QString(), int(FromTemplate));
	autoOutMode_->addItem(text("Editor.AutoOut.Manual"), int(ByHand));
	autoOutMode_->addItem(text("Item.AutoOut.Own"), int(OwnTime));
	autoOut_ = new QDoubleSpinBox;
	autoOut_->setRange(0.5, 600);
	autoOut_->setDecimals(1);
	autoOut_->setSingleStep(0.5);
	autoOut_->setSuffix(QStringLiteral(" s"));
	autoOutMode_->setCurrentIndex(item.autoOutMs < 0 ? FromTemplate : item.autoOutMs == 0 ? ByHand : OwnTime);
	autoOut_->setValue(item.autoOutMs > 0 ? item.autoOutMs / 1000.0 : 8.0);

	auto *form = new QFormLayout;
	form->addRow(text("Item.Label"), label_);
	form->addRow(text("Item.Template"), template_);
	form->addRow(text("Item.List"), list_);
	form->addRow(text("Item.Row"), row_);
	auto *autoOutRow = new QHBoxLayout;
	autoOutRow->addWidget(autoOutMode_, 1);
	autoOutRow->addWidget(autoOut_);
	form->addRow(text("Editor.AutoOut"), autoOutRow);
	auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
	auto *column = new QVBoxLayout(this);
	column->addLayout(form);
	column->addWidget(fields_, 1);
	column->addWidget(buttons);

	connect(label_, &QLineEdit::textChanged, this, [this](const QString &v) { item_.label = v.trimmed(); });
	connect(template_, &QComboBox::currentIndexChanged, this, [this] {
		item_.templateId = template_->currentData().toString();
		refreshFields();
		refreshAutoOut();
	});
	connect(list_, &QComboBox::currentIndexChanged, this, [this] {
		if (updating_)
			return;
		item_.listId = list_->currentData().toString();
		item_.rowId.clear();
		refreshRows();
	});
	connect(row_, &QComboBox::currentIndexChanged, this, [this] {
		if (updating_)
			return;
		item_.rowId = row_->currentData().toString();
		refreshFields();
	});
	connect(fields_, &QTableWidget::cellChanged, this, [this](int r, int c) {
		if (updating_ || c != 2)
			return;
		const QString field = fields_->item(r, 0)->text();
		const QString value = fields_->item(r, 2)->text();
		// Empty: the row's value. A value of its own is kept even when the row changes.
		if (value.isEmpty())
			item_.values.remove(field);
		else
			item_.values.insert(field, value);
	});
	connect(autoOutMode_, &QComboBox::currentIndexChanged, this, &ItemDialog::refreshAutoOut);
	connect(autoOut_, &QDoubleSpinBox::valueChanged, this, &ItemDialog::refreshAutoOut);
	connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
	connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
	refreshRows();
	refreshAutoOut();
}

void ItemDialog::refreshRows()
{
	updating_ = true;
	row_->clear();
	if (const auto *l = project_.list(item_.listId))
		for (const auto &r : l->rows)
			row_->addItem(rowTitle(r), r.id);
	row_->setEnabled(row_->count() > 0);
	if (row_->count()) {
		const int at = row_->findData(item_.rowId);
		row_->setCurrentIndex(at >= 0 ? at : 0);
		item_.rowId = row_->currentData().toString();
	}
	updating_ = false;
	refreshFields();
}

void ItemDialog::refreshFields()
{
	updating_ = true;
	RundownItem fromRow = item_;
	fromRow.values.clear();
	const auto rowValues = project_.valuesFor(fromRow);
	QStringList fields;
	if (const auto *t = project_.findTemplate(item_.templateId))
		fields = t->fields();
	// Values of its own for fields the template does not use stay, and show too.
	for (auto i = item_.values.cbegin(); i != item_.values.cend(); ++i)
		if (!fields.contains(i.key()))
			fields.append(i.key());
	fields_->setRowCount(int(fields.size()));
	for (int r = 0; r < fields.size(); ++r) {
		auto *name = new QTableWidgetItem(fields[r]);
		name->setFlags(Qt::ItemIsEnabled);
		auto *listValue = new QTableWidgetItem(rowValues.value(fields[r]));
		listValue->setFlags(Qt::ItemIsEnabled);
		listValue->setForeground(look::muted);
		fields_->setItem(r, 0, name);
		fields_->setItem(r, 1, listValue);
		fields_->setItem(r, 2, new QTableWidgetItem(item_.values.value(fields[r])));
	}
	fields_->resizeColumnToContents(0);
	updating_ = false;
}

void ItemDialog::refreshAutoOut()
{
	const auto *t = project_.findTemplate(item_.templateId);
	const int templateMs = t ? t->autoOutMs : 0;
	autoOutMode_->setItemText(
		FromTemplate,
		text("Item.AutoOut.Template").arg(templateMs > 0 ? seconds(templateMs) : text("Editor.AutoOut.Manual")));
	const int mode = autoOutMode_->currentData().toInt();
	autoOut_->setEnabled(mode == OwnTime);
	item_.autoOutMs = mode == FromTemplate ? -1 : mode == ByHand ? 0 : qRound(autoOut_->value() * 1000);
}

} // namespace quickoverlay
