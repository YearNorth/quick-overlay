// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 YearNorth
#include "ui/lists-dialog.hpp"
#include "controller/overlay-controller.hpp"
#include "ui/look.hpp"

#include <obs-module.h>

#include <QCheckBox>
#include <QComboBox>
#include <QFileDialog>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QSet>
#include <QTableWidget>
#include <QVBoxLayout>

namespace quickoverlay {

namespace {
QString text(const char *key)
{
	return QString::fromUtf8(obs_module_text(key));
}

// What the table shows of a list, to know whether it changed elsewhere.
QByteArray signature(const DataList *l)
{
	if (!l)
		return {};
	QByteArray s = l->id.toUtf8() + '\x1d' + l->columns.join(QChar(0x1f)).toUtf8();
	for (const auto &r : l->rows)
		s += '\x1e' + r.id.toUtf8() + '\x1d' + r.values.join(QChar(0x1f)).toUtf8();
	return s;
}
} // namespace

ListsDialog::ListsDialog(OverlayController *controller, QWidget *parent) : QDialog(parent), controller_(controller)
{
	setWindowTitle(text("Lists.Title"));
	setStyleSheet(look::styleSheet());
	setModal(false);
	setWindowFlag(Qt::WindowContextHelpButtonHint, false);
	resize(760, 520);

	lists_ = new QComboBox;
	auto *newList = look::iconButton(look::icon::plus, text("Lists.New.Tip"), QStringLiteral("+"));
	reload_ = look::iconButton(look::icon::reload, text("Lists.Reload.Tip"), QStringLiteral("R"));
	auto *hint = new QLabel(text("Lists.Import.Hint"));
	hint->setObjectName("muted");
	removeList_ = look::iconButton(look::icon::trash, text("Lists.Remove.Tip"), QStringLiteral("-"));
	auto *top = new QHBoxLayout;
	top->addWidget(lists_, 1);
	for (auto *b : {newList, reload_, removeList_})
		top->addWidget(b);

	name_ = new QLineEdit;
	name_->setPlaceholderText(text("Editor.Name"));
	source_ = new QLabel;
	source_->setObjectName("muted");
	source_->setTextFormat(Qt::PlainText);
	// A long path never squeezes the name: it is cut, and whole in the tooltip.
	source_->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
	name_->setMinimumWidth(220);
	header_ = new QCheckBox(text("Lists.Header"));
	header_->setToolTip(text("Lists.Header.Tip"));
	auto *nameRow = new QHBoxLayout;
	nameRow->addWidget(name_, 1);
	nameRow->addWidget(header_);
	nameRow->addWidget(source_, 2);

	table_ = new QTableWidget;
	table_->setToolTip(text("Lists.Table.Tip"));
	table_->setSelectionBehavior(QAbstractItemView::SelectItems);
	table_->horizontalHeader()->setStretchLastSection(true);
	table_->horizontalHeader()->setSectionsClickable(true);

	auto *addRow = new QPushButton(text("Lists.AddRow"));
	removeRows_ = new QPushButton(text("Lists.RemoveRows"));
	removeRows_->setToolTip(text("Lists.RemoveRows.Tip"));
	auto *addColumn = new QPushButton(text("Lists.AddColumn"));
	removeColumn_ = new QPushButton(text("Lists.RemoveColumn"));
	toRundown_ = new QPushButton(text("Lists.ToRundown"));
	toRundown_->setToolTip(text("Lists.ToRundown.Tip"));
	auto *close = new QPushButton(text("Editor.Close"));
	auto *bottom = new QHBoxLayout;
	for (auto *b : {addRow, removeRows_, addColumn, removeColumn_})
		bottom->addWidget(b);
	bottom->addStretch(1);
	bottom->addWidget(toRundown_);
	bottom->addWidget(close);

	auto *column = new QVBoxLayout(this);
	column->addLayout(top);
	column->addWidget(hint);
	column->addLayout(nameRow);
	column->addWidget(table_, 1);
	column->addLayout(bottom);

	connect(lists_, &QComboBox::currentIndexChanged, this, [this] {
		if (updating_)
			return;
		listId_ = lists_->currentData().toString();
		refresh();
	});
	connect(newList, &QPushButton::clicked, this, [this] {
		DataList l;
		l.id = newId();
		l.name = text("Lists.NewName");
		l.columns = {QStringLiteral("name"), QStringLiteral("role")};
		listId_ = l.id;
		controller_->editList(l);
	});
	connect(reload_, &QPushButton::clicked, this, [this] {
		QString error;
		if (!controller_->reloadList(listId_, &error))
			QMessageBox::warning(
				this, text("Lists.Title"),
				text("Import.Failed").arg(currentList() ? currentList()->sourcePath : QString(), error));
	});
	connect(removeList_, &QPushButton::clicked, this, [this] {
		const auto *l = currentList();
		if (!l || QMessageBox::question(this, text("Lists.Title"), text("Lists.Remove.Confirm").arg(l->name)) !=
				  QMessageBox::Yes)
			return;
		controller_->removeList(listId_);
		listId_.clear();
		refresh();
	});
	connect(header_, &QCheckBox::toggled, this, [this](bool checked) {
		if (updating_ || !controller_)
			return;
		QString error;
		if (!controller_->setListHeader(listId_, checked, &error))
			QMessageBox::warning(
				this, text("Lists.Title"),
				text("Import.Failed").arg(currentList() ? currentList()->sourcePath : QString(), error));
	});
	connect(name_, &QLineEdit::textChanged, this,
		[this](const QString &v) { editList([&](DataList &l) { l.name = v; }); });
	connect(table_, &QTableWidget::cellChanged, this, [this](int r, int c) {
		if (updating_)
			return;
		const QString value = table_->item(r, c) ? table_->item(r, c)->text() : QString();
		editList([&](DataList &l) {
			if (r >= l.rows.size())
				return;
			auto &values = l.rows[r].values;
			while (values.size() <= c)
				values.append(QString());
			values[c] = value;
		});
	});
	// A double click on a column's title renames it: the template's {fields} use these names.
	connect(table_->horizontalHeader(), &QHeaderView::sectionDoubleClicked, this, [this](int c) {
		const auto *l = currentList();
		if (!l || c >= l->columns.size())
			return;
		bool ok = false;
		const QString name = QInputDialog::getText(this, text("Lists.RenameColumn"),
							   text("Lists.RenameColumn.Label"), QLineEdit::Normal,
							   l->columns[c], &ok)
					     .trimmed();
		if (ok && !name.isEmpty() && !l->columns.contains(name))
			editList([&](DataList &x) { x.columns[c] = name; });
	});
	connect(addRow, &QPushButton::clicked, this, [this] {
		editList([&](DataList &l) {
			DataRow r;
			r.id = newId();
			for (int i = 0; i < l.columns.size(); ++i)
				r.values.append(QString());
			l.rows.append(r);
		});
		table_->scrollToBottom();
		if (table_->rowCount())
			table_->editItem(table_->item(table_->rowCount() - 1, 0));
	});
	connect(removeRows_, &QPushButton::clicked, this, [this] {
		const auto ids = selectedRowIds();
		if (!ids.isEmpty())
			controller_->removeRows(listId_, ids);
	});
	connect(addColumn, &QPushButton::clicked, this, [this] {
		editList([&](DataList &l) {
			QString name;
			for (int n = int(l.columns.size()) + 1; name.isEmpty() || l.columns.contains(name); ++n)
				name = text("Lists.ColumnName").arg(n);
			l.columns.append(name);
		});
	});
	connect(removeColumn_, &QPushButton::clicked, this, [this] {
		const int c = table_->currentColumn();
		const auto *l = currentList();
		if (!l || c < 0 || c >= l->columns.size())
			return;
		if (QMessageBox::question(this, text("Lists.Title"),
					  text("Lists.RemoveColumn.Confirm").arg(l->columns[c])) != QMessageBox::Yes)
			return;
		editList([&](DataList &x) {
			x.columns.removeAt(c);
			for (auto &r : x.rows)
				if (c < r.values.size())
					r.values.removeAt(c);
		});
	});
	connect(toRundown_, &QPushButton::clicked, this, [this] {
		const auto ids = selectedRowIds();
		if (!ids.isEmpty())
			controller_->addToRundown(listId_, ids);
	});
	connect(table_, &QTableWidget::itemSelectionChanged, this, [this] {
		const bool rows = !selectedRowIds().isEmpty();
		removeRows_->setEnabled(rows);
		toRundown_->setEnabled(rows);
		removeColumn_->setEnabled(table_->currentColumn() >= 0);
	});
	connect(close, &QPushButton::clicked, this, &QDialog::close);
	connect(controller, &OverlayController::projectEdited, this, &ListsDialog::refresh);

	if (!controller->project().lists.isEmpty())
		listId_ = controller->project().lists.first().id;
	refresh();
}

const DataList *ListsDialog::currentList() const
{
	return controller_ ? controller_->project().list(listId_) : nullptr;
}

template<typename Change> void ListsDialog::editList(Change change)
{
	if (updating_ || !controller_)
		return;
	const auto *l = currentList();
	if (!l)
		return;
	DataList copy = *l;
	change(copy);
	// The table already shows a cell's edit: no rebuild (the controller's signal comes back at
	// once), so the cursor stays where it is. Rows or columns added, removed or renamed rebuild it.
	if (signature(l) == shown_ && copy.columns == l->columns && copy.rows.size() == l->rows.size())
		shown_ = signature(&copy);
	controller_->editList(copy);
}

QStringList ListsDialog::selectedRowIds() const
{
	const auto *l = currentList();
	QStringList ids;
	if (!l)
		return ids;
	QSet<int> rows;
	for (const auto *item : table_->selectedItems())
		rows.insert(item->row());
	for (int r : rows)
		if (r < l->rows.size())
			ids.append(l->rows[r].id);
	return ids;
}

void ListsDialog::refresh()
{
	if (!controller_)
		return;
	const auto &project = controller_->project();
	if (!currentList())
		listId_ = project.lists.isEmpty() ? QString() : project.lists.first().id;
	const auto *l = currentList();
	updating_ = true;
	lists_->clear();
	for (const auto &x : project.lists)
		lists_->addItem(x.name.isEmpty() ? QStringLiteral("—") : x.name, x.id);
	lists_->setCurrentIndex(lists_->findData(listId_));
	if (name_->text() != (l ? l->name : QString()))
		name_->setText(l ? l->name : QString());
	name_->setEnabled(l != nullptr);
	source_->setText(l && !l->sourcePath.isEmpty() ? l->sourcePath : text("Lists.NoFile"));
	source_->setToolTip(source_->text());
	reload_->setEnabled(l && !l->sourcePath.isEmpty());
	// Only a list read from a file or a link has a first row to read either way.
	header_->setEnabled(l && !l->sourcePath.isEmpty());
	header_->setChecked(l && l->header);
	removeList_->setEnabled(l != nullptr);
	updating_ = false;
	if (signature(l) != shown_)
		rebuildTable();
}

void ListsDialog::rebuildTable()
{
	const auto *l = currentList();
	updating_ = true;
	table_->clear();
	table_->setColumnCount(l ? int(l->columns.size()) : 0);
	table_->setRowCount(l ? int(l->rows.size()) : 0);
	if (l) {
		table_->setHorizontalHeaderLabels(l->columns);
		for (int r = 0; r < l->rows.size(); ++r)
			for (int c = 0; c < l->columns.size(); ++c)
				table_->setItem(r, c, new QTableWidgetItem(l->rows[r].values.value(c)));
	}
	shown_ = signature(l);
	removeRows_->setEnabled(false);
	toRundown_->setEnabled(false);
	removeColumn_->setEnabled(false);
	updating_ = false;
}

} // namespace quickoverlay
