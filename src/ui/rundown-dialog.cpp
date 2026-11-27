// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 YearNorth
#include "ui/rundown-dialog.hpp"
#include "controller/overlay-controller.hpp"
#include "model/sources.hpp"
#include "ui/look.hpp"

#include <obs-module.h>

#include <QApplication>
#include <QComboBox>
#include <QDropEvent>
#include <QFile>
#include <QFileDialog>
#include <QFrame>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QInputDialog>
#include <QLabel>
#include <QMenu>
#include <QMessageBox>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QStyledItemDelegate>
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

enum Column { NumberColumn = 0, CheckColumn = 1, StyleColumn = 2, ThemeColumn = 3, FirstField = 4 };

// The rundown's table. Rows move by dragging their number (a column of its own, drawn by the same
// grid as the cells, so the numbers line up with the rows): the drop tells where, the table moves
// nothing itself, and the project's order comes back with the rebuild.
class RundownTable final : public QTableWidget {
public:
	std::function<void(int from, int to)> moved;

protected:
	void startDrag(Qt::DropActions actions) override
	{
		// Only from the number column: elsewhere a drag selects, as in any table.
		if (currentColumn() == NumberColumn)
			QTableWidget::startDrag(actions);
	}
	void dropEvent(QDropEvent *event) override
	{
		const int from = currentRow();
		const QModelIndex target = indexAt(event->position().toPoint());
		int insert = rowCount();
		if (target.isValid())
			insert = dropIndicatorPosition() == QAbstractItemView::BelowItem ? target.row() + 1
											 : target.row();
		const int to = insert > from ? insert - 1 : insert;
		event->setDropAction(Qt::IgnoreAction);
		event->accept();
		if (event->source() == this && from >= 0 && to >= 0 && to < rowCount() && from != to && moved)
			moved(from, to);
	}
};

// A selection box, drawn the same in the cells and in the column's title: empty, a filled square
// (some rows, in the title), a check mark (selected; every row, in the title).
void paintCheck(QPainter *p, const QRect &area, Qt::CheckState state)
{
	const qreal side = 14;
	const QRectF box(area.center().x() - side / 2 + 1, area.center().y() - side / 2 + 1, side, side);
	p->save();
	p->setRenderHint(QPainter::Antialiasing);
	if (state == Qt::Checked) {
		p->setPen(Qt::NoPen);
		p->setBrush(look::accent);
		p->drawRoundedRect(box, 3, 3);
		QPainterPath mark;
		mark.moveTo(box.left() + side * 0.24, box.top() + side * 0.52);
		mark.lineTo(box.left() + side * 0.43, box.top() + side * 0.71);
		mark.lineTo(box.left() + side * 0.77, box.top() + side * 0.31);
		p->setPen(QPen(Qt::white, 1.8, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
		p->setBrush(Qt::NoBrush);
		p->drawPath(mark);
	} else {
		p->setPen(QPen(look::muted, 1.2));
		p->setBrush(look::surfaceHigh);
		p->drawRoundedRect(box.adjusted(0.5, 0.5, -0.5, -0.5), 3, 3);
		if (state == Qt::PartiallyChecked) {
			p->setPen(Qt::NoPen);
			p->setBrush(look::accent);
			p->drawRoundedRect(box.adjusted(3.5, 3.5, -3.5, -3.5), 1.5, 1.5);
		}
	}
	p->restore();
}

// The selection column's cells: the box above, ticked with a click anywhere in the cell.
class CheckDelegate final : public QStyledItemDelegate {
public:
	using QStyledItemDelegate::QStyledItemDelegate;

	void paint(QPainter *p, const QStyleOptionViewItem &option, const QModelIndex &index) const override
	{
		QStyleOptionViewItem opt(option);
		initStyleOption(&opt, index);
		opt.features &= ~QStyleOptionViewItem::HasCheckIndicator;
		opt.text.clear();
		const QWidget *w = option.widget;
		(w ? w->style() : QApplication::style())->drawControl(QStyle::CE_ItemViewItem, &opt, p, w);
		paintCheck(p, option.rect, Qt::CheckState(index.data(Qt::CheckStateRole).toInt()));
	}

protected:
	bool editorEvent(QEvent *event, QAbstractItemModel *model, const QStyleOptionViewItem &,
			 const QModelIndex &index) override
	{
		if (!(index.flags() & Qt::ItemIsUserCheckable))
			return false;
		bool toggle = false;
		if (event->type() == QEvent::MouseButtonRelease)
			toggle = static_cast<QMouseEvent *>(event)->button() == Qt::LeftButton;
		else if (event->type() == QEvent::KeyPress)
			toggle = static_cast<QKeyEvent *>(event)->key() == Qt::Key_Space;
		else if (event->type() == QEvent::MouseButtonDblClick)
			return true;
		if (!toggle)
			return false;
		const auto state = Qt::CheckState(index.data(Qt::CheckStateRole).toInt());
		return model->setData(index, state == Qt::Checked ? Qt::Unchecked : Qt::Checked, Qt::CheckStateRole);
	}
};

// The column titles, with the selection's box over the selection column: a click selects every
// row, or none when every row is selected.
class CheckHeader final : public QHeaderView {
public:
	CheckHeader() : QHeaderView(Qt::Horizontal) {}
	std::function<Qt::CheckState()> state;
	std::function<void()> clicked;

protected:
	void paintSection(QPainter *p, const QRect &rect, int logicalIndex) const override
	{
		p->save();
		QHeaderView::paintSection(p, rect, logicalIndex);
		p->restore();
		if (logicalIndex == CheckColumn && state)
			paintCheck(p, rect, state());
	}
	void mousePressEvent(QMouseEvent *event) override
	{
		// Not the column's selection, as a title would: the rows' selection.
		if (event->button() == Qt::LeftButton && logicalIndexAt(event->position().toPoint()) == CheckColumn) {
			if (clicked)
				clicked();
			return;
		}
		QHeaderView::mousePressEvent(event);
	}
	void mouseDoubleClickEvent(QMouseEvent *event) override
	{
		// Two quick clicks are two clicks: all, then none.
		if (event->button() == Qt::LeftButton && logicalIndexAt(event->position().toPoint()) == CheckColumn) {
			if (clicked)
				clicked();
			return;
		}
		QHeaderView::mouseDoubleClickEvent(event);
	}
};

// What the table shows, to rebuild it only when the project changed elsewhere.
QByteArray signature(const Project &p)
{
	QByteArray s = p.rundownFields().join(QChar(0x1f)).toUtf8();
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

// A thin vertical line between groups of the toolbar.
QFrame *separator()
{
	auto *line = new QFrame;
	line->setFrameShape(QFrame::VLine);
	line->setObjectName("toolbarSeparator");
	line->setFixedWidth(1);
	return line;
}
} // namespace

RundownDialog::RundownDialog(OverlayController *controller, QWidget *parent) : QDialog(parent), controller_(controller)
{
	setWindowTitle(text("Rundown.Title"));
	// The table in the panel's colours: the row numbers look like the cells, not like a header.
	setStyleSheet(look::styleSheet() + QStringLiteral(R"(
QTableWidget { background: #1c1d23; gridline-color: #2d2f37; border: 1px solid #3f424e; border-radius: 4px; selection-background-color: #383b45; selection-color: #e9eaf0; }
QTableWidget QComboBox { border: 0; border-radius: 0; background: transparent; padding: 0 4px; min-height: 0; }
QHeaderView { background: #1c1d23; border: 0; }
QHeaderView::section { background: #23242b; color: #a0a3b4; border: 0; border-right: 1px solid #2d2f37; border-bottom: 1px solid #3f424e; padding: 4px 6px; font-weight: 600; }
QComboBox:disabled, QPushButton:disabled { color: #6e7180; background: #292a31; border-color: #363842; }
#toolbarSeparator { background: #3f424e; border: 0; margin: 4px 2px; }
#toolbarLabel { color: #a0a3b4; }
)"));
	setModal(false);
	setWindowFlag(Qt::WindowContextHelpButtonHint, false);
	resize(900, 540);

	// ---- Toolbar: sources | rows | columns | (status) selection
	import_ = look::iconButton(look::icon::importCsv, text("Rundown.Import.Tip"), QStringLiteral("CSV"));
	sources_ = look::iconButton(look::icon::reload, text("Rundown.Sources.Tip"), QStringLiteral("R"));
	auto *addRowButton = look::iconButton(look::icon::rowAdd, text("Rundown.AddRow.Tip"), QStringLiteral("+"));
	removeRows_ = look::iconButton(look::icon::rowRemove, text("Rundown.RemoveRows.Tip"), QStringLiteral("-"));
	auto *addColumnButton =
		look::iconButton(look::icon::columnAdd, text("Rundown.AddColumn.Tip"), QStringLiteral("+"));
	removeColumn_ =
		look::iconButton(look::icon::columnRemove, text("Rundown.RemoveColumn.Tip"), QStringLiteral("-"));
	status_ = new QLabel;
	status_->setObjectName("muted");
	auto *top = new QHBoxLayout;
	top->setSpacing(6);
	for (QWidget *w : std::initializer_list<QWidget *>{import_, sources_, separator(), addRowButton, removeRows_,
							   separator(), addColumnButton, removeColumn_})
		top->addWidget(w);
	top->addSpacing(8);
	top->addWidget(status_);
	top->addStretch(1);

	// ---- Table
	auto *table = new RundownTable;
	table_ = table;
	auto *header = new CheckHeader;
	table_->setHorizontalHeader(header);
	header->state = [this] {
		const int count = int(checkedItems().size());
		if (count == 0)
			return Qt::Unchecked;
		return count >= table_->rowCount() ? Qt::Checked : Qt::PartiallyChecked;
	};
	// Every row, or none when they all are.
	header->clicked = [this] {
		const bool all = table_->rowCount() > 0 && checkedItems().size() >= table_->rowCount();
		checked_.clear();
		updating_ = true;
		for (int r = 0; r < table_->rowCount(); ++r) {
			if (!all)
				checked_.insert(itemAt(r));
			if (auto *check = table_->item(r, CheckColumn))
				check->setCheckState(all ? Qt::Unchecked : Qt::Checked);
		}
		updating_ = false;
		refreshSelection();
	};
	table_->setItemDelegateForColumn(CheckColumn, new CheckDelegate(table_));
	table_->verticalHeader()->hide();
	table_->setDragEnabled(true);
	table_->setDragDropMode(QAbstractItemView::InternalMove);
	table_->setDefaultDropAction(Qt::MoveAction);
	table_->setDragDropOverwriteMode(false);
	table_->setDropIndicatorShown(true);
	table->moved = [this](int from, int to) {
		QTimer::singleShot(0, controller_, [c = controller_, from, to] {
			if (c)
				c->moveRundownItem(from, to);
		});
	};
	table_->setToolTip(text("Rundown.Table.Tip"));
	table_->setSelectionBehavior(QAbstractItemView::SelectItems);
	table_->setContextMenuPolicy(Qt::CustomContextMenu);
	table_->horizontalHeader()->setContextMenuPolicy(Qt::CustomContextMenu);
	table_->horizontalHeader()->setStretchLastSection(true);
	table_->horizontalHeader()->setHighlightSections(false);

	auto *hint = new QLabel(text("Rundown.Hint"));
	hint->setObjectName("muted");
	hint->setWordWrap(true);
	auto *close = new QPushButton(text("Editor.Close"));
	auto *bottom = new QHBoxLayout;
	bottom->addWidget(hint, 1);
	bottom->addWidget(close);

	auto *column = new QVBoxLayout(this);
	column->setContentsMargins(10, 10, 10, 10);
	column->setSpacing(8);
	column->addLayout(top);
	column->addWidget(table_, 1);
	column->addLayout(bottom);

	// ---- Sources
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
	connect(sources_, &QPushButton::clicked, this, &RundownDialog::showSourcesMenu);

	// ---- Rows and columns
	connect(addRowButton, &QPushButton::clicked, this, &RundownDialog::addRow);
	connect(removeRows_, &QPushButton::clicked, this, [this] {
		QStringList ids = checkedItems();
		if (ids.isEmpty() && !itemAt(table_->currentRow()).isEmpty())
			ids.append(itemAt(table_->currentRow()));
		removeRows(ids);
	});
	connect(addColumnButton, &QPushButton::clicked, this, [this] {
		bool ok = false;
		const QString name = QInputDialog::getText(this, text("Rundown.AddColumn.Tip"),
							   text("Lists.RenameColumn.Label"), QLineEdit::Normal,
							   QString(), &ok);
		if (ok && controller_ && !controller_->addColumn(name))
			QMessageBox::warning(this, text("Rundown.Title"), text("Rundown.Column.Refused"));
	});
	connect(removeColumn_, &QPushButton::clicked, this,
		[this] { removeColumn(fields_.value(table_->currentColumn() - FirstField)); });
	connect(close, &QPushButton::clicked, this, &QDialog::close);

	// ---- Table
	// A cell written: a value of the row, a correction on a row from a source; or a box ticked.
	connect(table_, &QTableWidget::cellChanged, this, [this](int row, int column) {
		if (updating_ || !controller_)
			return;
		const QString id = itemAt(row);
		if (column == CheckColumn) {
			if (table_->item(row, column)->checkState() == Qt::Checked)
				checked_.insert(id);
			else
				checked_.remove(id);
			refreshSelection();
			return;
		}
		if (column < FirstField)
			return;
		const QString field = fields_.value(column - FirstField);
		const QString value = table_->item(row, column) ? table_->item(row, column)->text() : QString();
		updating_ = true; // The table already shows it: no rebuild under the cursor.
		controller_->setItemsValue(targetsFor(id), field, value); // The selection's rows too.
		updating_ = false;
		shown_.clear();
		QTimer::singleShot(0, this, &RundownDialog::rebuild); // Its correction mark, after the edit.
	});
	connect(table_, &QTableWidget::currentCellChanged, this, [this] { refreshSelection(); });
	connect(table_, &QWidget::customContextMenuRequested, this, &RundownDialog::showCellMenu);
	connect(table_->horizontalHeader(), &QWidget::customContextMenuRequested, this, &RundownDialog::showColumnMenu);
	connect(controller, &OverlayController::projectEdited, this, [this] {
		if (!updating_)
			rebuild();
	});
	connect(controller, &OverlayController::stateChanged, this, [this] {
		status_->setText(controller_ && controller_->isReading() ? text("Import.Reading") : QString());
	});
	rebuild();
}

QString RundownDialog::itemAt(int row) const
{
	const auto *number = table_->item(row, NumberColumn);
	return number ? number->data(Qt::UserRole).toString() : QString();
}

QStringList RundownDialog::checkedItems() const
{
	// In the rundown's order.
	QStringList ids;
	if (controller_)
		for (const auto &it : controller_->project().rundown)
			if (checked_.contains(it.id))
				ids.append(it.id);
	return ids;
}

QStringList RundownDialog::targetsFor(const QString &itemId) const
{
	return checked_.contains(itemId) ? checkedItems() : QStringList{itemId};
}

void RundownDialog::refreshSelection()
{
	const int count = int(checkedItems().size());
	table_->horizontalHeader()->viewport()->update(); // The selection's box.
	removeRows_->setEnabled(count > 0 || !itemAt(table_->currentRow()).isEmpty());
	removeColumn_->setEnabled(table_->currentColumn() >= FirstField);
}

void RundownDialog::rebuild()
{
	if (!controller_)
		return;
	const Project &project = controller_->project();
	const QByteArray now = signature(project);
	// Items gone are not selected any more.
	QSet<QString> alive;
	for (const auto &it : project.rundown)
		alive.insert(it.id);
	checked_ &= alive;
	if (now == shown_) {
		refreshSelection();
		return;
	}
	shown_ = now;
	const QString current = itemAt(table_->currentRow());
	const int currentColumn = table_->currentColumn();
	updating_ = true;
	fields_ = project.rundownFields();
	table_->setRowCount(0); // Also forgets the rows' dragged order: the project's is the order.
	table_->setColumnCount(FirstField + int(fields_.size()));
	table_->setRowCount(int(project.rundown.size()));
	QStringList titles{QStringLiteral("#"), QString(), text("Rundown.Style"), text("Rundown.Theme")};
	for (const auto &f : fields_)
		titles.append(fieldTitle(f));
	table_->setHorizontalHeaderLabels(titles);
	table_->horizontalHeaderItem(CheckColumn)->setToolTip(text("Rundown.Check.Tip"));
	for (int c = 0; c < fields_.size(); ++c)
		table_->horizontalHeaderItem(FirstField + c)->setToolTip(QStringLiteral("{%1}").arg(fields_[c]));

	auto combo = [] {
		auto *box = new QComboBox;
		box->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
		box->setMinimumContentsLength(8);
		return box;
	};
	// A change from a combo: applied after its signal, as the rebuild replaces the combo.
	auto later = [this](std::function<void()> apply) {
		QTimer::singleShot(0, this, [this, apply] {
			if (controller_)
				apply();
		});
	};

	const QColor unused(0x16, 0x17, 0x1C);
	for (int row = 0; row < project.rundown.size(); ++row) {
		const auto &it = project.rundown[row];
		const QString id = it.id;
		// The number: a cell like the others, a handle to drag the row.
		auto *number = new QTableWidgetItem(QString::number(row + 1));
		number->setData(Qt::UserRole, id);
		number->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable | Qt::ItemIsDragEnabled);
		number->setTextAlignment(Qt::AlignCenter);
		number->setForeground(look::muted);
		number->setToolTip(text("Rundown.Order.Tip"));
		table_->setItem(row, NumberColumn, number);

		auto *check = new QTableWidgetItem;
		check->setFlags(Qt::ItemIsUserCheckable | Qt::ItemIsEnabled);
		check->setCheckState(checked_.contains(id) ? Qt::Checked : Qt::Unchecked);
		table_->setItem(row, CheckColumn, check);

		auto *style = combo();
		for (const auto &t : project.templates)
			style->addItem(t.name, t.id);
		style->setCurrentIndex(style->findData(it.templateId));
		table_->setCellWidget(row, StyleColumn, style);
		connect(style, &QComboBox::activated, this, [this, style, id, later](int index) {
			const QString tpl = style->itemData(index).toString();
			const QStringList ids = targetsFor(id); // A selected row: every selected row.
			later([this, ids, tpl] { controller_->setItemsTemplate(ids, tpl); });
		});
		auto *theme = combo();
		for (const auto &t : project.themes)
			theme->addItem(t.name, t.id);
		// Every row has a theme of its own (themeFor: the default one for an old row without).
		const auto *rowTheme = project.themeFor(it);
		theme->setCurrentIndex(qMax(0, theme->findData(rowTheme ? rowTheme->id : QString())));
		table_->setCellWidget(row, ThemeColumn, theme);
		connect(theme, &QComboBox::activated, this, [this, theme, id, later](int index) {
			const QString themeId = theme->itemData(index).toString();
			const QStringList ids = targetsFor(id);
			later([this, ids, themeId] { controller_->setItemsTheme(ids, themeId); });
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
			table_->setItem(row, FirstField + c, cell);
		}
	}
	table_->setColumnWidth(NumberColumn, 36);
	table_->setColumnWidth(CheckColumn, 32);
	table_->resizeColumnToContents(StyleColumn);
	table_->resizeColumnToContents(ThemeColumn);
	// Style and theme wide enough for their names.
	table_->setColumnWidth(StyleColumn, qMax(table_->columnWidth(StyleColumn), 150));
	table_->setColumnWidth(ThemeColumn, qMax(table_->columnWidth(ThemeColumn), 160));
	for (int c = FirstField; c < table_->columnCount(); ++c)
		table_->setColumnWidth(c, qMax(120, qMin(260, table_->columnWidth(c))));
	updating_ = false;
	if (!current.isEmpty())
		for (int r = 0; r < table_->rowCount(); ++r)
			if (itemAt(r) == current)
				table_->setCurrentCell(r, qMax(0, currentColumn));
	refreshSelection();
}

void RundownDialog::removeRows(const QStringList &ids)
{
	if (ids.isEmpty() || !controller_)
		return;
	// Always asked first: rows taken out lose their own values and corrections.
	QString question = text("Rundown.RemoveRows.Confirm").arg(ids.size());
	if (ids.size() == 1)
		if (const auto *it = controller_->project().item(ids.first()))
			question = text("Rundown.RemoveRow.Confirm").arg(controller_->project().titleOf(*it));
	if (QMessageBox::question(this, text("Rundown.Title"), question) != QMessageBox::Yes)
		return;
	for (const auto &id : ids) {
		checked_.remove(id);
		controller_->removeRundownItem(id);
	}
}

void RundownDialog::removeColumn(const QString &field)
{
	if (field.isEmpty() || !controller_)
		return;
	const auto &project = controller_->project();
	// A field a style uses stays: the style would show an empty space. Say which styles.
	QStringList styles;
	for (const auto &t : project.templates)
		if (t.fields().contains(field))
			styles.append(t.name);
	if (!styles.isEmpty()) {
		QMessageBox::information(
			this, text("Rundown.Title"),
			text("Rundown.Column.InUse").arg(fieldTitle(field), styles.join(QStringLiteral(", "))));
		return;
	}
	if (QMessageBox::question(this, text("Rundown.Title"),
				  text("Rundown.RemoveColumn.Confirm").arg(fieldTitle(field))) == QMessageBox::Yes)
		controller_->removeColumn(field);
}

void RundownDialog::focusItem(const QString &itemId)
{
	for (int r = 0; r < table_->rowCount(); ++r)
		if (itemAt(r) == itemId) {
			table_->setCurrentCell(r, table_->columnCount() > FirstField ? FirstField : StyleColumn);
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
	// The theme of the row it follows, else the default one.
	const auto *theme = previous ? project.themeFor(*previous) : project.activeTheme();
	item.themeId = theme ? theme->id : QString();
	controller_->addRundownItem(item, at);
	rebuild();
	focusItem(item.id);
	if (table_->columnCount() > FirstField)
		table_->editItem(table_->item(table_->currentRow(), FirstField));
}

void RundownDialog::showCellMenu(const QPoint &at)
{
	if (!controller_)
		return;
	const QModelIndex index = table_->indexAt(at);
	const int row = index.row();
	const QString id = itemAt(row);
	QMenu menu(this);
	if (!id.isEmpty()) {
		const auto &project = controller_->project();
		const auto *it = project.item(id);
		const QString field = index.column() >= FirstField ? fields_.value(index.column() - FirstField)
								   : QString();
		const bool linked = it && project.list(it->listId) && project.list(it->listId)->row(it->rowId);
		if (it && linked && it->values.contains(field)) {
			const QString source = project.sourceValuesFor(*it).value(field);
			connect(menu.addAction(text("Rundown.Restore").arg(source)), &QAction::triggered, this,
				[this, id, field, source] { controller_->setItemValue(id, field, source); });
			menu.addSeparator();
		}
		connect(menu.addAction(text("Rundown.InsertRow")), &QAction::triggered, this, [this, row] {
			table_->setCurrentCell(row, qMax(0, table_->currentColumn()));
			addRow();
		});
		connect(menu.addAction(text("Rundown.Duplicate")), &QAction::triggered, this,
			[this, id] { controller_->duplicateRundownItem(id); });
		menu.addSeparator();
		connect(menu.addAction(text("Rundown.Remove") + QStringLiteral("…")), &QAction::triggered, this,
			[this, id] { removeRows({id}); });
	} else {
		connect(menu.addAction(text("Rundown.AddRow.Tip")), &QAction::triggered, this, &RundownDialog::addRow);
	}
	menu.exec(table_->viewport()->mapToGlobal(at));
}

void RundownDialog::showColumnMenu(const QPoint &at)
{
	if (!controller_)
		return;
	const int column = table_->horizontalHeader()->logicalIndexAt(at);
	QMenu menu(this);
	const QString field = column >= FirstField ? fields_.value(column - FirstField) : QString();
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
		connect(menu.addAction(text("Rundown.RemoveColumn.Tip") + QStringLiteral("…")), &QAction::triggered,
			this, [this, field] { removeColumn(field); });
		menu.addSeparator();
	}
	connect(menu.addAction(text("Rundown.AddColumn.Tip") + QStringLiteral("…")), &QAction::triggered, this, [this] {
		bool ok = false;
		const QString name = QInputDialog::getText(this, text("Rundown.AddColumn.Tip"),
							   text("Lists.RenameColumn.Label"), QLineEdit::Normal,
							   QString(), &ok);
		if (ok && !controller_->addColumn(name))
			QMessageBox::warning(this, text("Rundown.Title"), text("Rundown.Column.Refused"));
	});
	menu.exec(table_->horizontalHeader()->mapToGlobal(at));
}

void RundownDialog::showSourcesMenu()
{
	if (!controller_)
		return;
	// The files and sheets the rows come from: read again, header or not, or taken away.
	QMenu menu(this);
	menu.setToolTipsVisible(true);
	auto warn = [this](const QString &source, const QString &error) {
		QMessageBox::warning(this, text("Rundown.Title"), text("Import.Failed").arg(source, error));
	};
	auto *all = menu.addAction(text("Rundown.Sources.ReloadAll"));
	connect(all, &QAction::triggered, this, [this, warn] {
		QString error;
		if (!controller_->reloadAll(&error))
			warn(QString(), error);
	});
	menu.addSeparator();
	bool any = false;
	for (const auto &l : controller_->project().lists) {
		if (l.sourcePath.isEmpty())
			continue;
		any = true;
		auto *sub = menu.addMenu(l.name);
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
		connect(sub->addAction(text("Rundown.Sources.Remove") + QStringLiteral("…")), &QAction::triggered, this,
			[this, id] {
				if (QMessageBox::question(this, text("Rundown.Title"),
							  text("Rundown.Sources.Remove.Confirm")) == QMessageBox::Yes)
					controller_->removeList(id);
			});
	}
	all->setEnabled(any);
	if (!any)
		menu.addAction(text("Rundown.Sources.None"))->setEnabled(false);
	menu.exec(sources_->mapToGlobal(QPoint(0, sources_->height())));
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
