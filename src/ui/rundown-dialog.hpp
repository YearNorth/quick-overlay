// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 YearNorth
// The Scaletta: what goes on air and in which order, as a table. One row per item, with its style
// (template) and theme in drop-down lists, then one column per field. The first row, "Tutte le
// righe", sets a style or a theme for every row at once (the theme there is the event's).
//
// Rows are dragged by their number to reorder; cells are edited in place. On a row read from a
// file or a sheet, an edited cell is a correction: marked, kept when the source is read again, and
// put back with a right click. Cells the row's style does not use are greyed. Lists are read here
// (CSV, Excel, Google Sheets, a CSV on the web) and read again from their source.
//
// The panel puts on air, the editor decides how things look; this window decides what and when.
#pragma once

#include <QDialog>
#include <QPointer>

class QLabel;
class QPushButton;
class QTableWidget;

namespace quickoverlay {

class OverlayController;

class RundownDialog final : public QDialog {
	Q_OBJECT

public:
	explicit RundownDialog(OverlayController *controller, QWidget *parent = nullptr);
	// Shows the row of this item, selected (the panel's double click, "Modifica…").
	void focusItem(const QString &itemId);
	// Adds a row after the selected one and shows it (the panel's "Nuovo elemento").
	void addRow();

private:
	void rebuild();
	void refreshMarks(); // On air and ready, in the row numbers: cheap, often.
	QString itemAt(int row) const;
	QStringList selectedItems() const;
	void showCellMenu(const QPoint &at);
	void showColumnMenu(const QPoint &at);
	void importFile();
	void importLink();

	QPointer<OverlayController> controller_;
	QTableWidget *table_ = nullptr;
	QPushButton *import_ = nullptr;
	QLabel *status_ = nullptr;
	QStringList fields_; // The data columns, in order, as built.
	QByteArray shown_;   // What the table shows: rebuilt only when the project says otherwise.
	bool updating_ = false;
};

} // namespace quickoverlay
