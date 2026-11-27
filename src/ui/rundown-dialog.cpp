// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 YearNorth
#include "ui/rundown-dialog.hpp"
#include "controller/overlay-controller.hpp"
#include "model/sources.hpp"
#include "ui/look.hpp"

#include <obs-module.h>

#include <QComboBox>
#include <QFile>
#include <QFileDialog>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QInputDialog>
#include <QLabel>
#include <QMenu>
#include <QMessageBox>
#include <QPushButton>
#include <QSet>
#include <QTableWidget>
#include <QTimer>
#include <QVBoxLayout>

#include <functional>

namespace quickoverlay {

namespace {
QString text(const char *key)
{
	return QString::fromUtf8(obs_module_text(key));
}

// A field as the operator reads it: "Nome" for {name}, else the field itself.
QString fieldTitle(const QString &field)
{
	const QByteArray key = "Field." + field.toUtf8();
	const QString title = QString::fromUtf8(obs_module_text(key.constData()));
	return title == QString::fromUtf8(key) ? field : title;
}

constexpr int fixedColumns = 2; // Stile, Tema.

// What the table shows, to rebuild it only when the project changed elsewhere.
QByteArray signature(const Project &p)
{
	QByteArray s = p.activeThemeId.toUtf8() + '\x1d' + p.rundownFields().join(QChar(0x1f)).toUtf8();
	for (const auto &t : p.templates)
		s += '\x1e' + t.id.toUtf8() + '\x1f' + t.name.toUtf8() + '\x1f' + t.fields().join(QChar(0x1f)).toUtf8();
	for (const auto &t : p.themes)
		s += '\x1e' + t.id.toUtf8() + '\x1f' + t.name.toUtf8();
	for (const auto &it : p.rundown) {
		s += '\x1c' + it.id.toUtf8() + '\x1f' + it.templateId.toUtf8() + '\x1f' + it.themeId.toUtf8();
		const auto values = p.valuesFor(it);
		for (const auto &f : p.rundownFields())
			s += '\x1f' + values.value(f).toUtf8() + (it.values.contains(f) ? "*" : "");
	}
	return s;
}
} // namespace

RundownDialog::RundownDialog(OverlayController *controller, QWidget *parent) : QDialog(parent), controller_(controller)
{
	setWindowTitle(text("Rundown.Title"));
	setStyleSheet(look::styleSheet() + QStringLiteral(R"(
QTableWidget { background: #1c1d23; gridline-color: #2d2f37; selection-background-color: #383b45; selection-color: #e9eaf0; }
QTableWidget QComboBox { border: 0; border-radius: 0; background: transparent; padding: 0 4px; min-height: 0; }
QHeaderView::section { background: #23242b; color: #a0a3b4; border: 0; border-right: 1px solid #2d2f37; border-bottom: 1px solid #3f424e; padding: 3px 6px; }
QHeaderView::section:vertical { padding: 0 6px; }
)"));
	setModal(false);
	setWindowFlag(Qt::WindowContextHelpButtonHint, false);
	resize(880, 520);

	// Toolbar: where rows come from, then rows and columns.
	import_ = new QPushButton(text("Rundown.Import"));
	import_->setToolTip(text("Dock.Import.Tip"));
	auto *reload = new QPushButton(text("Rundown.Sources"));
	reload->setToolTip(text("Rundown.Sources.Tip"));
	auto *addRowButton = new QPushButton(text("Lists.AddRow"));
	auto *removeRows = new QPushButton(text("Lists.RemoveRows"));
	removeRows->setToolTip(text("Rundown.RemoveRows.Tip"));
	auto *addColumn = new QPushButton(text("Lists.AddColumn"));
	status_ = new QLabel;
	status_->setObjectName("muted");
	auto *top = new QHBoxLayout;
	for (auto *b : {import_, reload, addRowButton, removeRows, addColumn})
		top->addWidget(b);
	top->addStretch(1);
	top->addWidget(status_);

	table_ = new QTableWidget;
	table_->setToolTip(text("Rundown.Table.Tip"));
	table_->setSelectionBehavior(QAbstractItemView::SelectItems);
	table_->setContextMenuPolicy(Qt::CustomContextMenu);
	table_->horizontalHeader()->setContextMenuPolicy(Qt::CustomContextMenu);
	table_->horizontalHeader()->setStretchLastSection(true);
	table_->horizontalHeader()->setSectionResizeMode(QHeaderView::Interactive);
	// Rows are reordered by dragging their number.
	table_->verticalHeader()->setSectionsMovable(true);
	table_->verticalHeader()->setToolTip(text("Rundown.Order.Tip"));

	auto *hint = new QLabel(text("Rundown.Hint"));
	hint->setObjectName("muted");
	hint->setWordWrap(true);
	auto *close = new QPushButton(text("Editor.Close"));
	auto *bottom = new QHBoxLayout;
	bottom->addWidget(hint, 1);
	bottom->addWidget(close);

	auto *column = new QVBoxLayout(this);
	column->addLayout(top);
	column->addWidget(table_, 1);
	column->addLayout(bottom);

	connect(import_, &QPushButton::clicked, this, [this] {
		QMenu menu(this);
		auto *file = menu.addAction(text("Import.File"));
		auto *link = menu.addAction(text("Import.Link"));
		const QAction *chosen = menu.exec(import_->mapToGlobal(QPoint(0, import_->height())));
		if (chosen == file)
			importFile();
		else if (chosen == link)
			importLink();
	});
	// The files and sheets the rows come from: read again, header or not, or taken away.
	connect(reload, &QPushButton::clicked, this, [this, reload] {
		if (!controller_)
			return;
		QMenu menu(this);
		auto warn = [this](const QString &source, const QString &error) {
			QMessageBox::warning(this, text("Rundown.Title"), text("Import.Failed").arg(source, error));
		};
		auto *all = menu.addAction(text("Rundown.Sources.ReloadAll"));
		connect(all, &QAction::triggered, this, [this, warn] {
			QString error;
			if (!controller_->reloadAll(&error))
				warn(QString(), error);
		});
		bool any = false;
		for (const auto &l : controller_->project().lists) {
			if (l.sourcePath.isEmpty())
				continue;
			any = true;
			auto *sub = menu.addMenu(l.name);
			sub->setToolTipsVisible(true);
			sub->menuAction()->setToolTip(l.sourcePath);
			const QString id = l.id;
			const QString source = l.sourcePath;
			connect(sub->addAction(text("Rundown.Sources.Reload")), &QAction::triggered, this,
				[this, id, source, warn] {
					QString error;
					if (!controller_->reloadList(id, &error))
						warn(source, error);
				});
			auto *header = sub->addAction(text("Lists.Header.Tip"));
			header->setCheckable(true);
			header->setChecked(l.header);
			connect(header, &QAction::toggled, this, [this, id, source, warn](bool on) {
				QString error;
				if (!controller_->setListHeader(id, on, &error))
					warn(source, error);
			});
			sub->addSeparator();
			connect(sub->addAction(text("Rundown.Sources.Remove")), &QAction::triggered, this, [this, id] {
				if (QMessageBox::question(this, text("Rundown.Title"),
							  text("Rundown.Sources.Remove.Confirm")) == QMessageBox::Yes)
					controller_->removeList(id);
			});
		}
		all->setEnabled(any);
		if (!any)
			menu.addAction(text("Rundown.Sources.None"))->setEnabled(false);
		menu.exec(reload->mapToGlobal(QPoint(0, reload->height())));
	});
	connect(addRowButton, &QPushButton::clicked, this, &RundownDialog::addRow);
	connect(removeRows, &QPushButton::clicked, this, [this] {
		const auto ids = selectedItems();
		if (ids.isEmpty() || !controller_)
			return;
		if (QMessageBox::question(this, text("Rundown.Title"),
					  text("Rundown.RemoveRows.Confirm").arg(ids.size())) != QMessageBox::Yes)
			return;
		for (const auto &id : ids)
			controller_->removeRundownItem(id);
	});
	connect(addColumn, &QPushButton::clicked, this, [this] {
		bool ok = false;
		const QString name = QInputDialog::getText(this, text("Lists.AddColumn"),
							   text("Lists.RenameColumn.Label"), QLineEdit::Normal,
							   QString(), &ok);
		if (ok && controller_ && !controller_->addColumn(name))
			QMessageBox::warning(this, text("Rundown.Title"), text("Rundown.Column.Refused"));
	});
	connect(close, &QPushButton::clicked, this, &QDialog::close);

	// A cell written: a value of the row, a correction on a row from a source.
	connect(table_, &QTableWidget::cellChanged, this, [this](int row, int column) {
		if (updating_ || row == 0 || column < fixedColumns || !controller_)
			return;
		const QString id = itemAt(row);
		const QString field = fields_.value(column - fixedColumns);
		const QString value = table_->item(row, column) ? table_->item(row, column)->text() : QString();
		updating_ = true; // The table already shows it: no rebuild under the cursor.
		controller_->setItemValue(id, field, value);
		updating_ = false;
		shown_.clear();
		QTimer::singleShot(0, this, &RundownDialog::rebuild); // Its correction mark, after the edit.
	});
	connect(table_->verticalHeader(), &QHeaderView::sectionMoved, this, [this](int, int from, int to) {
		if (!controller_)
			return;
		// The first row (every row) stays first; the others are items, one row below their index.
		if (from == 0 || to == 0) {
			QTimer::singleShot(0, this, [this] {
				shown_.clear();
				rebuild();
			});
			return;
		}
		QTimer::singleShot(0, controller_, [c = controller_, from, to] {
			if (c)
				c->moveRundownItem(from - 1, to - 1);
		});
	});
	connect(table_, &QWidget::customContextMenuRequested, this, &RundownDialog::showCellMenu);
	connect(table_->horizontalHeader(), &QWidget::customContextMenuRequested, this, &RundownDialog::showColumnMenu);
	connect(controller, &OverlayController::projectEdited, this, [this] {
		if (!updating_)
			rebuild();
	});
	connect(controller, &OverlayController::stateChanged, this, &RundownDialog::refreshMarks);
	rebuild();
}

QString RundownDialog::itemAt(int row) const
{
	const auto *header = table_->verticalHeaderItem(row);
	return header ? header->data(Qt::UserRole).toString() : QString();
}

QStringList RundownDialog::selectedItems() const
{
	QSet<int> rows;
	for (const auto &index : table_->selectionModel()->selectedIndexes())
		rows.insert(index.row());
	if (rows.isEmpty() && table_->currentRow() > 0)
		rows.insert(table_->currentRow());
	QStringList ids;
	for (int r : rows)
		if (r > 0 && !itemAt(r).isEmpty())
			ids.append(itemAt(r));
	return ids;
}

void RundownDialog::rebuild()
{
	if (!controller_)
		return;
	const Project &project = controller_->project();
	const QByteArray now = signature(project);
	if (now == shown_)
		return;
	shown_ = now;
	const QString current = itemAt(table_->currentRow());
	const int currentColumn = table_->currentColumn();
	updating_ = true;
	fields_ = project.rundownFields();
	table_->setRowCount(0); // Also forgets the rows' dragged order: the project's is the order.
	table_->setColumnCount(fixedColumns + int(fields_.size()));
	table_->setRowCount(1 + int(project.rundown.size()));
	QStringList titles{text("Rundown.Style"), text("Rundown.Theme")};
	for (const auto &f : fields_)
		titles.append(fieldTitle(f));
	table_->setHorizontalHeaderLabels(titles);
	for (int c = 0; c < fields_.size(); ++c)
		table_->horizontalHeaderItem(fixedColumns + c)->setToolTip(QStringLiteral("{%1}").arg(fields_[c]));

	auto combo = [](const QString &first, const QString &firstData) {
		auto *box = new QComboBox;
		box->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
		box->setMinimumContentsLength(8);
		if (!first.isNull())
			box->addItem(first, firstData);
		return box;
	};
	// A change from a combo: applied after its signal, as the rebuild replaces the combo.
	auto later = [this](std::function<void()> apply) {
		QTimer::singleShot(0, this, [this, apply] {
			if (controller_)
				apply();
		});
	};

	// The first row: a style or a theme for every row.
	auto *all = new QTableWidgetItem(text("Rundown.All"));
	all->setToolTip(text("Rundown.All.Tip"));
	table_->setVerticalHeaderItem(0, all);
	auto *allStyles = combo(text("Rundown.All.Style"), QString());
	for (const auto &t : project.templates)
		allStyles->addItem(t.name, t.id);
	allStyles->setToolTip(text("Rundown.All.Style.Tip"));
	table_->setCellWidget(0, 0, allStyles);
	connect(allStyles, &QComboBox::activated, this, [this, allStyles, later](int index) {
		const QString id = allStyles->itemData(index).toString();
		if (!id.isEmpty())
			later([this, id] { controller_->setAllTemplates(id); });
	});
	auto *eventTheme = combo(QString(), QString());
	for (const auto &t : project.themes)
		eventTheme->addItem(t.name, t.id);
	eventTheme->setCurrentIndex(eventTheme->findData(project.activeThemeId));
	eventTheme->setToolTip(text("Rundown.All.Theme.Tip"));
	table_->setCellWidget(0, 1, eventTheme);
	connect(eventTheme, &QComboBox::activated, this, [this, eventTheme, later](int index) {
		const QString id = eventTheme->itemData(index).toString();
		later([this, id] { controller_->setEventTheme(id); });
	});
	for (int c = fixedColumns; c < table_->columnCount(); ++c) {
		auto *cell = new QTableWidgetItem;
		cell->setFlags(Qt::NoItemFlags);
		cell->setBackground(QColor(0x23, 0x24, 0x2B));
		table_->setItem(0, c, cell);
	}

	// One row per item.
	const QColor unused(0x16, 0x17, 0x1C);
	for (int r = 0; r < project.rundown.size(); ++r) {
		const auto &it = project.rundown[r];
		const int row = r + 1;
		auto *number = new QTableWidgetItem(QString::number(row));
		number->setData(Qt::UserRole, it.id);
		table_->setVerticalHeaderItem(row, number);

		auto *style = combo(QString(), QString());
		for (const auto &t : project.templates)
			style->addItem(t.name, t.id);
		style->setCurrentIndex(style->findData(it.templateId));
		table_->setCellWidget(row, 0, style);
		const QString id = it.id;
		connect(style, &QComboBox::activated, this, [this, style, id, later](int index) {
			const QString tpl = style->itemData(index).toString();
			later([this, id, tpl] { controller_->setItemTemplate(id, tpl); });
		});
		auto *theme = combo(text("Rundown.EventTheme"), QString());
		for (const auto &t : project.themes)
			theme->addItem(t.name, t.id);
		theme->setCurrentIndex(qMax(0, theme->findData(it.themeId)));
		table_->setCellWidget(row, 1, theme);
		connect(theme, &QComboBox::activated, this, [this, theme, id, later](int index) {
			const QString themeId = theme->itemData(index).toString();
			later([this, id, themeId] { controller_->setItemTheme(id, themeId); });
		});

		const auto *tpl = project.findTemplate(it.templateId);
		const QStringList used = tpl ? tpl->fields() : QStringList();
		const auto values = project.valuesFor(it);
		const auto source = project.sourceValuesFor(it);
		const bool linked = project.list(it.listId) && project.list(it.listId)->row(it.rowId);
		for (int c = 0; c < fields_.size(); ++c) {
			const QString &f = fields_[c];
			auto *cell = new QTableWidgetItem(values.value(f));
			if (!used.contains(f)) {
				// Not in this row's style: kept, greyed.
				cell->setBackground(unused);
				cell->setForeground(look::faint);
				cell->setToolTip(text("Rundown.Unused.Tip"));
			} else if (linked && it.values.contains(f)) {
				// A correction over the source: marked, and the source's value in the tooltip.
				QFont font = cell->font();
				font.setItalic(true);
				cell->setFont(font);
				cell->setForeground(look::pending);
				cell->setToolTip(text("Rundown.Corrected.Tip").arg(source.value(f)));
			}
			table_->setItem(row, fixedColumns + c, cell);
		}
	}
	// Style and theme wide enough for their names ("Tema dell'evento").
	table_->resizeColumnToContents(0);
	table_->resizeColumnToContents(1);
	table_->setColumnWidth(0, qMax(table_->columnWidth(0), 150));
	table_->setColumnWidth(1, qMax(table_->columnWidth(1), 160));
	for (int c = fixedColumns; c < table_->columnCount(); ++c)
		table_->setColumnWidth(c, qMax(120, qMin(260, table_->columnWidth(c))));
	updating_ = false;
	refreshMarks();
	if (!current.isEmpty())
		for (int r = 1; r < table_->rowCount(); ++r)
			if (itemAt(r) == current)
				table_->setCurrentCell(r, qMax(0, currentColumn));
}

void RundownDialog::refreshMarks()
{
	if (!controller_)
		return;
	const auto &channel = controller_->channel();
	// The row numbers say what is on air (red) and what is ready (orange), as the panel does.
	for (int r = 1; r < table_->rowCount(); ++r) {
		auto *number = table_->verticalHeaderItem(r);
		if (!number)
			continue;
		const QString id = number->data(Qt::UserRole).toString();
		const bool onAir = channel.isOnAir() && id == channel.onAirItem();
		const bool ready = channel.hasReady() && id == channel.readyItem();
		number->setText((onAir   ? QStringLiteral("● ")
				 : ready ? QStringLiteral("○ ")
					 : QString()) +
				QString::number(r));
		number->setForeground(onAir ? look::onAir : ready ? look::pending : look::muted);
	}
	status_->setText(controller_->isReading() ? text("Import.Reading") : QString());
}

void RundownDialog::focusItem(const QString &itemId)
{
	for (int r = 1; r < table_->rowCount(); ++r)
		if (itemAt(r) == itemId) {
			table_->setCurrentCell(r, table_->columnCount() > fixedColumns ? fixedColumns : 0);
			table_->scrollToItem(table_->item(r, table_->currentColumn()));
			return;
		}
}

void RundownDialog::addRow()
{
	if (!controller_)
		return;
	const auto &project = controller_->project();
	const QString after = itemAt(table_->currentRow());
	int at = int(project.rundown.size());
	for (int i = 0; i < project.rundown.size(); ++i)
		if (project.rundown[i].id == after)
			at = i + 1;
	RundownItem item;
	item.id = newId();
	// The style of the row it follows, else the first one.
	const auto *previous = project.item(after);
	item.templateId = previous                      ? previous->templateId
			  : project.templates.isEmpty() ? QString()
							: project.templates.first().id;
	item.channelId = project.channels.isEmpty() ? QString() : project.channels.first().id;
	controller_->addRundownItem(item, at);
	rebuild();
	focusItem(item.id);
	if (table_->columnCount() > fixedColumns)
		table_->editItem(table_->item(table_->currentRow(), fixedColumns));
}

void RundownDialog::showCellMenu(const QPoint &at)
{
	if (!controller_)
		return;
	const QModelIndex index = table_->indexAt(at);
	const int row = index.row();
	const QString id = itemAt(row);
	QMenu menu(this);
	if (row > 0 && !id.isEmpty()) {
		const auto &project = controller_->project();
		const auto *it = project.item(id);
		const QString field = index.column() >= fixedColumns ? fields_.value(index.column() - fixedColumns)
								     : QString();
		const bool linked = it && project.list(it->listId) && project.list(it->listId)->row(it->rowId);
		if (it && linked && it->values.contains(field)) {
			const QString source = project.sourceValuesFor(*it).value(field);
			connect(menu.addAction(text("Rundown.Restore").arg(source)), &QAction::triggered, this,
				[this, id, field, source] { controller_->setItemValue(id, field, source); });
			menu.addSeparator();
		}
		connect(menu.addAction(text("Rundown.InsertRow")), &QAction::triggered, this, [this, row] {
			table_->setCurrentCell(row, table_->currentColumn());
			addRow();
		});
		connect(menu.addAction(text("Rundown.Duplicate")), &QAction::triggered, this,
			[this, id] { controller_->duplicateRundownItem(id); });
		menu.addSeparator();
		connect(menu.addAction(text("Rundown.Remove")), &QAction::triggered, this,
			[this, id] { controller_->removeRundownItem(id); });
	} else {
		connect(menu.addAction(text("Lists.AddRow")), &QAction::triggered, this, &RundownDialog::addRow);
	}
	menu.exec(table_->viewport()->mapToGlobal(at));
}

void RundownDialog::showColumnMenu(const QPoint &at)
{
	if (!controller_)
		return;
	const int column = table_->horizontalHeader()->logicalIndexAt(at);
	QMenu menu(this);
	const QString field = column >= fixedColumns ? fields_.value(column - fixedColumns) : QString();
	if (!field.isEmpty()) {
		connect(menu.addAction(text("Lists.RenameColumn") + QStringLiteral("…")), &QAction::triggered, this,
			[this, field] {
				bool ok = false;
				const QString name = QInputDialog::getText(this, text("Lists.RenameColumn"),
									   text("Lists.RenameColumn.Label"),
									   QLineEdit::Normal, field, &ok);
				if (ok && name.trimmed() != field && !controller_->renameColumn(field, name))
					QMessageBox::warning(this, text("Rundown.Title"),
							     text("Rundown.Column.Refused"));
			});
		auto *remove = menu.addAction(text("Lists.RemoveColumn"));
		// A field a style uses stays: removing it would leave a hole in that style.
		const bool inUse = controller_->project().fieldInUse(field);
		remove->setEnabled(!inUse);
		if (inUse)
			remove->setText(text("Rundown.Column.InUse"));
		connect(remove, &QAction::triggered, this, [this, field] { controller_->removeColumn(field); });
		menu.addSeparator();
	}
	connect(menu.addAction(text("Lists.AddColumn")), &QAction::triggered, this, [this] {
		bool ok = false;
		const QString name = QInputDialog::getText(this, text("Lists.AddColumn"),
							   text("Lists.RenameColumn.Label"), QLineEdit::Normal,
							   QString(), &ok);
		if (ok && !controller_->addColumn(name))
			QMessageBox::warning(this, text("Rundown.Title"), text("Rundown.Column.Refused"));
	});
	menu.exec(table_->horizontalHeader()->mapToGlobal(at));
}

void RundownDialog::importFile()
{
	const QString path = QFileDialog::getOpenFileName(this, text("Import.Title"), QString(), text("Import.Filter"));
	if (path.isEmpty() || !controller_)
		return;
	QString sheet;
	if (sources::isXlsx(path)) {
		// A workbook with more sheets: which one.
		QFile file(path);
		QString error;
		const QStringList sheets = file.open(QIODevice::ReadOnly) ? sources::xlsxSheets(file.readAll(), &error)
									  : QStringList();
		if (sheets.isEmpty()) {
			QMessageBox::warning(
				this, text("Import.Title"),
				text("Import.Failed").arg(path, error.isEmpty() ? file.errorString() : error));
			return;
		}
		sheet = sheets.first();
		if (sheets.size() > 1) {
			bool ok = false;
			sheet = QInputDialog::getItem(this, text("Import.Title"), text("Import.Sheet"), sheets, 0,
						      false, &ok);
			if (!ok)
				return;
		}
	}
	QString error;
	if (!controller_->importFile(path, sheet, &error))
		QMessageBox::warning(this, text("Import.Title"), text("Import.Failed").arg(path, error));
}

void RundownDialog::importLink()
{
	bool ok = false;
	const QString link = QInputDialog::getText(this, text("Import.Link.Title"), text("Import.Link.Label"),
						   QLineEdit::Normal, QString(), &ok)
				     .trimmed();
	if (ok && !link.isEmpty() && controller_)
		controller_->importLink(link);
}

} // namespace quickoverlay
