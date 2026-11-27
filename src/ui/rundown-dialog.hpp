// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 YearNorth
// The Scaletta: what goes on air and in which order, as a table. One row per item: a box to select
// it, its style (template) and theme in drop-down lists, then one column per field.
//
// The toolbar, as the panel's, with icons: rows come from a file or a link (Importa) and are read
// again (Fonti); rows and columns are added and removed (with a confirmation).
//
// Rows are selected with their box; the box in the column's title selects every row, or none when
// they all are. A style, a theme or a text given to a selected row goes to every selected row.
//
// Rows are dragged by their number to reorder; cells are edited in place. On a row read from a
// file or a sheet, an edited cell is a correction: marked, kept when the source is read again, and
// put back with a right click. Cells the row's style does not use are greyed.
//
// The panel puts on air, the editor decides how things look; this window decides what and when.
#pragma once

#include <QDialog>
#include <QPointer>
#include <QSet>

class QLabel;
class QPushButton;
class QTableWidget;

namespace quickoverlay {

class OverlayController;

class RundownDialog final : public QDialog {
	Q_OBJECT

public:
	explicit RundownDialog(OverlayController *controller, QWidget *parent = nullptr);
	// Shows the row of this item, current (the panel's double click, "Modifica…").
	void focusItem(const QString &itemId);
	// Adds a row after the current one and shows it (the panel's "Nuovo elemento").
	void addRow();

private:
	void rebuild();
	void refreshSelection(); // The buttons that act on the selection, and its box.
	QString itemAt(int row) const;
	QStringList checkedItems() const;
	QStringList targetsFor(const QString &itemId) const; // The selection when the row is in it.
	void removeRows(const QStringList &ids);
	void removeColumn(const QString &field);
	void showCellMenu(const QPoint &at);
	void showColumnMenu(const QPoint &at);
	void showSourcesMenu();
	void importFile();
	void importLink();

	QPointer<OverlayController> controller_;
	QTableWidget *table_ = nullptr;
	QPushButton *import_ = nullptr;
	QPushButton *sources_ = nullptr;
	QPushButton *removeRows_ = nullptr;
	QPushButton *removeColumn_ = nullptr;
	QLabel *status_ = nullptr;
	QStringList fields_;    // The data columns, in order, as built.
	QSet<QString> checked_; // Selected items, kept through rebuilds.
	QByteArray shown_;      // What the table shows: rebuilt only when the project says otherwise.
	bool updating_ = false;
};

} // namespace quickoverlay
